#include <zeyqen/journal/recovery.h>

#include <algorithm>

namespace zeyqen::journal {

RecoveredState apply_records(const std::vector<JournalRecord>& records)
{
    RecoveredState state;
    for (const JournalRecord& record : records) {
        switch (record.kind) {
        case RecordKind::progress:
        case RecordKind::summary:
            state.block_prefixes[record.block_index] =
                std::max(state.block_prefixes[record.block_index], record.durable_prefix);
            break;
        case RecordKind::identity:
            if (const auto identity = decode_identity(record.payload)) {
                state.has_identity = true;
                state.identity = *identity;
            }
            break;
        case RecordKind::state:
            if (const auto payload = decode_state(record.payload)) {
                state.has_state = true;
                state.state = *payload;
            }
            break;
        case RecordKind::verified:
            if (const auto payload = decode_verified(record.payload)) {
                state.has_verified = true;
                state.verified = *payload;
            }
            break;
        case RecordKind::place_intent:
            if (const auto payload = decode_basename(record.payload)) {
                state.has_place_intent = true;
                state.place_intent_name = payload->basename;
            }
            break;
        case RecordKind::placed:
            if (const auto payload = decode_basename(record.payload)) {
                state.has_placed = true;
                state.placed_name = payload->basename;
            }
            break;
        case RecordKind::fill_frontier:
            break;
        }
    }
    for (const auto& [block, prefix] : state.block_prefixes) {
        (void)block;
        state.durable_frontier += prefix;
    }
    return state;
}

RecoveryPlan plan_recovery(const RecoveryInputs& inputs) noexcept
{
    RecoveryPlan plan;
    plan.truncate_to = inputs.journal.valid_length;
    plan.next_sequence = std::max<std::uint64_t>(inputs.journal.last_sequence + 1, 1);
    plan.state = apply_records(inputs.journal.records);
    plan.durable_frontier = plan.state.durable_frontier;

    // Byte truth on disk overrides journal claims: never fabricate bytes.
    if (inputs.files.staging_exists) {
        plan.durable_frontier = std::min(plan.durable_frontier, inputs.files.staging_size);
    } else if (!plan.state.has_verified) {
        plan.durable_frontier = 0;
    }

    // Queue/journal identity must agree.
    for (std::size_t i = 0; i < inputs.queue.download_id.size(); ++i) {
        if (inputs.queue.download_id[i] != inputs.journal.header.download_id[i]) {
            plan.action = RecoveryAction::quarantine;
            plan.reason = "queue metadata and journal download IDs differ";
            return plan;
        }
    }
    if (plan.state.has_identity && inputs.queue_url_sha256_valid &&
        plan.state.identity.url_sha256 != inputs.queue_url_sha256) {
        plan.action = RecoveryAction::quarantine;
        plan.reason = "queue URL hash and journal URL hash differ";
        return plan;
    }

    if (plan.state.has_verified) {
        const std::string intended =
            plan.state.has_place_intent ? plan.state.place_intent_name : inputs.queue.basename;
        plan.final_basename = intended;

        if (inputs.files.final_exists && inputs.files.staging_exists) {
            plan.action = RecoveryAction::placement_retry;
            plan.requires_new_name = true;
            plan.reason = "intended final file already exists; choose a new name";
            return plan;
        }
        if (inputs.files.final_exists) {
            const bool digest_matches = inputs.files.final_sha256_valid &&
                                        inputs.files.final_sha256 == plan.state.verified.sha256 &&
                                        inputs.files.final_size == plan.state.verified.total_size;
            if (digest_matches) {
                plan.action = RecoveryAction::placement_complete;
                plan.reason = "final file matches the durable VERIFIED digest";
            } else {
                plan.action = RecoveryAction::conflict;
                plan.reason = "final file exists but does not match VERIFIED; not replaced";
            }
            return plan;
        }
        if (inputs.files.staging_exists) {
            plan.action = RecoveryAction::placement_retry;
            plan.reason = "staging exists and final path is free";
            return plan;
        }
        plan.action = RecoveryAction::failed;
        plan.reason = "staging and final file are both missing";
        return plan;
    }

    if (inputs.files.final_exists && !inputs.files.staging_exists) {
        plan.action = RecoveryAction::conflict;
        plan.reason = "final file exists without a VERIFIED record";
        return plan;
    }

    if (inputs.identity == IdentityProbeStatus::changed) {
        plan.action = RecoveryAction::restart_clean;
        plan.reason = "remote identity changed; old bytes are not mixed with the new resource";
        return plan;
    }

    plan.action = RecoveryAction::resume;
    plan.reason = inputs.journal.torn_tail ? "resume from validated prefix (torn tail)"
                                          : "resume from durable frontier";
    return plan;
}

std::vector<JournalRecord> compact_journal(const JournalScan& scan, RecoveredState& state,
                                           JournalHeader& header)
{
    header = scan.header;
    state = apply_records(scan.records);

    std::vector<JournalRecord> out;
    std::uint64_t sequence = 0;
    const auto push = [&](RecordKind kind, std::uint32_t block, std::uint64_t prefix,
                          std::vector<std::byte> payload) {
        JournalRecord record;
        record.sequence = ++sequence;
        record.block_index = block;
        record.durable_prefix = prefix;
        record.kind = kind;
        record.payload = std::move(payload);
        out.push_back(std::move(record));
    };

    if (state.has_identity) push(RecordKind::identity, 0, 0, encode_identity(state.identity));
    for (const auto& [block, prefix] : state.block_prefixes) {
        SummaryPayload summary;
        summary.block_index = block;
        summary.durable_prefix = prefix;
        push(RecordKind::summary, block, prefix, encode_summary(summary));
    }
    if (state.has_state) push(RecordKind::state, 0, 0, encode_state(state.state));
    if (state.has_verified) push(RecordKind::verified, 0, 0, encode_verified(state.verified));
    if (state.has_place_intent) {
        push(RecordKind::place_intent, 0, 0,
             encode_basename(BasenamePayload{state.place_intent_name}));
    }
    if (state.has_placed) {
        push(RecordKind::placed, 0, 0, encode_basename(BasenamePayload{state.placed_name}));
    }
    return out;
}

} // namespace zeyqen::journal
