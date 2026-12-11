#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include <zeyqen/journal/journal_record.h>

namespace zeyqen::journal {

enum class CodecError {
    none,
    truncated,
    bad_magic,
    bad_version,
    bad_length,
    bad_crc,
    bad_reserved,
    bad_kind,
    bad_payload,
    bad_sequence,
};

[[nodiscard]] const char* to_string(CodecError error) noexcept;

// Header (64 bytes).
[[nodiscard]] std::array<std::byte, kHeaderLength> encode_header(const JournalHeader& header);
struct HeaderDecodeResult {
    CodecError error = CodecError::none;
    JournalHeader header;
};
[[nodiscard]] HeaderDecodeResult decode_header(std::span<const std::byte> input) noexcept;

// Records.
struct RecordDecodeResult {
    CodecError error = CodecError::none;
    JournalRecord record;
    std::uint16_t length = 0; // validated record length when error == none
};
// Encodes one record with its CRC. Returns empty when the payload exceeds the
// u16 record length limit.
[[nodiscard]] std::vector<std::byte> encode_record(const JournalRecord& record);
[[nodiscard]] RecordDecodeResult decode_record(std::span<const std::byte> input) noexcept;

// Payload codecs.
[[nodiscard]] std::vector<std::byte> encode_identity(const IdentityPayload& payload);
[[nodiscard]] std::optional<IdentityPayload> decode_identity(std::span<const std::byte> payload) noexcept;
[[nodiscard]] std::vector<std::byte> encode_state(const StatePayload& payload);
[[nodiscard]] std::optional<StatePayload> decode_state(std::span<const std::byte> payload) noexcept;
[[nodiscard]] std::vector<std::byte> encode_verified(const VerifiedPayload& payload);
[[nodiscard]] std::optional<VerifiedPayload> decode_verified(std::span<const std::byte> payload) noexcept;
[[nodiscard]] std::vector<std::byte> encode_summary(const SummaryPayload& payload);
[[nodiscard]] std::optional<SummaryPayload> decode_summary(std::span<const std::byte> payload) noexcept;
[[nodiscard]] std::vector<std::byte> encode_basename(const BasenamePayload& payload);
[[nodiscard]] std::optional<BasenamePayload> decode_basename(std::span<const std::byte> payload) noexcept;
[[nodiscard]] std::vector<std::byte> encode_fill_frontier(const FillFrontierPayload& payload);
[[nodiscard]] std::optional<FillFrontierPayload> decode_fill_frontier(std::span<const std::byte> payload) noexcept;

} // namespace zeyqen::journal
