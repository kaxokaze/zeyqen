# M3 Evidence Log

Environment: Windows 10 22H2, NTFS, MSVC 14.44, clang-cl 23.1.7, CMake 4.4.4.

## M3.1 … M3.4 — Journal v3, queue metadata and recovery

```text
Task ID:            M3.1, M3.2, M3.3, M3.4
Goal:               Freeze journal v3, implement the codec, queue metadata and
                    the recovery planner with compaction.
Files changed:      docs/architecture/JOURNAL-V3.md
                    core/journal/{CMakeLists.txt,
                      include/zeyqen/journal/{crc32c,journal_record,journal_codec,
                        journal_file,queue_metadata,recovery}.h,
                      src/{crc32c,journal_codec,journal_file,queue_metadata,recovery}.cpp}
                    tests/unit/journal/journal_test.cpp
Design decision:    - The frozen v3 layout is in docs/architecture/JOURNAL-V3.md:
                      64-byte header, 32-byte record prefix, kinds 0-7, CRC32C
                      (0x82F63B78), strict reserved-field validation.
                    - The scan stops at the first bad length, CRC, sequence,
                      kind or payload and reports a torn tail; recovery
                      truncates to the validated prefix.
                    - Byte truth wins over journal claims: the durable frontier
                      is clamped to the staging file size.
                    - Queue metadata is a separate bounded, CRC-protected file
                      with an owner-only protected DACL, written by
                      temp-flush-replace.
                    - Recovery is a pure planner over an injected local-file
                      snapshot and identity-probe status, implementing the
                      VERIFIED / PLACE_INTENT / PLACED crash matrix.
Tests added:        journal_test:
                      - CRC32C known vector.
                      - Header and record round-trips plus every rejection class.
                      - Every-byte truncation sweep over a representative journal.
                      - Every-byte, every-bit corruption sweep: no record
                        spanning the corruption is ever accepted.
                      - Duplicate/old sequence stops the scan; writer rejects
                        out-of-contract sequences.
                      - Queue metadata round-trip, bounds, CRC, owner-only ACL.
                      - Recovery matrix: resume, frontier clamp, identity
                        change, placement retry (same/new name), placement
                        complete, digest conflict, both-files-missing,
                        quarantine on ID and URL-hash mismatch.
                      - Compaction preserves effective state after rewrite+rescan.
Commands run:       cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset clang-cl-debug && ctest --preset clang-cl-debug
Results:            MSVC: 12/12 passed. clang-cl: 12/12 passed.
Known defects found: - IntervalSet used an iterator invalidated by erase
                      (heap corruption) - fixed.
                    - Queue metadata payload length was 4 bytes short - fixed.
                    - Scan tore the tail flag inconsistently for a bad header - fixed.
Known limits:       - Multi-block frontier reconciliation is conservative
                      (total clamped to the staging size).
                    - Compaction threshold policy and queue-directory ACL
                      validation are wired in M5.
                    - exFAT/ReFS/SMB journal placement tests remain hardware
                      dependent.
Risk introduced:    None; the journal is not yet on the product path.
Next smallest task: M4.1 planner.
```
