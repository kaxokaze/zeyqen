#include <zeyqen/tls/tls_session.h>

#include <schannel.h>

#include <algorithm>
#include <cstring>

#include <zeyqen/platform/utf.h>
#include <zeyqen/tls/certificate_verifier.h>

namespace zeyqen::tls {
namespace {

TlsError security_error(SECURITY_STATUS status)
{
    TlsError error;
    error.security_status = status;
    error.classification = classify_security_status(status);
    return error;
}

TlsError connection_error(DWORD code)
{
    TlsError error;
    error.code = code;
    error.classification = TlsErrorClass::connection;
    return error;
}

} // namespace

TlsSession::TlsSession() noexcept = default;

TlsSession::~TlsSession()
{
    if (context_valid_) DeleteSecurityContext(&context_);
    if (credentials_valid_) FreeCredentialsHandle(&credentials_);
}

bool TlsSession::acquire_credentials() noexcept
{
    if (credentials_valid_) return true;

    SCHANNEL_CRED credential{};
    credential.dwVersion = SCHANNEL_CRED_VERSION;
    // Validation is performed by this module (chain, time, hostname) so that
    // failures can be classified precisely.
    credential.dwFlags =
        SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;


    TimeStamp expiry{};
    const SECURITY_STATUS status =
        AcquireCredentialsHandleW(nullptr, const_cast<SEC_WCHAR*>(UNISP_NAME_W),
                                  SECPKG_CRED_OUTBOUND, nullptr, &credential, nullptr, nullptr,
                                  &credentials_, &expiry);
    credentials_valid_ = status == SEC_E_OK;
    return credentials_valid_;
}

TlsError TlsSession::handshake(network::SocketConnection& socket, std::string_view hostname,
                               HCERTSTORE extra_anchor) noexcept
{
    if (!acquire_credentials()) return security_error(SEC_E_NO_CREDENTIALS);

    const std::wstring target = zeyqen::platform::utf8_to_wide(hostname);
    const DWORD requested = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT |
                            ISC_REQ_CONFIDENTIALITY | ISC_REQ_EXTENDED_ERROR |
                            ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM |
                            ISC_REQ_MANUAL_CRED_VALIDATION;

    SECURITY_STATUS status = SEC_I_CONTINUE_NEEDED;
    bool first_call = true;
    bool need_read = false;
    std::byte read_buffer[16384];

    for (;;) {
        if (need_read) {
            DWORD received = 0;
            const DWORD read_error = socket.receive_some(
                std::span<std::byte>(read_buffer, sizeof(read_buffer)), received);
            if (read_error != ERROR_SUCCESS) return connection_error(read_error);
            if (received == 0) return connection_error(WSAECONNRESET);
            incoming_.insert(incoming_.end(), read_buffer, read_buffer + received);
            need_read = false;
        }

        SecBuffer input_buffers[2]{};
        input_buffers[0].BufferType = SECBUFFER_TOKEN;
        input_buffers[0].pvBuffer = incoming_.empty() ? nullptr : incoming_.data();
        input_buffers[0].cbBuffer = static_cast<unsigned long>(incoming_.size());
        input_buffers[1].BufferType = SECBUFFER_EMPTY;
        SecBufferDesc input_desc{SECBUFFER_VERSION, 2, input_buffers};

        SecBuffer output_buffer{};
        output_buffer.BufferType = SECBUFFER_TOKEN;
        SecBufferDesc output_desc{SECBUFFER_VERSION, 1, &output_buffer};

        DWORD attributes = 0;
        status = InitializeSecurityContextW(
            &credentials_, context_valid_ ? &context_ : nullptr,
            first_call ? const_cast<SEC_WCHAR*>(target.c_str()) : nullptr, requested, 0, 0,
            incoming_.empty() ? nullptr : &input_desc, 0, context_valid_ ? nullptr : &context_,
            &output_desc, &attributes, nullptr);
        first_call = false;
        context_valid_ = true;

        if (output_buffer.cbBuffer > 0 && output_buffer.pvBuffer != nullptr) {
            const auto token = std::span<const std::byte>(
                static_cast<const std::byte*>(output_buffer.pvBuffer), output_buffer.cbBuffer);
            const DWORD send_error = socket.send_all(token);
            FreeContextBuffer(output_buffer.pvBuffer);
            if (send_error != ERROR_SUCCESS) return connection_error(send_error);
        } else if (output_buffer.pvBuffer != nullptr) {
            FreeContextBuffer(output_buffer.pvBuffer);
        }

        if (status == SEC_E_INCOMPLETE_MESSAGE) {
            need_read = true;
            continue;
        }

        if (status == SEC_I_CONTINUE_NEEDED) {
            if (input_buffers[0].BufferType == SECBUFFER_EXTRA) {
                const std::size_t extra = input_buffers[0].cbBuffer;
                std::memmove(incoming_.data(), incoming_.data() + incoming_.size() - extra, extra);
                incoming_.resize(extra);
            } else {
                incoming_.clear();
            }
            need_read = incoming_.empty();
            continue;
        }

        if (status == SEC_I_INCOMPLETE_CREDENTIALS) {
            return security_error(status);
        }

        if (status == SEC_E_OK) {
            if (input_buffers[0].BufferType == SECBUFFER_EXTRA) {
                const std::size_t extra = input_buffers[0].cbBuffer;
                std::memmove(incoming_.data(), incoming_.data() + incoming_.size() - extra, extra);
                incoming_.resize(extra);
            } else {
                incoming_.clear();
            }
            break;
        }

        return security_error(status);
    }

    const SECURITY_STATUS sizes_status =
        QueryContextAttributesW(&context_, SECPKG_ATTR_STREAM_SIZES, &sizes_);
    if (sizes_status != SEC_E_OK) {
        return security_error(sizes_status);
    }

    PCCERT_CONTEXT certificate = nullptr;
    const SECURITY_STATUS cert_status =
        QueryContextAttributesW(&context_, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &certificate);
    if (cert_status != SEC_E_OK || certificate == nullptr) {
        return security_error(cert_status == SEC_E_OK ? SEC_E_CERT_UNKNOWN : cert_status);
    }
    const TlsErrorClass classification =
        verify_server_certificate(certificate, hostname, extra_anchor);
    CertFreeCertificateContext(certificate);
    if (classification != TlsErrorClass::none) {
        TlsError error;
        error.classification = classification;
        return error;
    }

    return {};
}

TlsError TlsSession::send_all(network::SocketConnection& socket,
                              std::span<const std::byte> data) noexcept
{
    if (!context_valid_) return security_error(SEC_E_INVALID_HANDLE);

    while (!data.empty()) {
        const std::size_t chunk = std::min<std::size_t>(data.size(), sizes_.cbMaximumMessage);
        const std::size_t record_size = sizes_.cbHeader + chunk + sizes_.cbTrailer;
        std::vector<std::byte> record(record_size);

        SecBuffer buffers[4]{};
        buffers[0].BufferType = SECBUFFER_STREAM_HEADER;
        buffers[0].pvBuffer = record.data();
        buffers[0].cbBuffer = sizes_.cbHeader;
        buffers[1].BufferType = SECBUFFER_DATA;
        buffers[1].pvBuffer = record.data() + sizes_.cbHeader;
        buffers[1].cbBuffer = static_cast<unsigned long>(chunk);
        std::memcpy(buffers[1].pvBuffer, data.data(), chunk);
        buffers[2].BufferType = SECBUFFER_STREAM_TRAILER;
        buffers[2].pvBuffer = record.data() + sizes_.cbHeader + chunk;
        buffers[2].cbBuffer = sizes_.cbTrailer;
        buffers[3].BufferType = SECBUFFER_EMPTY;
        SecBufferDesc desc{SECBUFFER_VERSION, 4, buffers};

        const SECURITY_STATUS status = EncryptMessage(&context_, 0, &desc, 0);
        if (status != SEC_E_OK) return security_error(status);

        const std::size_t encrypted =
            buffers[0].cbBuffer + buffers[1].cbBuffer + buffers[2].cbBuffer;
        const DWORD send_error =
            socket.send_all(std::span<const std::byte>(record.data(), encrypted));
        if (send_error != ERROR_SUCCESS) return connection_error(send_error);

        data = data.subspan(chunk);
    }
    return {};
}

TlsError TlsSession::receive_some(network::SocketConnection& socket, std::span<std::byte> buffer,
                                  std::size_t& received) noexcept
{
    received = 0;
    if (!context_valid_) return security_error(SEC_E_INVALID_HANDLE);

    const auto deliver = [&]() noexcept {
        const std::size_t count = std::min(buffer.size(), plaintext_.size());
        std::memcpy(buffer.data(), plaintext_.data(), count);
        plaintext_.erase(plaintext_.begin(), plaintext_.begin() + static_cast<std::ptrdiff_t>(count));
        received = count;
        return TlsError{};
    };

    if (!plaintext_.empty()) return deliver();

    std::byte read_buffer[16384];
    for (;;) {
        DWORD read = 0;
        const DWORD read_error =
            socket.receive_some(std::span<std::byte>(read_buffer, sizeof(read_buffer)), read);
        if (read_error != ERROR_SUCCESS) return connection_error(read_error);
        if (read == 0) return connection_error(WSAECONNRESET);
        incoming_.insert(incoming_.end(), read_buffer, read_buffer + read);

        while (!incoming_.empty()) {
            SecBuffer buffers[4]{};
            buffers[0].BufferType = SECBUFFER_DATA;
            buffers[0].pvBuffer = incoming_.data();
            buffers[0].cbBuffer = static_cast<unsigned long>(incoming_.size());
            buffers[1].BufferType = SECBUFFER_EMPTY;
            buffers[2].BufferType = SECBUFFER_EMPTY;
            buffers[3].BufferType = SECBUFFER_EMPTY;
            SecBufferDesc desc{SECBUFFER_VERSION, 4, buffers};

            const SECURITY_STATUS status = DecryptMessage(&context_, &desc, 0, nullptr);
            if (status == SEC_E_INCOMPLETE_MESSAGE) break;
            if (status == SEC_I_CONTEXT_EXPIRED) return {};
            if (status == SEC_I_RENEGOTIATE) {
                // Renegotiation is not supported in v1.0.
                return security_error(status);
            }
            if (status != SEC_E_OK) return security_error(status);

            for (const SecBuffer& part : buffers) {
                if (part.BufferType == SECBUFFER_DATA && part.cbBuffer > 0) {
                    const auto* data = static_cast<const std::byte*>(part.pvBuffer);
                    plaintext_.insert(plaintext_.end(), data, data + part.cbBuffer);
                }
            }

            if (buffers[3].BufferType == SECBUFFER_EXTRA && buffers[3].cbBuffer > 0) {
                const std::size_t extra = buffers[3].cbBuffer;
                std::memmove(incoming_.data(), incoming_.data() + incoming_.size() - extra, extra);
                incoming_.resize(extra);
            } else {
                incoming_.clear();
            }
        }

        if (!plaintext_.empty()) return deliver();
    }
}

void TlsSession::close(network::SocketConnection& socket) noexcept
{
    if (!context_valid_) return;

    DWORD shutdown = SCHANNEL_SHUTDOWN;
    SecBuffer shutdown_buffer{sizeof(shutdown), SECBUFFER_TOKEN, &shutdown};
    SecBufferDesc shutdown_desc{SECBUFFER_VERSION, 1, &shutdown_buffer};
    if (ApplyControlToken(&context_, &shutdown_desc) == SEC_E_OK) {
        SecBuffer output{};
        output.BufferType = SECBUFFER_TOKEN;
        SecBufferDesc output_desc{SECBUFFER_VERSION, 1, &output};
        DWORD attributes = 0;
        const SECURITY_STATUS status =
            InitializeSecurityContextW(&credentials_, &context_, nullptr, 0, 0, 0, nullptr, 0,
                                       nullptr, &output_desc, &attributes, nullptr);
        if (status == SEC_E_OK && output.cbBuffer > 0 && output.pvBuffer != nullptr) {
            const auto token = std::span<const std::byte>(
                static_cast<const std::byte*>(output.pvBuffer), output.cbBuffer);
            (void)socket.send_all(token);
        }
        if (output.pvBuffer != nullptr) FreeContextBuffer(output.pvBuffer);
    }

    DeleteSecurityContext(&context_);
    context_valid_ = false;
}

} // namespace zeyqen::tls
