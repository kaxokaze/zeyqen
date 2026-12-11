#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <zeyqen/journal/journal_file.h>
#include <zeyqen/journal/queue_metadata.h>

namespace zeyqen::journal {

// Applied from the journal's validated record prefix.
struct RecoveredState {
    std::map<std::uint32_t, std::uint64_t> block_prefixes;
    std::uint64_t durable_frontier = 0;
    bool has_identity = false;
    IdentityPayload identity;
    bool has_state = false;
    StatePayload state;
    bool has_verified = false;
    VerifiedPayload verified;
    bool has_place_intent = false;
    std::string place_intent_name;
    bool has_placed = false;
    std::string placed_name;
};

[[nodiscard]] RecoveredState apply_records(const std::vector<JournalRecord>& records);

struct LocalFileState {
    bool staging_exists = false;
    std::uint64_t staging_size = 0;
    bool final_exists = false;
    std::uint64_t final_size = 0;
    Sha256Digest final_sha256{};
    bool final_sha256_valid = false;
};

enum class IdentityProbeStatus {
    unavailable, // no network / could not probe
    unchanged,
    changed,
};

struct RecoveryInputs {
    QueueMetadata queue;
    JournalScan journal;
    LocalFileState files;
    IdentityProbeStatus identity = IdentityProbeStatus::unavailable;
    Sha256Digest queue_url_sha256{};
    bool queue_url_sha256_valid = false;
};

enum class RecoveryAction {
    resume,
    placement_retry,
    placement_complete,
    conflict,
    quarantine,
    failed,
    restart_clean,
};

struct RecoveryPlan {
    RecoveryAction action = RecoveryAction::failed;
    RecoveredState state;
    std::uint64_t durable_frontier = 0;
    // Truncate the journal to this length before appending (torn tail).
    std::uint64_t truncate_to = 0;
    std::uint64_t next_sequence = 1;
    // Placement actions: intended basename and whether a new name is required.
    std::string final_basename;
    bool requires_new_name = false;
    std::string reason;
};

[[nodiscard]] RecoveryPlan plan_recovery(const RecoveryInputs& inputs) noexcept;

// Builds a compacted journal: header, identity, one summary per block, state,
// verified and placement records, with sequences 1..N.
[[nodiscard]] std::vector<JournalRecord> compact_journal(const JournalScan& scan,
                                                        RecoveredState& state,
                                                        JournalHeader& header);

} // namespace zeyqen::journal
