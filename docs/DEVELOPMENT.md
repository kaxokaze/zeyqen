# Development

A new contributor should reach a passing test build by following this
document only.

## 1. Requirements

| Tool | Version | Notes |
|---|---|---|
| Windows | 10 22H2 or newer | Windows-first project |
| Visual Studio / Build Tools | 2022 or newer | Workload: Desktop development with C++, including the Windows SDK |
| CMake | 3.28 or newer | Presets are the only supported configuration |
| Ninja | 1.11 or newer | Generator used by every preset |
| Git | 2.29 or newer | The repository uses the SHA-256 object format |
| Node.js | 20 or newer | Test harness only |

The repository is a SHA-256 object-format git repository. Clone it normally;
if you create a local repository by hand, use `git init --object-format=sha256`
before adding the remote.

## 2. Toolchain environment

`cl.exe` is only on PATH inside a developer prompt. Either open
"x64 Native Tools Command Prompt for VS 2022", or dot-source the helper in a
normal PowerShell session:

```powershell
. .\tools\scripts\msvc-env.ps1
```

This imports the environment produced by `vcvars64.bat` from the newest
installation found by `vswhere`.

## 3. Presets

Committed presets:

| Preset | Build type | Compiler |
|---|---|---|
| `debug` | Debug | MSVC (cl) |
| `release` | Release | MSVC (cl) |
| `clang-cl-debug` | Debug | clang-cl |

Configure, build and test:

```powershell
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Release:

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Build trees go to `build/<preset>/` and are ignored by git.

clang-cl requires LLVM on PATH. The `clang-cl-debug` preset is verified in CI;
it is not verified on every developer machine.

## 4. Running the binaries

```powershell
.\build\debug\app\zeyqen.exe
.\build\debug\host\zeyqen-host.exe
```

Both print their version and build metadata and exit 0. They are
placeholders until the download engine exists.

## 5. Tests

- Unit tests live in `tests/unit/` and are registered with CTest from
  `tests/unit/CMakeLists.txt`.
- `ctest --preset debug --output-on-failure` shows failures with context.
- Property and fuzz targets will live in `tests/property/` and `tests/fuzz/`
  and are added in later milestones.

## 6. Test harness

Node.js, no dependencies:

```powershell
node harness/driver/run.mjs --scenario S01 --size 8MiB --connections 4
node harness/driver/probe.mjs --scenario S07 --size 32KiB
node harness/ctl.mjs start --scenario S01
node harness/ctl.mjs status
node harness/ctl.mjs stop
node harness/calibrate.mjs
```

See `harness/README.md` for the scenario table and the calibration tolerance.
Results go to `harness/results/` (ignored by git) or `--out`.

## 7. Browser extension

Not present yet (M7). When it lands, the unpacked extension is loaded from
`browser/chromium/` through the browser's "Load unpacked" developer flow.

## 8. Benchmark reports

The driver writes one JSON per run with host metadata, per-download wall time,
throughput and waste ratio. Commit only calibration or release-gate reports;
ordinary runs stay in `harness/results/`.

## 9. Repository map

```text
app/            zeyqen.exe entry point
host/           zeyqen-host.exe (Native Messaging host)
core/common/    shared types, version and build metadata
core/...        engine modules (added per milestone)
harness/        local origin, shims, driver, control command
tests/unit/     unit tests
docs/           development, decisions, evidence
tools/scripts/  developer helpers
```
