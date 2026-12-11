# ZEYQEN test harness

Deterministic local HTTP origin, shims and drivers used by integration and
performance tests. Node.js only, no runtime dependencies.

## Requirements

- Node.js 20 or newer (`node --version`).
- No network access: everything binds to `127.0.0.1`.

## Commands

```text
# one download, one connection
node harness/driver/run.mjs --scenario S01 --size 8MiB --connections 1

# four downloads in parallel, four ranged connections each
node harness/driver/run.mjs --scenario S01 --size 8MiB --connections 4 --downloads 4

# throttled transfer (per connection)
node harness/driver/run.mjs --scenario S02 --size 8MiB --connections 4 --throttle 524288

# probe one shim and print status, headers and body digest
node harness/driver/probe.mjs --scenario S07 --size 32KiB

# background origin for manual work
node harness/ctl.mjs start --scenario S01
node harness/ctl.mjs status
node harness/ctl.mjs inspect --lines 50
node harness/ctl.mjs stop
node harness/ctl.mjs reset

# harness calibration (not a ZEYQEN performance result)
node harness/calibrate.mjs
```

`run.mjs` writes a result JSON to `harness/results/` (ignored by git) or to
`--out`. It verifies every received byte against the deterministic content
generator and checks that ranged responses cover the file exactly once.
`--no-verify` skips the byte comparison (not recommended).

## Scenarios

| ID | Behaviour |
|---|---|
| S01 | Single unlimited origin, ranges honoured |
| S02 | Per-connection throttle (`--throttle`, default 512 KiB/s) |
| S03 | Connection cap (1 concurrent connection) |
| S04 | Stalled connection after 128 KiB for 4 s |
| S05 | Range disabled (200 full body) |
| S06 | Range ignored (200 full body, no `Content-Range`) |
| S07 | 403 on any ranged request |
| S08 | 416 with `Content-Range: bytes */size` |
| S13 | HTML login page (200, `text/html`) |
| S24 | Redirect chain: `/file` -> `/r/1` -> `/r/2` -> absolute `http://localhost:<port>/r/3` -> `/file-final` |

All scenarios also support `--size` and, where applicable, `--throttle`.
The origin logs one JSON line per request to `harness/logs/`.

## Calibration tolerance

The plan records a harness calibration of 8 MiB at 512 KiB/s per connection:
single connection 15.89 s, four ranges 3.85 s, approximately 4.12x, waste
ratio 1.000. The plan does not state a numeric tolerance, so this harness
defines one:

- single and four-range durations: within 15% of the reference;
- speedup ratio: within 15% of 4.12;
- waste ratio: within 0.001 of 1.000.

Latest measured result: `harness/calibration/summary.json`. This is a
property of the harness, not of ZEYQEN.
