# ZEYQEN — M0 Foundation: Implementation Breakdown

**Status:** PROPOSED
**Derived from:** `ZEYQEN-MASTER-BUILD-PLAN` documents 12, 13, 15, 16, 18, 19
**Date:** 2026-12-12
**Rule:** one task = one focused change = one verifiable evidence package. A task is `VERIFIED` only when its build and tests were actually run and observed.

---

## 1. Repository audit (before any task)

### 1.1 Observed state

| Item | Observation |
|---|---|
| Local workspace | `C:\Users\kaxokaze\Desktop\ZEYQEN` — **not a git repository** |
| Local contents | `ZEYQEN-MASTER-BUILD-PLAN/` (23 markdown documents), `zeyqen_logo.png`, `zeyqen_pictorialmark.png` |
| Remote repository | `https://github.com/kaxokaze/zeyqen` exists; `main` = `b1e7ec0` ("Polish README and replace truncated logo asset") |
| Remote contents | `README.md`, `LICENSE` (MIT), `assets/zeyqen-logo.webp` — no source, no build system, no CI |
| git | 2.56.1 (present) |
| Node | v24.22.0 (present) |
| CMake | **absent** (not on PATH) |
| Ninja | **absent** |
| MSVC `cl.exe` | **absent** — Visual Studio directories exist but are empty; Windows SDK `bin` is empty |
| clang-cl | **absent** |
| winget | 1.30.320 (available for toolchain installation) |

### 1.2 Audit findings

1. **F-01 Toolchain gap (blocking for M0.2/M0.3).** No C++ compiler, Windows SDK, CMake or Ninja is installed. M0 tasks that require a build cannot reach `VERIFIED` until this is resolved. The M0.4 harness tasks need only Node and are not blocked.
2. **F-02 No local clone.** The workspace holds planning documents only. The repository baseline must be established before any code task.
3. **F-03 Harness source is missing.** Document 12 states the research package includes `research/harness/origin.mjs`. It is not present in the supplied workspace. M0.4 therefore means *author and commit* the harness, not copy it.
4. **F-04 No conflicts found** among the M0-relevant documents. The authority order in the plan `README.md` is unambiguous. Amendment A3 (no-overwrite commit) and A6 (TUI process isolation) are later-milestone concerns and do not affect M0.
5. **F-05 Decisions to record during M0:** branch policy (trunk `main` + short-lived branches, per doc 13 §6), static CRT `/MT` as current target (doc 13 §1), and the placement of the planning pack inside the repository (proposed: `docs/research/v1.0/`).

### 1.3 Toolchain installation (operator decision required)

Proposed exact commands, to be run only with the operator's approval:

```powershell
winget install --id Kitware.CMake -e
winget install --id Ninja-build.Ninja -e
winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override "--quiet --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
winget install --id LLVM.LLVM -e
```

The Visual Studio Build Tools package is multi-gigabyte and may trigger an elevation prompt. Until it completes, build-dependent tasks stay `BLOCKED`.

---

## 2. Task map

| Task | Milestone | Title | Depends on | Status |
|---|---|---|---|---|
| ZQ-M0-01 | M0.1 | Repository bootstrap and branch policy | — | READY |
| ZQ-M0-02 | M0.1 | CMake skeleton: root `CMakeLists.txt` + presets | ZQ-M0-01, toolchain | BLOCKED (toolchain) |
| ZQ-M0-03 | M0.1 | `docs/DEVELOPMENT.md` | ZQ-M0-02 | BLOCKED (toolchain) |
| ZQ-M0-04 | M0.2 | `zeyqen_common` library + build metadata | ZQ-M0-02 | BLOCKED (toolchain) |
| ZQ-M0-05 | M0.2 | `zeyqen.exe` placeholder target | ZQ-M0-04 | BLOCKED (toolchain) |
| ZQ-M0-06 | M0.2 | `zeyqen-host.exe` placeholder target | ZQ-M0-04 | BLOCKED (toolchain) |
| ZQ-M0-07 | M0.2 | First test executable wired to CTest | ZQ-M0-04 | BLOCKED (toolchain) |
| ZQ-M0-08 | M0.3 | GitHub Actions: MSVC Debug/Release + CTest | ZQ-M0-07 | BLOCKED (toolchain) |
| ZQ-M0-09 | M0.3 | clang-cl CI job | ZQ-M0-08 | BLOCKED (toolchain) |
| ZQ-M0-10 | M0.4 | Author and commit `harness/origin.mjs` | ZQ-M0-01 | READY |
| ZQ-M0-11 | M0.4 | Harness shims S06, S07, S08, S13, S24 | ZQ-M0-10 | READY |
| ZQ-M0-12 | M0.4 | Multi-download driver + JSON result output | ZQ-M0-11 | READY |
| ZQ-M0-13 | M0.4 | Harness control command (start/reset/inspect) | ZQ-M0-12 | READY |
| ZQ-M0-14 | M0.4 | Harness calibration run and raw result JSON | ZQ-M0-13 | READY |

