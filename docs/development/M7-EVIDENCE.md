# M7 Evidence Log

## M7.1 … M7.x — Native Messaging host and extensions

```text
Task ID:            M7 (host + extension slice)
Goal:               Native Messaging courier with caller validation, core
                    pipe client, and Chromium/Firefox extensions that cancel a
                    browser download only after durable acceptance.
Files changed:      host/{CMakeLists.txt,main.cpp,native_messaging.h,
                      native_messaging.cpp,caller_validation.h,
                      caller_validation.cpp,core_pipe_client.h,
                      core_pipe_client.cpp}
                    browser/{README.md,chromium/manifest.json,
                      chromium/background.js,firefox/manifest.json,
                      firefox/background.js}
                    tests/unit/host/host_test.cpp
                    tests/unit/CMakeLists.txt
Design decision:    - The host is a courier: it never parses or rewrites the
                      request JSON; the core validates it again.
                    - Caller validation is exact: chrome-extension://<id>/ with a
                      32-character a-p ID must appear in the allowlist. Empty
                      allowlist fails closed.
                    - Framing is bounded (1 MiB host->browser, 4 MiB
                      browser->host).
                    - If the core pipe is unavailable, the host answers
                      core_unavailable and the extension leaves the browser
                      download intact.
Tests added:        host_test: framing round-trip, oversized frame rejection,
                    clean EOF, origin allowlist accept/reject, fail-closed.
Commands run:       ctest --preset debug -R host_test
                    cmake --build --preset clang-cl-debug
Results:            host_test passed on MSVC; clang-cl builds clean.
Known limits:       - The core IPC pipe server does not exist yet (no daemon
                      process), so end-to-end submit/confirm/cancel is NOT RUN.
                    - Firefox is provisional: the host fail-closes when no
                      origin argument is passed; Firefox validation needs a
                      tested path.
                    - The host allowlist file is written by the installer.
Next smallest task: M8 installer.
```
