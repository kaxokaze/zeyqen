# M5 Evidence Log

Environment: Windows 10 22H2, NTFS, MSVC 14.44, clang-cl 23.1.7, CMake 4.4.4.

## M5.1 … M5.x — Headless download product (engine and CLI)

```text
Task ID:            M5 (engine lifecycle + CLI slice)
Goal:               Connect probe, planner, streams, writer and journal into a
                    working download; add durable resume, verification,
                    no-overwrite placement and a CLI.
Files changed:      core/download/include/zeyqen/download/{engine,filename,sha256,state_paths}.h
                    core/download/src/{engine,filename,sha256,state_paths}.cpp
                    app/main.cpp, app/CMakeLists.txt
                    core/storage/{include/zeyqen/storage/placement.h,src/placement.cpp}
                    core/writer/{include/zeyqen/writer/positional_writer.h,
                                 src/positional_writer.cpp}
                    tests/unit/download/engine_test.cpp
                    tests/unit/CMakeLists.txt
                    harness/{origin.mjs,http-run.mjs}
Design decision:    - Ranged downloads use 1 MiB planner blocks; each stream owns
                      one block at a time from an atomic block queue.
                    - Streams write through one mutex-guarded positional writer;
                      the written interval set publishes the contiguous frontier.
                    - Checkpoints run on bounded durability workers: staging
                      flush, PROGRESS append, journal flush.
                    - Pause is durable (STATE paused); resume replays the
                      journal, clamps the frontier to the staging size, and
                      re-probes identity.
                    - Verification is local SHA-256 of the staged file, then
                      VERIFIED -> PLACE_INTENT -> no-replace move -> PLACED.
                    - The CLI runs the download in the foreground; Ctrl+C
                      pauses. Cross-process commands need the IPC server.
Tests added:        engine_S01/S06/S07 (via harness/http-run.mjs):
                      - ranged multi-stream download completes and is placed;
                      - journal has VERIFIED and PLACED, digest matches;
                      - whole-file fallback (S06) and 403-on-range fallback (S07);
                      - existing destination file never replaced (numbered name);
                      - pause after >=1 MiB, then resume in a new session.
                    cli_version, cli_usage, cli_add_requires_url.
Commands run:       cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset clang-cl-debug && ctest --preset clang-cl-debug
                    .\build\debug\app\zeyqen.exe add http://127.0.0.1:<port>/file --dir <tmp> --name cli.bin --connections 4
Results:            MSVC: 20/20 passed. clang-cl: 20/20 passed.
                    CLI download: 8 MiB completed, listed as completed.
Known defects found: - Sequential resume wrote the byte-0 body at the frontier
                      offset (corruption) - fixed by discarding the held prefix.
                    - S07 rejected a resume range - sequential mode now never
                      sends Range.
                    - Session sockets ran after the probe's Winsock runtime was
                      destroyed (WSANOTINITIALISED) - fixed with a
                      process-lifetime runtime.
                    - Harness origin crashed on client abort (EPIPE) - fixed.
Known limits:       - No IPC yet; pause/cancel of a running download works only
                      in the foreground process (Ctrl+C).
                      - One shared writer mutex serialises disk writes.
                      - Multi-stream hedge and scheduler-driven ramp-up are not
                      wired into the engine yet.
                      - Speed limit is aggregate across streams.
Risk introduced:    The engine now writes real files; all paths above are covered
                    by the tests listed.
Next smallest task: M6 TUI view model and renderer.
```
