# M8 Evidence Log

## M8.1 — Installer and Native Messaging registration

```text
Task ID:            M8 (installer slice)
Goal:               Per-user Inno Setup installer that lays down both
                    executables, registers Native Messaging for Chrome, Edge
                    and Firefox, and can be removed cleanly.
Files changed:      installer/inno/zeyqen.iss
                    installer/manifests/com.zeyqen.host.{chrome,firefox}.json.in
                    installer/README.md
                    docs/decisions/ADR-0002-update-verification.md
                    .gitignore
Design decision:    - PrivilegesRequired=lowest, {localappdata} install,
                      HKCU-only registry writes.
                    - Manifests are generated at install time because the host
                      path is only known then; the Windows path is JSON-escaped.
                    - Autostart is an unchecked optional task.
                    - Updater signature verification is blocked on an audited
                      Ed25519 dependency (ADR-0002); no unsigned path is shipped.
Tests added:        None automated; manual silent install/uninstall matrix.
Commands run:       iscc installer\inno\zeyqen.iss
                    zeyqen-setup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR=<temp>
                    <temp>\unins000.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
Results:            Compile succeeded with Inno Setup 6.7.3.
                    Install: zeyqen.exe, zeyqen-host.exe and both manifests
                    present; Chrome registry value points at the manifest;
                    manifest path correctly escaped and absolute.
                    Uninstall: registry key removed, install directory gone.
                    Setup artifact: 2,259,335 bytes,
                    SHA-256 D041BF33FAB06B722BD080D48C41F1DD0B53E10219163CF9224439E265008F2E
Known limits:       - Unsigned (Authenticode certificate not purchased).
                    - Extension IDs are placeholders until a store listing or
                      fixed manifest key exists.
                    - The optional autostart entry runs `--core`, which is not
                      implemented yet.
                    - Updater not shipped (ADR-0002).
Risk introduced:    Installer writes HKCU native-messaging keys; uninstall
                    verified to remove them.
Next smallest task: M9 hardening items that do not need unavailable hardware.
```
