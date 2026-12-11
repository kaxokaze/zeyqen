# M0 Evidence Log

Running record of executed M0 tasks. A task appears here as `VERIFIED` only
when the listed commands were actually run and their results observed.

## Environment snapshot

| Item | Value |
|---|---|
| Date | 2026-12-12 |
| OS | Windows 10 22H2, build 10.0.19045, x64 |
| CPU | 11th Gen Intel Core i3-1115G4 @ 3.00 GHz |
| git | 2.56.1 |
| Node.js | v24.22.0 |
| CMake | 4.4.4 (installed 2026-12-12) |
| Ninja | installed 2026-12-12 |
| MSVC / Windows SDK | MSVC 14.44 via Build Tools 17.14.37930.15, installed 2026-12-12 |
| Remote | `https://github.com/kaxokaze/zeyqen`, `main` = `b1e7ec0`, SHA-256 object format |

Environment finding: the remote repository uses the SHA-256 object format.
A local repository must be created with `git init --object-format=sha256` (or
cloned) before fetching. ADR-0001 records this.

---

## ZQ-M0-01 — Repository bootstrap and branch policy

```text
Task ID:           ZQ-M0-01
Goal:              Establish local repository on origin/main; commit policy baseline.
Files changed:     .gitignore, .editorconfig, .clang-format, SECURITY.md,
                   docs/decisions/ADR-0001-branch-policy.md,
                   docs/development/M0-IMPLEMENTATION-BREAKDOWN.md
Design decision:   ADR-0001 - trunk main, short-lived branches, documented
                   pre-CI local merge exception, SHA-256 object format.
Tests added:       None (configuration task).
Commands run:      git init --object-format=sha256
                   git fetch origin
                   git checkout -B main origin/main
                   git rev-parse --show-object-format
                   git log --oneline -1
Results:           object format sha256; main = b1e7ec0 (matches remote HEAD).
                   Branch chore/m0-01-repository-baseline merged locally as 7d74cd6.
Known limits:      README not yet updated (belongs to ZQ-M0-03 with development docs).
                   Planning pack and working logo PNGs are excluded locally via
                   .git/info/exclude pending a repository placement decision.
                   Nothing pushed to origin.
Risk introduced:   None; local repository only.
Next smallest task: ZQ-M0-02 (CMake skeleton), blocked on MSVC toolchain.
```

## ZQ-M0-10 / ZQ-M0-11 — Harness origin and shims

```text
Task ID:           ZQ-M0-10, ZQ-M0-11
Goal:              Deterministic local HTTP origin with the required scenario shims.
Files changed:     harness/origin.mjs, harness/scenarios.json, harness/lib/content.mjs,
                   harness/lib/util.mjs, harness/lib/client.mjs, harness/lib/origin-process.mjs
Design decision:   Node built-ins only; deterministic 64 KiB content block so any byte
                   is recomputable from its offset; scenarios are data in scenarios.json.
Tests added:       Scripted ranged download with per-byte verification and coverage check.
Commands run:      node harness/driver/run.mjs --scenario S01 --size 8MiB --connections 4
                   node harness/driver/probe.mjs --scenario S06|S07|S08|S13|S24
Results:           4 ranged connections: 8 MiB, coverage ok, waste 1.0000, content verified.
                   S06 -> 200 full body, no Content-Range.
                   S07 -> 403 on ranged request.
                   S08 -> 416, Content-Range: bytes */32768.
                   S13 -> 200 text/html login page.
                   S24 -> /file -> /r/1 -> /r/2 -> http://localhost:<port>/r/3 -> /file-final -> 206.
Known limits:      Multipart byte ranges are not served (single Range only).
Risk introduced:   None; test-only tooling.
Next smallest task: ZQ-M0-12 driver.
```

## ZQ-M0-12 / ZQ-M0-13 / ZQ-M0-14 — Driver, control command, calibration

```text
Task ID:           ZQ-M0-12, ZQ-M0-13, ZQ-M0-14
Goal:              Multi-download driver with JSON output, harness control command,
                   reproduced calibration.
Files changed:     harness/driver/run.mjs, harness/driver/probe.mjs, harness/ctl.mjs,
                   harness/calibrate.mjs, harness/README.md,
                   harness/calibration/{calibration-1c,calibration-4c,summary}.json
Design decision:   Per-request connections (keepAlive off) so throttling and caps are
                   observable; absolute-schedule pacer to avoid cumulative sleep drift.
Tests added:       Byte-level verification, interval coverage check, calibration tolerance check.
Commands run:      node harness/driver/run.mjs --scenario S01 --size 1MiB --downloads 2
                   node harness/calibrate.mjs
Results:           Two parallel downloads: coverage ok, waste 1.0000.
                   Calibration (8 MiB, 512 KiB/s per connection):
                     single 16008 ms (reference 15890, +0.7%)
                     four   4019 ms (reference 3850, +4.4%)
                     ratio  3.983  (reference 4.12, -3.3%)
                     waste  1.000
                   summary.json pass = true.
Known limits:      Calibration tolerance (15%) was defined by this harness because the
                   plan does not specify a numeric tolerance. It is documented in
                   harness/README.md.
                   This is harness calibration, not ZEYQEN performance.
Risk introduced:   None; test-only tooling.
Next smallest task: ZQ-M0-02 after the MSVC toolchain is available.
```

