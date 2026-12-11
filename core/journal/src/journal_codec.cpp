#include <zeyqen/journal/journal_codec.h>

#include <algorithm>
#include <cstring>

#include <zeyqen/journal/crc32c.h>

namespace zeyqen::journal {
namespace {

void put_u16(std::byte* out, std::uint16_t value) noexcept
{
    out[0] = static_cast<std::byte>(value & 0xff);
    out[1] = static_cast<std::byte>((value >> 8) & 0xff);
}

void put_u32(std::byte* out, std::uint32_t value) noexcept
{
    for (int i = 0; i < 4; ++i) out[i] = static_cast<std::byte>((value >> (8 * i)) & 0xff);
}

void put_u64(std::byte* out, std::uint64_t value) noexcept
{
    for (int i = 0; i < 8; ++i) out[i] = static_cast<std::byte>((value >> (8 * i)) & 0xff);
}

std::uint16_t get_u16(const std::byte* in) noexcept
{
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[0]) |
                                     (static_cast<std::uint16_t>(in[1]) << 8));
}

std::uint32_t get_u32(const std::byte* in) noexcept
{
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(in[i]) << (8 * i);
    return value;
}

std::uint64_t get_u64(const std::byte* in) noexcept
{
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(in[i]) << (8 * i);
    return value;
}

bool crc_matches(std::span<const std::byte> data, std::size_t crc_offset) noexcept
{
    std::vector<std::byte> copy(data.begin(), data.end());
    const std::uint32_t stored = get_u32(copy.data() + crc_offset);
    put_u32(copy.data() + crc_offset, 0);
    return crc32c(copy) == stored;
}

bool is_zero(const std::byte* data, std::size_t length) noexcept
{
    for (std::size_t i = 0; i < length; ++i) {
        if (data[i] != std::byte{0}) return false;
    }
    return true;
}

bool valid_basename(std::span<const std::byte> payload) noexcept
{
    return decode_basename(payload).has_value();
}

bool valid_payload(RecordKind kind, std::span<const std::byte> payload) noexcept
{
    switch (kind) {
    case RecordKind::progress:
        return payload.empty();
    case RecordKind::identity:
        return decode_identity(payload).has_value();
    case RecordKind::state:
        return decode_state(payload).has_value();
    case RecordKind::verified:
        return decode_verified(payload).has_value();
    case RecordKind::summary:
        return decode_summary(payload).has_value();
    case RecordKind::place_intent:
    case RecordKind::placed:
        return valid_basename(payload);
    case RecordKind::fill_frontier:
        return decode_fill_frontier(payload).has_value();
    }
    return false;
}

} // namespace

const char* to_string(CodecError error) noexcept
{
    switch (error) {
    case CodecError::none: return "none";
    case CodecError::truncated: return "truncated";
    case CodecError::bad_magic: return "bad_magic";
    case CodecError::bad_version: return "bad_version";
    case CodecError::bad_length: return "bad_length";
    case CodecError::bad_crc: return "bad_crc";
    case CodecError::bad_reserved: return "bad_reserved";
    case CodecError::bad_kind: return "bad_kind";
    case CodecError::bad_payload: return "bad_payload";
    case CodecError::bad_sequence: return "bad_sequence";
    }
    return "unknown";
}

std::array<std::byte, kHeaderLength> encode_header(const JournalHeader& header)
{
    std::array<std::byte, kHeaderLength> out{};
    out[0] = std::byte{'Z'};
    out[1] = std::byte{'J'};
    out[2] = std::byte{'N'};
    out[3] = std::byte{'L'};
    put_u16(out.data() + 4, kJournalVersion);
    put_u16(out.data() + 6, kHeaderLength);
    put_u32(out.data() + 12, 0);
    std::memcpy(out.data() + 16, header.download_id.data(), header.download_id.size());
    put_u64(out.data() + 32, header.total_size);
    put_u32(out.data() + 40, header.block_size);
    put_u32(out.data() + 44, header.block_count);
    put_u32(out.data() + 48, header.flags);
    put_u64(out.data() + 52, 0);
    put_u32(out.data() + 60, 0);
    put_u32(out.data() + 8, crc32c(std::span<const std::byte>(out)));
    return out;
}

