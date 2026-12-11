# M2 Evidence Log

Executed M2 tasks. A task is `VERIFIED` only when the listed commands were run
and their results observed.

Environment: Windows 10 22H2 (10.0.19045), NTFS system volume, MSVC 14.44,
clang-cl 23.1.7, CMake 4.4.4, Ninja 1.13.2.

---

## M2.1 … M2.5 — Storage and writer foundation

```text
Task ID:            M2.1, M2.2, M2.3, M2.4, M2.5
Goal:               Volume capability probe, positional writer with written
                    intervals and poisoning, staged fill fallback, bounded
                    durability executor, no-overwrite placement.
Files changed:      core/common/include/zeyqen/common/interval_set.h
                    core/common/src/interval_set.cpp
                    core/storage/{CMakeLists.txt,
                      include/zeyqen/storage/{volume_probe,placement}.h,
                      src/{volume_probe,placement}.cpp}
                    core/writer/{CMakeLists.txt,
                      include/zeyqen/writer/{positional_writer,durability_executor}.h,
                      src/{positional_writer,durability_executor}.cpp}
                    tests/unit/storage/storage_test.cpp
Design decision:    - Intervals are half-open, sorted, disjoint and merged.
                    - The staging file is opened overlapped, associated with the
                      IOCP, optionally sparse (FSCTL_SET_SPARSE), then extended
                      with FileEndOfFileInfo.
                    - Any write error poisons the writer permanently; overflow is
                      checked before each overlapped write.
                    - Staged fill writes zeroes in 16 MiB maximum steps with
                      pause/cancel callbacks and a separate fill frontier.
                    - The durability executor is a bounded queue with two
                      workers; submit returns false when full (backpressure).
                    - Placement uses MoveFileEx without REPLACE_EXISTING and
                      MOVEFILE_WRITE_THROUGH, numbered names on collision, and
                      refuses cross-volume staging.
Tests added:        storage_test:
                      - interval set merge/coverage/first-missing.
                      - volume probe: filesystem, sector size, capacity.
                      - positional writer: out-of-order writes tracked; overflow
                        poisons; poisoned writer keeps failing; content read back.
                      - staged fill: cancel after two steps stops at 32 MiB;
                        pause callbacks observed; full fill reaches the frontier.
                      - durability executor: both workers busy, queue bound
                        enforced, drain waits, work runs off the caller thread.
                      - placement: existing file never replaced, numbered name
                        chosen, two racing placements both survive.
Commands run:       cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset clang-cl-debug && ctest --preset clang-cl-debug
Results:            MSVC Debug: 11/11 passed. clang-cl Debug: 11/11 passed.
Known limits:       - exFAT/USB staged fill path is NOT RUN - HARDWARE REQUIRED
                      (only NTFS is available on this machine).
                    - Crash injection around placement needs the journal (M3).
                    - Journal is not written yet; the durability executor is
                      tested with synthetic tasks.
                    - Flush is exercised only through the executor test shape,
                      not against a live journal.
Risk introduced:    None. New modules, no product path yet.
Next smallest task: M3.1 freeze the journal v3 record specification.
```