## ZQ-M0-02 / ZQ-M0-04 … ZQ-M0-07 — Build skeleton, common library, executables, first tests

```text
Task ID:           ZQ-M0-02, ZQ-M0-04, ZQ-M0-05, ZQ-M0-06, ZQ-M0-07
Goal:              Configured CMake project with presets, common library with build
                   metadata, both executable targets and a CTest-wired test executable.
Files changed:     CMakeLists.txt, CMakePresets.json, cmake/CompilerOptions.cmake,
                   core/common/{CMakeLists.txt,include/zeyqen/common/*,src/version.cpp},
                   app/{CMakeLists.txt,main.cpp}, host/{CMakeLists.txt,main.cpp},
                   tests/unit/{CMakeLists.txt,test_harness.h,common/version_test.cpp},
                   tools/scripts/msvc-env.ps1
Design decision:   Ninja + MSVC presets; /W4 /WX /permissive- /utf-8 for owned code;
                   static CRT (MultiThreaded) as the current target; build metadata
                   generated from the git commit at configure time.
Tests added:       version_test (version and build-info invariants),
                   app_smoke, host_smoke (executables exit 0).
Commands run:      . .\tools\scripts\msvc-env.ps1
                   cmake --preset debug && cmake --build --preset debug && ctest --preset debug
                   cmake --preset release && cmake --build --preset release && ctest --preset release
Results:           Debug: 3/3 tests passed. Release: 3/3 tests passed.
                   zeyqen.exe -> "ZEYQEN 0.1.0 (0.1.0+6fb44cc Debug MSVC 19.44.35230.0)"
                   zeyqen-host.exe -> "zeyqen-host 0.1.0 (...)"
                   Deliberate failure: replacing a check with kVersion == "0.0.0-bogus"
                   produced "Test #1: version_test ... Failed" with the exact source line;
                   after reverting, 3/3 passed again.
Known limits:      clang-cl preset is committed but not yet verified (clang-cl not
                   installed locally; belongs to ZQ-M0-09).
Risk introduced:   None.
Next smallest task: ZQ-M0-03 (docs/DEVELOPMENT.md).
```

---

## Status summary

| Task | Status |
|---|---|
| ZQ-M0-01 | VERIFIED (local) |
| ZQ-M0-02 | VERIFIED (MSVC) |
| ZQ-M0-03 | VERIFIED |
| ZQ-M0-04 | VERIFIED |
| ZQ-M0-05 | VERIFIED |
| ZQ-M0-06 | VERIFIED |
| ZQ-M0-07 | VERIFIED |
| ZQ-M0-08 | VERIFIED — GitHub Actions run 48856689919 |
| ZQ-M0-09 | VERIFIED — clang-cl job in run 48856689919 |
| ZQ-M0-10 | VERIFIED |
| ZQ-M0-11 | VERIFIED |
| ZQ-M0-12 | VERIFIED |
| ZQ-M0-13 | VERIFIED |
| ZQ-M0-14 | VERIFIED |

## ZQ-M0-08 / ZQ-M0-09 — CI

```text
Task ID:           ZQ-M0-08, ZQ-M0-09
Goal:              Pull-request CI building and testing with MSVC and clang-cl.
Files changed:     .github/workflows/ci.yml
Design decision:   windows-2022 runner; MSVC debug and release matrix via presets;
                   separate clang-cl job; harness smoke job with ranged download and
                   shim probes; test logs and build metadata uploaded as artifacts.
Tests added:       None (pipeline task).
Commands run:      gh run watch 48856689919
Results:           Run 48856689919 passed:
                     MSVC (debug)     - configure, build, test, metadata, artifact upload
                     MSVC (release)   - configure, build, test, metadata, artifact upload
                     clang-cl (debug) - configure, build, test
                     Harness smoke    - 4 ranged connections x 2 downloads, probes S06/S07/S24
Known limits:      First run (48856301076) failed: actions/checkout initialises a
                   SHA-1 repository and cannot fetch from this SHA-256 repository.
                   Replaced with an explicit git init --object-format=sha256 +
                   fetch $GITHUB_REF + checkout FETCH_HEAD step in each job.
                   Node 20 deprecation warnings remain for third-party actions
                   (ilammy/msvc-dev-cmd@v1, actions/upload-artifact@v4).
Risk introduced:   None.
Next smallest task: M0 exit review, then M1.1 (Winsock/IOCP spike).
```

---

Open items:

- Decide placement of the supplied planning pack in the repository.
- The remote repository is canonical at `https://github.com/zeyqen/zeyqen` (the
  old `kaxokaze/zeyqen` URL redirects); the local remote has been updated.

Late observations:

- `harness/ctl.mjs start` initially left the parent process alive because the
  detached child's stdout pipe kept the event loop open. Fixed by closing the
  pipe after the listening line is read and re-verifying start/status/inspect/stop.

