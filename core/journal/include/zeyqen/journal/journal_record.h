#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zeyqen::journal {

using DownloadId = std::array<std::byte, 16>;
using Sha256Digest = std::array<std::byte, 32>;

inline constexpr std::uint16_t kJournalVersion = 3;
inline constexpr std::uint16_t kHeaderLength = 64;
inline constexpr std::uint16_t kRecordPrefixLength = 32;
inline constexpr std::uint16_t kMaxRecordLength = 65535;
inline constexpr std::size_t kMaxIdentityString = 256;
inline constexpr std::size_t kMaxBasenameLength = 255;

struct JournalHeader {
    DownloadId download_id{};
    std::uint64_t total_size = 0;
    std::uint32_t block_size = 0;
    std::uint32_t block_count = 0;
    std::uint32_t flags = 0;
};

enum class RecordKind : std::uint8_t {
    progress = 0,
    identity = 1,
    state = 2,
    verified = 3,
    summary = 4,
    place_intent = 5,
    placed = 6,
    fill_frontier = 7,
};

struct JournalRecord {
    std::uint64_t sequence = 0;
    std::uint32_t block_index = 0;
    std::uint64_t durable_prefix = 0;
    RecordKind kind = RecordKind::progress;
    std::vector<std::byte> payload;
};

// Typed payloads.
struct IdentityPayload {
    std::uint64_t total_size = 0;
    std::uint32_t flags = 0; // bit 0: strong ETag, bit 1: Last-Modified
    Sha256Digest url_sha256{};
    std::string etag;
    std::string last_modified;
};

struct StatePayload {
    std::uint32_t state = 0;
};

struct VerifiedPayload {
    std::uint64_t total_size = 0;
    Sha256Digest sha256{};
    std::uint32_t verify_flags = 0;
};

struct SummaryPayload {
    std::uint32_t block_index = 0;
    std::uint64_t durable_prefix = 0;
};

struct BasenamePayload {
    std::string basename;
};

struct FillFrontierPayload {
    std::uint64_t frontier = 0;
};

} // namespace zeyqen::journal