HeaderDecodeResult decode_header(std::span<const std::byte> input) noexcept
{
    HeaderDecodeResult result;
    if (input.size() < kHeaderLength) {
        result.error = CodecError::truncated;
        return result;
    }
    input = input.first(kHeaderLength);

    if (input[0] != std::byte{'Z'} || input[1] != std::byte{'J'} || input[2] != std::byte{'N'} ||
        input[3] != std::byte{'L'}) {
        result.error = CodecError::bad_magic;
        return result;
    }
    if (get_u16(input.data() + 4) != kJournalVersion) {
        result.error = CodecError::bad_version;
        return result;
    }
    if (get_u16(input.data() + 6) != kHeaderLength) {
        result.error = CodecError::bad_length;
        return result;
    }
    if (get_u32(input.data() + 12) != 0 || !is_zero(input.data() + 52, 8) ||
        get_u32(input.data() + 60) != 0) {
        result.error = CodecError::bad_reserved;
        return result;
    }

    std::array<std::byte, kHeaderLength> copy{};
    std::copy(input.begin(), input.end(), copy.begin());
    const std::uint32_t stored = get_u32(copy.data() + 8);
    put_u32(copy.data() + 8, 0);
    if (crc32c(std::span<const std::byte>(copy)) != stored) {
        result.error = CodecError::bad_crc;
        return result;
    }

    std::memcpy(result.header.download_id.data(), input.data() + 16,
                result.header.download_id.size());
    result.header.total_size = get_u64(input.data() + 32);
    result.header.block_size = get_u32(input.data() + 40);
    result.header.block_count = get_u32(input.data() + 44);
    result.header.flags = get_u32(input.data() + 48);
    return result;
}

std::vector<std::byte> encode_record(const JournalRecord& record)
{
    if (record.payload.size() > kMaxRecordLength - kRecordPrefixLength) return {};
    const std::uint16_t total =
        static_cast<std::uint16_t>(kRecordPrefixLength + record.payload.size());

    std::vector<std::byte> out(total);
    put_u64(out.data() + 0, record.sequence);
    put_u32(out.data() + 8, record.block_index);
    put_u64(out.data() + 12, record.durable_prefix);
    out[20] = static_cast<std::byte>(record.kind);
    out[21] = std::byte{0};
    put_u16(out.data() + 22, total);
    put_u32(out.data() + 28, static_cast<std::uint32_t>(record.payload.size()));
    if (!record.payload.empty()) {
        std::memcpy(out.data() + kRecordPrefixLength, record.payload.data(),
                    record.payload.size());
    }
    put_u32(out.data() + 24, crc32c(std::span<const std::byte>(out)));
    return out;
}

RecordDecodeResult decode_record(std::span<const std::byte> input) noexcept
{
    RecordDecodeResult result;
    if (input.size() < kRecordPrefixLength) {
        result.error = CodecError::truncated;
        return result;
    }

    const std::uint16_t total = get_u16(input.data() + 22);
    const std::uint32_t payload_length = get_u32(input.data() + 28);
    if (total < kRecordPrefixLength ||
        payload_length != static_cast<std::uint32_t>(total) - kRecordPrefixLength) {
        result.error = CodecError::bad_length;
        return result;
    }
    if (input.size() < total) {
        result.error = CodecError::truncated;
        return result;
    }
    input = input.first(total);

    if (input[21] != std::byte{0}) {
        result.error = CodecError::bad_reserved;
        return result;
    }
    const auto kind_value = static_cast<std::uint8_t>(input[20]);
    if (kind_value > static_cast<std::uint8_t>(RecordKind::fill_frontier)) {
        result.error = CodecError::bad_kind;
        return result;
    }

    if (!crc_matches(input, 24)) {
        result.error = CodecError::bad_crc;
        return result;
    }

    const RecordKind kind = static_cast<RecordKind>(kind_value);
    const std::span<const std::byte> payload = input.subspan(kRecordPrefixLength);
    if (!valid_payload(kind, payload)) {
        result.error = CodecError::bad_payload;
        return result;
    }

    result.record.sequence = get_u64(input.data() + 0);
    result.record.block_index = get_u32(input.data() + 8);
    result.record.durable_prefix = get_u64(input.data() + 12);
    result.record.kind = kind;
    result.record.payload.assign(payload.begin(), payload.end());
    result.length = total;
    return result;
}

// --- payload codecs -------------------------------------------------------

std::vector<std::byte> encode_identity(const IdentityPayload& payload)
{
    const std::size_t size = 8 + 4 + 4 + 32 + 2 + 2 + payload.etag.size() + 2 + 2 +
                             payload.last_modified.size();
    std::vector<std::byte> out(size);
    put_u64(out.data() + 0, payload.total_size);
    put_u32(out.data() + 8, payload.flags);
    put_u32(out.data() + 12, 0);
    std::memcpy(out.data() + 16, payload.url_sha256.data(), payload.url_sha256.size());
    put_u16(out.data() + 48, static_cast<std::uint16_t>(payload.etag.size()));
    put_u16(out.data() + 50, 0);
    std::memcpy(out.data() + 52, payload.etag.data(), payload.etag.size());
    std::byte* cursor = out.data() + 52 + payload.etag.size();
    put_u16(cursor, static_cast<std::uint16_t>(payload.last_modified.size()));
    put_u16(cursor + 2, 0);
    std::memcpy(cursor + 4, payload.last_modified.data(), payload.last_modified.size());
    return out;
}