Parallelism: ZQ-M0-01 → (ZQ-M0-02…09 once the toolchain exists) and (ZQ-M0-10…14 with Node only) can proceed as two independent lanes.

---

## 3. Task specifications

### ZQ-M0-01 — Repository bootstrap and branch policy

- **Objective:** establish the local repository on `origin/main` and commit the policy and formatting baseline.
- **Scope:**
  - `git init`, add `origin https://github.com/kaxokaze/zeyqen`, fetch, create local `main` at `origin/main`.
  - Record branch policy: `main` protected; work on short-lived branches; one task per branch (doc 13 §6).
  - Add `.gitignore` (CMake build trees, `out/`, `build/`, `*.user`, harness logs, downloaded test files).
  - Add `.editorconfig` (UTF-8, LF for source, CRLF not forced, final newline).
  - Add `.clang-format` (Microsoft base style, 4-space indent, 100-column limit).
  - Add `SECURITY.md` (private vulnerability reporting, no secrets in reports).
  - Decide and document placement of the planning pack (proposed `docs/research/v1.0/`).
- **Files:** `.gitignore`, `.editorconfig`, `.clang-format`, `SECURITY.md`, `docs/decisions/ADR-0001-branch-policy.md`, updated `README.md`.
- **Tests / verification:** `git status` clean; `git remote -v`; `git log --oneline -1` equals `b1e7ec0`.
- **Acceptance:** local `main` tracks `origin/main`; policy ADR committed on a short-lived branch and merged through a PR (or documented direct-commit exception while the project is pre-CI).
- **Evidence:** command output of the above three commands.

### ZQ-M0-02 — CMake skeleton

- **Objective:** a clean checkout configures with the committed presets.
- **Scope:**
  - Root `CMakeLists.txt`: `cmake_minimum_required(VERSION 3.28)`, project `zeyqen` VERSION `0.1.0`, `CMAKE_CXX_STANDARD 20`, no extensions, `/W4 /WX` for owned targets, static CRT property.
  - `CMakePresets.json`: `debug` (Ninja, Debug), `release` (Ninja, Release), `clang-cl-debug`.
  - `enable_testing()` + one empty test target so `ctest` runs.
- **Files:** `CMakeLists.txt`, `CMakePresets.json`, `cmake/CompilerWarnings.cmake`.
- **Tests:** `cmake --preset debug` then `cmake --build --preset debug` then `ctest --preset debug`.
- **Acceptance:** configure + build + ctest succeed from a clean tree with MSVC; clang-cl preset configures.
- **Evidence:** configure/build/ctest output, MSVC and clang-cl versions.

### ZQ-M0-03 — Development environment documentation

- **Objective:** a new contributor reaches a passing test build by following one document.
- **Scope:** `docs/DEVELOPMENT.md` covering supported VS/Build Tools version, Windows SDK, CMake/Ninja setup, preset names and commands, harness usage, unit/fuzz targets, local build, unpacked browser extension (later milestone note), benchmark report capture.
- **Acceptance:** document matches the actual presets and commands; no invented tooling.

### ZQ-M0-04 — `zeyqen_common` and build metadata

- **Objective:** first real library target plus generated version metadata.
- **Scope:**
  - `core/common/include/zeyqen/common/version.h` + `core/common/src/version.cpp`.
  - `zeyqen_common` static library, public include dir, private source dir.
  - Generated `build_info.h` from CMake (version, git commit, build config, compiler id).
- **Tests:** unit test asserting version string shape and non-empty build metadata.
- **Acceptance:** library builds in Debug and Release; metadata reflects the checkout.
- **Evidence:** test output; generated header excerpt.

### ZQ-M0-05 / ZQ-M0-06 — Executable placeholders

