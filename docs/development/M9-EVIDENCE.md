# M9 Evidence Log (partial hardening pass)

Environment: Windows 10 22H2, MSVC 14.44, clang-cl 23.1.7.

## Security review pass

Applied the `security-review` skill checklist to the native codebase (the
web-specific items do not apply; input validation, secrets, sensitive data,
authorization and dependency rules were reviewed).

Findings and fixes:

| # | Finding | Severity | Fix |
|---:|---|---|---|
| 1 | Staging lived in the state directory, so placement to a different destination volume could never succeed (cross-volume move fails) | High (correctness/reliability) | Staging now lives on the destination volume as `.zeyqen-<id>.part`; destination directories are created idempotently |
| 2 | The installer never wrote the host origin allowlist, so the host always rejected callers | High (functionality) | Installer writes `allowed_origins.txt` and removes it on uninstall |
| 3 | Filename sanitizer had no direct tests | Medium | `filename_test` covers traversal, reserved names, reserved characters, control characters, trailing dots/spaces and length |

Reviewed and accepted as-is:

- Caller validation is exact-match on `chrome-extension://<id>/` and fails
  closed with an empty allowlist (`host_test`).
- Native Messaging frames are bounded in both directions.
- No secrets are logged: the journal stores a URL hash, the queue metadata
  stores the URL without credentials (the URL parser rejects userinfo), and no
  cookies, Authorization or proxy credentials are persisted.
- No third-party runtime dependencies.

Remaining, not fixed in this pass:

- The state directory relies on the user-profile ACL; only the queue metadata
  file applies an explicit owner-only DACL.
- Browser handoff end to end needs the core IPC daemon.
- 24-hour soak and the longer fuzz runs remain time-blocked.

```text
Commands run:       cmake --build --preset debug && ctest --preset debug
                    cmake --build --preset clang-cl-debug && ctest --preset clang-cl-debug
                    cmake --build --preset release && ctest --preset release
                    iscc installer\inno\zeyqen.iss + silent install/uninstall
Results:            MSVC Debug 23/23, clang-cl 23/23, Release 23/23.
                    Installer compiles; allowlist written; clean uninstall.
Next smallest task: core IPC daemon (unblocks browser handoff and tray).
```