std::optional<IdentityPayload> decode_identity(std::span<const std::byte> payload) noexcept
{
    if (payload.size() < 52) return std::nullopt;
    if (get_u32(payload.data() + 12) != 0) return std::nullopt;

    IdentityPayload out;
    out.total_size = get_u64(payload.data() + 0);
    out.flags = get_u32(payload.data() + 8);
    std::memcpy(out.url_sha256.data(), payload.data() + 16, out.url_sha256.size());

    const std::size_t etag_length = get_u16(payload.data() + 48);
    if (etag_length > kMaxIdentityString) return std::nullopt;
    if (get_u16(payload.data() + 50) != 0) return std::nullopt;
    if (payload.size() < 52 + etag_length + 4) return std::nullopt;
    out.etag.assign(reinterpret_cast<const char*>(payload.data() + 52), etag_length);

    const std::byte* cursor = payload.data() + 52 + etag_length;
    const std::size_t last_modified_length = get_u16(cursor);
    if (last_modified_length > kMaxIdentityString) return std::nullopt;
    if (get_u16(cursor + 2) != 0) return std::nullopt;
    if (payload.size() != 52 + etag_length + 4 + last_modified_length) return std::nullopt;
    out.last_modified.assign(reinterpret_cast<const char*>(cursor + 4), last_modified_length);
    return out;
}

std::vector<std::byte> encode_state(const StatePayload& payload)
{
    std::vector<std::byte> out(8);
    put_u32(out.data(), payload.state);
    put_u32(out.data() + 4, 0);
    return out;
}

std::optional<StatePayload> decode_state(std::span<const std::byte> payload) noexcept
{
    if (payload.size() != 8 || get_u32(payload.data() + 4) != 0) return std::nullopt;
    StatePayload out;
    out.state = get_u32(payload.data());
    return out;
}

std::vector<std::byte> encode_verified(const VerifiedPayload& payload)
{
    std::vector<std::byte> out(48);
    put_u64(out.data(), payload.total_size);
    std::memcpy(out.data() + 8, payload.sha256.data(), payload.sha256.size());
    put_u32(out.data() + 40, payload.verify_flags);
    put_u32(out.data() + 44, 0);
    return out;
}

std::optional<VerifiedPayload> decode_verified(std::span<const std::byte> payload) noexcept
{
    if (payload.size() != 48 || get_u32(payload.data() + 44) != 0) return std::nullopt;
    VerifiedPayload out;
    out.total_size = get_u64(payload.data());
    std::memcpy(out.sha256.data(), payload.data() + 8, out.sha256.size());
    out.verify_flags = get_u32(payload.data() + 40);
    return out;
}

std::vector<std::byte> encode_summary(const SummaryPayload& payload)
{
    std::vector<std::byte> out(16);
    put_u32(out.data(), payload.block_index);
    put_u32(out.data() + 4, 0);
    put_u64(out.data() + 8, payload.durable_prefix);
    return out;
}

std::optional<SummaryPayload> decode_summary(std::span<const std::byte> payload) noexcept
{
    if (payload.size() != 16 || get_u32(payload.data() + 4) != 0) return std::nullopt;
    SummaryPayload out;
    out.block_index = get_u32(payload.data());
    out.durable_prefix = get_u64(payload.data() + 8);
    return out;
}

std::vector<std::byte> encode_basename(const BasenamePayload& payload)
{
    std::vector<std::byte> out(4 + payload.basename.size());
    put_u16(out.data(), static_cast<std::uint16_t>(payload.basename.size()));
    put_u16(out.data() + 2, 0);
    std::memcpy(out.data() + 4, payload.basename.data(), payload.basename.size());
    return out;
}

std::optional<BasenamePayload> decode_basename(std::span<const std::byte> payload) noexcept
{
    if (payload.size() < 4) return std::nullopt;
    const std::size_t length = get_u16(payload.data());
    if (length > kMaxBasenameLength) return std::nullopt;
    if (get_u16(payload.data() + 2) != 0) return std::nullopt;
    if (payload.size() != 4 + length) return std::nullopt;
    BasenamePayload out;
    out.basename.assign(reinterpret_cast<const char*>(payload.data() + 4), length);
    if (out.basename.find('\0') != std::string::npos) return std::nullopt;
    return out;
}

std::vector<std::byte> encode_fill_frontier(const FillFrontierPayload& payload)
{
    std::vector<std::byte> out(8);
    put_u64(out.data(), payload.frontier);
    return out;
}

std::optional<FillFrontierPayload> decode_fill_frontier(std::span<const std::byte> payload) noexcept
{
    if (payload.size() != 8) return std::nullopt;
    FillFrontierPayload out;
    out.frontier = get_u64(payload.data());
    return out;
}

} // namespace zeyqen::journal
