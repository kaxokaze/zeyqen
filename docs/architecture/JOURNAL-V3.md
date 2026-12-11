# Journal v3 — frozen format

Status: approved for implementation (M3.1)
Supersedes: research-package journal v2 (never shipped)

All integers are little-endian. No implicit padding. Every reserved field must
be zero and is validated on read.

## Header (64 bytes)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Magic `ZJNL` |
| 4 | 2 | Version = 3 |
| 6 | 2 | Header length = 64 |
| 8 | 4 | Header CRC32C, computed with this field zeroed |
| 12 | 4 | Reserved = 0 |
| 16 | 16 | Download ID |
| 32 | 8 | Total size; 0 = unknown |
| 40 | 4 | Block size; 0 = sequential mode |
| 44 | 4 | Block count |
| 48 | 4 | Flags |
| 52 | 8 | Reserved = 0 |
| 60 | 4 | Reserved = 0 |

A header with a bad magic, version, length, CRC or non-zero reserved field is
rejected; its file is quarantined, never guessed.

## Record prefix (32 bytes)

| Offset | Size | Field |
|---:|---:|---|
| 0 | 8 | Sequence number, strictly increasing from 1 |
| 8 | 4 | Block index or pseudo-block |
| 12 | 8 | Committed contiguous prefix length |
| 20 | 1 | Record kind |
| 21 | 1 | Reserved = 0 |
| 22 | 2 | Total record length = 32 + payload length |
| 24 | 4 | CRC32C of the entire record with this field zeroed |
| 28 | 4 | Payload length |
| 32 | N | Payload |

Maximum record length: 65535 bytes (the field is u16). Maximum payload for the
current kinds is bounded by the IDENTITY schema below.

CRC32C: reflected polynomial `0x82F63B78`, init `0xFFFFFFFF`, final xor
`0xFFFFFFFF`. Test vector: ASCII `123456789` = `0xE3069283`.

## Record kinds

| Value | Name | Payload |
|---:|---|---|
| 0 | PROGRESS | empty |
| 1 | IDENTITY | see below |
| 2 | STATE | u32 state, u32 reserved |
| 3 | VERIFIED | u64 total size, 32-byte SHA-256, u32 verify flags, u32 reserved |
| 4 | SUMMARY | u32 block index, u32 reserved, u64 durable prefix |
| 5 | PLACE_INTENT | u16 name length, u16 reserved, UTF-8 basename |
| 6 | PLACED | u16 name length, u16 reserved, UTF-8 basename |
| 7 | FILL_FRONTIER | u64 frontier |

### IDENTITY payload

| Size | Field |
|---:|---|
| 8 | Total size (0 = unknown) |
| 4 | Flags: bit 0 strong ETag, bit 1 Last-Modified |
| 4 | Reserved = 0 |
| 32 | SHA-256 of the final URL |
| 2 | ETag length (≤ 256) |
| 2 | Reserved = 0 |
| n | ETag bytes |
| 2 | Last-Modified length (≤ 256) |
| 2 | Reserved = 0 |
| n | Last-Modified bytes |

### PLACE_INTENT / PLACED

Basename length ≤ 255 bytes. No directory path is ever stored in a journal
payload; the destination directory is owned by the queue metadata.

## Validation rules

- Sequence numbers strictly increase; duplicates or regressions stop the scan.
- `total_length`, `payload_length` and the kind's payload schema must agree.
- Reserved fields must be zero.
- The scan stops at the first bad length, CRC, sequence, kind or payload. All
  records before it are applied; the file is truncated to the last valid
  record length on recovery.
- A record is never applied before its CRC validates.

## Durability ordering

Data flush always precedes journal append; journal append always precedes
journal flush. A progress record is published only after its flush completes.
Placement order: VERIFIED (flushed) → PLACE_INTENT (flushed) → no-replace
write-through move → PLACED (flushed).
