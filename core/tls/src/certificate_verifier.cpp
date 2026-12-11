#include <zeyqen/tls/certificate_verifier.h>

#include <wincrypt.h>

#include <zeyqen/platform/utf.h>

namespace zeyqen::tls {
namespace {

// True when the chain's root certificate is present in the anchor store.
// The OS chain engine reports a root from an additional store as untrusted,
// so an explicit anchor store must be honoured separately.
bool root_is_anchored(PCCERT_CHAIN_CONTEXT chain, HCERTSTORE anchor)
{
    if (chain == nullptr || anchor == nullptr || chain->cChain == 0) return false;
    const CERT_SIMPLE_CHAIN* simple = chain->rgpChain[chain->cChain - 1];
    if (simple == nullptr || simple->cElement == 0) return false;
    PCCERT_CONTEXT root = simple->rgpElement[simple->cElement - 1]->pCertContext;
    PCCERT_CONTEXT found = CertFindCertificateInStore(
        anchor, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, 0, CERT_FIND_EXISTING, root, nullptr);
    if (found == nullptr) return false;
    CertFreeCertificateContext(found);
    return true;
}

} // namespace

TlsErrorClass verify_server_certificate(PCCERT_CONTEXT certificate, std::string_view hostname,
                                        HCERTSTORE extra_anchor) noexcept
{
    if (certificate == nullptr) return TlsErrorClass::protocol;

    CERT_CHAIN_PARA parameters{};
    parameters.cbSize = sizeof(parameters);
    parameters.RequestedUsage.dwType = USAGE_MATCH_TYPE_AND;
    parameters.RequestedUsage.Usage.cUsageIdentifier = 1;
    LPSTR server_auth = const_cast<LPSTR>(szOID_PKIX_KP_SERVER_AUTH);
    parameters.RequestedUsage.Usage.rgpszUsageIdentifier = &server_auth;

    PCCERT_CHAIN_CONTEXT chain = nullptr;
    if (!CertGetCertificateChain(nullptr, certificate, nullptr, extra_anchor, &parameters, 0,
                                 nullptr, &chain) ||
        chain == nullptr) {
        return TlsErrorClass::untrusted_root;
    }

    TlsErrorClass classification = TlsErrorClass::none;
    if (chain->TrustStatus.dwErrorStatus & CERT_TRUST_IS_NOT_TIME_VALID) {
        classification = TlsErrorClass::expired;
    } else if (chain->TrustStatus.dwErrorStatus != 0 &&
               !((chain->TrustStatus.dwErrorStatus & ~CERT_TRUST_IS_UNTRUSTED_ROOT) == 0 &&
                 root_is_anchored(chain, extra_anchor))) {
        classification = TlsErrorClass::untrusted_root;
    }

    if (classification == TlsErrorClass::none) {
        // The chain engine does not treat an additional-store root as trusted.
        // Clear only that bit for the policy check; hostname and time checks
        // remain the OS policy's decision.
        if (root_is_anchored(chain, extra_anchor)) {
            const_cast<CERT_CHAIN_CONTEXT*>(chain)->TrustStatus.dwErrorStatus &=
                ~CERT_TRUST_IS_UNTRUSTED_ROOT;
        }

        const std::wstring wide_hostname = zeyqen::platform::utf8_to_wide(hostname);
        CERT_CHAIN_POLICY_PARA policy{};
        policy.cbSize = sizeof(policy);
        SSL_EXTRA_CERT_CHAIN_POLICY_PARA ssl{};
        ssl.cbSize = sizeof(ssl);
        ssl.dwAuthType = AUTHTYPE_SERVER;
        ssl.pwszServerName = const_cast<LPWSTR>(wide_hostname.c_str());
        policy.pvExtraPolicyPara = &ssl;

        CERT_CHAIN_POLICY_STATUS status{};
        status.cbSize = sizeof(status);
        if (!CertVerifyCertificateChainPolicy(CERT_CHAIN_POLICY_SSL, chain, &policy, &status)) {
            classification = TlsErrorClass::untrusted_root;
        } else if (status.dwError == static_cast<DWORD>(CERT_E_CN_NO_MATCH) ||
                   status.dwError == static_cast<DWORD>(CERT_E_WRONG_USAGE)) {
            classification = TlsErrorClass::hostname_mismatch;
        } else if (status.dwError == static_cast<DWORD>(CERT_E_EXPIRED)) {
            classification = TlsErrorClass::expired;
        } else if (status.dwError != 0) {
            classification = TlsErrorClass::untrusted_root;
        }
    }

    CertFreeCertificateChain(chain);
    return classification;
}

} // namespace zeyqen::tls
