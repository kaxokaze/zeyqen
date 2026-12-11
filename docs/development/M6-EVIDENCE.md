# M6 Evidence Log

## M6.1 … M6.x — TUI client

```text
Task ID:            M6 (terminal UI slice)
Goal:               Terminal UI over durable state: list, select, details,
                    resume and cancel, with a non-interactive render mode.
Files changed:      app/tui.h, app/tui.cpp, app/main.cpp, app/CMakeLists.txt,
                    tests/unit/CMakeLists.txt
Design decision:    - The UI is a client: it reads queue metadata and journals
                      from disk and holds no download state.
                    - Plain ANSI renderer, no UI dependency. `tui --once`
                      renders one frame without a console and is testable.
                    - Keys: up/down, enter (details), r (resume), c (cancel),
                      d (refresh), q.
Tests added:        tui_once (CTest).
Commands run:       cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset clang-cl-debug
Results:            MSVC 21/21 before the M7/M8 additions; clang-cl build clean.
Known limits:       - The tray icon is NOT IMPLEMENTED: it needs the core
                      process and IPC, which do not exist yet.
                    - `tui_exit_does_not_stop_core` cannot be proven yet for the
                      same reason: the engine currently runs in the CLI
                      process. The UI is already process-separated in design.
                    - Pause of a running download from the TUI requires IPC.
Next smallest task: M7 browser host.
```
