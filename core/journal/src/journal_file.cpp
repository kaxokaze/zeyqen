#include <zeyqen/journal/journal_file.h>

#include <algorithm>

namespace zeyqen::journal {
namespace {

DWORD read_all(HANDLE handle, std::vector<std::byte>& out, std::uint64_t limit) noexcept
{
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size)) return GetLastError();
    const std::uint64_t length = std::min<std::uint64_t>(static_cast<std::uint64_t>(size.QuadPart), limit);
    out.resize(static_cast<std::size_t>(length));
    std::size_t offset = 0;
    while (offset < out.size()) {
        DWORD read = 0;
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(out.size() - offset, 1u << 20));
        if (!ReadFile(handle, out.data() + offset, want, &read, nullptr)) return GetLastError();
        if (read == 0) break;
        offset += read;
    }
    out.resize(offset);
    return ERROR_SUCCESS;
}

DWORD write_all(HANDLE handle, std::span<const std::byte> data) noexcept
{
    std::size_t offset = 0;
    while (offset < data.size()) {
        DWORD written = 0;
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(data.size() - offset, 1u << 20));
        if (!WriteFile(handle, data.data() + offset, want, &written, nullptr)) return GetLastError();
        offset += written;
    }
    return ERROR_SUCCESS;
}

} // namespace

DWORD JournalFile::create(const std::wstring& path, const JournalHeader& header) noexcept
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();
    const auto bytes = encode_header(header);
    DWORD error = write_all(handle, std::span<const std::byte>(bytes));
    if (error == ERROR_SUCCESS && !FlushFileBuffers(handle)) error = GetLastError();
    CloseHandle(handle);
    return error;
}

DWORD JournalFile::scan(const std::wstring& path, JournalScan& result) noexcept
{
    result = {};
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();

    std::vector<std::byte> content;
    DWORD error = read_all(handle, content, kMaxJournalBytes);
    CloseHandle(handle);
    if (error != ERROR_SUCCESS) return error;

    result.file_length = content.size();
    const HeaderDecodeResult header = decode_header(content);
    if (header.error != CodecError::none) {
        result.stop_reason = header.error;
        result.torn_tail = result.file_length != 0;
        return ERROR_SUCCESS;
    }
    result.header = header.header;
    result.valid_length = kHeaderLength;

    std::span<const std::byte> rest(content.data() + kHeaderLength, content.size() - kHeaderLength);
    while (!rest.empty()) {
        const RecordDecodeResult decoded = decode_record(rest);
        if (decoded.error != CodecError::none) {
            result.stop_reason = decoded.error;
            break;
        }
        if (decoded.record.sequence <= result.last_sequence) {
            result.stop_reason = CodecError::bad_sequence;
            break;
        }
        result.last_sequence = decoded.record.sequence;
        result.records.push_back(decoded.record);
        result.valid_length += decoded.length;
        rest = rest.subspan(decoded.length);
    }
    result.torn_tail = result.valid_length != result.file_length;
    return ERROR_SUCCESS;
}

DWORD JournalFile::truncate(const std::wstring& path, std::uint64_t length) noexcept
{
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(length);
    DWORD error = ERROR_SUCCESS;
    if (!SetFilePointerEx(handle, position, nullptr, FILE_BEGIN)) {
        error = GetLastError();
    } else if (!SetEndOfFile(handle)) {
        error = GetLastError();
    } else if (!FlushFileBuffers(handle)) {
        error = GetLastError();
    }
    CloseHandle(handle);
    return error;
}

DWORD JournalFile::rewrite(const std::wstring& path, const JournalHeader& header,
                           const std::vector<JournalRecord>& records) noexcept
{
    const std::wstring temp = path + L".tmp";
    HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError();

    const auto header_bytes = encode_header(header);
    DWORD error = write_all(handle, std::span<const std::byte>(header_bytes));
    for (const JournalRecord& record : records) {
        if (error != ERROR_SUCCESS) break;
        const auto encoded = encode_record(record);
        if (encoded.empty()) {
            error = ERROR_INVALID_DATA;
            break;
        }
        error = write_all(handle, std::span<const std::byte>(encoded));
    }
    if (error == ERROR_SUCCESS && !FlushFileBuffers(handle)) error = GetLastError();
    CloseHandle(handle);
    if (error != ERROR_SUCCESS) {
        DeleteFileW(temp.c_str());
        return error;
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD move_error = GetLastError();
        DeleteFileW(temp.c_str());
        return move_error;
    }
    return ERROR_SUCCESS;
}

DWORD JournalWriter::open(const std::wstring& path, std::uint64_t append_offset,
                          std::uint64_t next_sequence) noexcept
{
    close();
    handle_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle_ == INVALID_HANDLE_VALUE) return GetLastError();
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(append_offset);
    if (!SetFilePointerEx(handle_, position, nullptr, FILE_BEGIN)) {
        const DWORD error = GetLastError();
        close();
        return error;
    }
    next_sequence_ = next_sequence;
    return ERROR_SUCCESS;
}

DWORD JournalWriter::append(const JournalRecord& record) noexcept
{
    if (handle_ == INVALID_HANDLE_VALUE) return ERROR_INVALID_HANDLE;
    if (record.sequence != next_sequence_) return ERROR_INVALID_DATA;
    const auto encoded = encode_record(record);
    if (encoded.empty()) return ERROR_INVALID_DATA;
    const DWORD error = write_all(handle_, std::span<const std::byte>(encoded));
    if (error == ERROR_SUCCESS) ++next_sequence_;
    return error;
}

DWORD JournalWriter::flush() noexcept
{
    if (handle_ == INVALID_HANDLE_VALUE) return ERROR_INVALID_HANDLE;
    return FlushFileBuffers(handle_) ? ERROR_SUCCESS : GetLastError();
}

void JournalWriter::close() noexcept
{
    if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
    handle_ = INVALID_HANDLE_VALUE;
}

} // namespace zeyqen::journal