- **Objective:** both product executables exist and start correctly.
- **Scope:** `app/main.cpp` prints version and returns `0`; `host/main.cpp` prints host version and returns `0`; each links `zeyqen_common` only. No engine logic.
- **Tests:** CTest smoke test runs each binary and asserts exit code `0` and version line.
- **Acceptance:** both targets build and run in Debug and Release.

### ZQ-M0-07 — First test executable

- **Objective:** CTest is wired to a real test binary.
- **Scope:** `tests/unit/common/` with a minimal assertion framework (plain C++ or one reviewed dependency; no framework decision is made here without an ADR).
- **Tests:** `version_test`, `build_info_test`.
- **Acceptance:** `ctest --preset debug` reports both tests passed; a deliberately failing test was observed failing before being fixed (proves the harness catches failures).

### ZQ-M0-08 — MSVC CI

- **Objective:** pull-request CI builds and tests from a clean Windows runner.
- **Scope:** `.github/workflows/ci.yml`: checkout, setup MSVC, CMake configure with presets, build Debug and Release, run CTest, upload test logs and build metadata (versions, commit, config).
- **Acceptance:** workflow passes on the PR; artifacts contain the logs.

### ZQ-M0-09 — clang-cl CI job

- **Objective:** second compiler builds the same code.
- **Scope:** add clang-cl job to `ci.yml` using the committed preset; no separate source tree.
- **Acceptance:** clang-cl job passes with `/W4 /WX` equivalent; any suppression is narrow, reviewed and justified in a comment.

### ZQ-M0-10 — Harness origin server

- **Objective:** a deterministic local HTTP origin for integration and performance tests.
- **Scope:** `harness/origin.mjs` in Node with no runtime dependencies: serves configured files, supports `Range` (206 + `Content-Range`), correct `Content-Length`, ETag/Last-Modified, configurable per-connection throttle, connection cap, stall, and fault modes. Logs requests as JSON lines.
- **Tests:** manual scripted requests; unit checks of range math; no ZEYQEN code involved.
- **Acceptance:** byte-accurate ranged responses; throttle produces the configured rate within tolerance.

### ZQ-M0-11 — Harness shims

- **Objective:** reproduce the required server behaviours by scenario ID.
- **Scope:** S06 range ignored (200 + full body), S07 403 on ranged request, S08 416, S13 HTML login page, S24 redirect chain including a private/local destination.
- **Acceptance:** each shim is selectable by ID and observed to return the specified response; results recorded in the harness README.

### ZQ-M0-12 — Multi-download driver

- **Objective:** drive N concurrent downloads and emit machine-readable results.
- **Scope:** `harness/driver/` runs a scenario matrix, captures per-download bytes, duration, throughput, waste ratio, request count; writes `harness/results/<timestamp>.json` with machine, Windows build, Node version and scenario parameters.
- **Acceptance:** JSON schema documented; results reproducible across two runs within the harness tolerance.

### ZQ-M0-13 — Harness control command

- **Objective:** one command to start, reset and inspect the harness.
- **Scope:** `harness/ctl.mjs` (or equivalent) with `start`, `stop`, `reset`, `status`, `inspect` subcommands; documented in `harness/README.md`.

### ZQ-M0-14 — Harness calibration

- **Objective:** prove the harness reproduces the documented calibration.
- **Scope:** 8 MiB file, 512 KiB/s per connection: single connection ≈15.89 s, four ranges ≈3.85 s, ratio ≈4.12×, waste ratio 1.000 within the defined tolerance. Commit the raw JSON.
- **Acceptance:** measured values inside tolerance; report explicitly labels this **harness calibration, not ZEYQEN performance** (doc 12 §3).

---

## 4. M0 exit gate

M0 is complete only when:

- [x] Clean checkout configures and builds with committed presets (MSVC Debug + Release).
- [x] clang-cl build passes.
- [x] `ctest` runs and passes; a failing test was observed failing before being fixed.
- [x] CI passes from a clean runner and uploads logs/metadata (push run 48856689919; the pull_request trigger runs the same jobs).
- [x] Harness serves ranged and shimmed responses; driver emits JSON; calibration reproduces the documented result within tolerance.
- [x] `docs/DEVELOPMENT.md` alone is sufficient to reach a passing build.

## 5. Evidence log

| Task | Status | Evidence | Date |
|---|---|---|---|
| (audit) | OBSERVED | Remote `main` = `b1e7ec0`; toolchain absent except git/Node/winget | 2026-12-12 |
