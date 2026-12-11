# Installer

Per-user Inno Setup package. No administrator rights, no service, no
machine-wide registry writes.

## Build

1. Build Release: `cmake --preset release && cmake --build --preset release`.
2. Compile: `iscc installer\inno\zeyqen.iss`.
3. Output: `dist\zeyqen-setup.exe`.

## What it installs

- `%LOCALAPPDATA%\ZEYQEN\zeyqen.exe` and `zeyqen-host.exe`.
- Native Messaging manifests under `%LOCALAPPDATA%\ZEYQEN\manifests`.
- HKCU registration for Chrome, Edge and Firefox native messaging hosts.
- Optional (unchecked) autostart entry running `zeyqen.exe --core`.

## Known gaps

- The extension IDs in `zeyqen.iss` are placeholders until the store listing
  (or a fixed manifest key) exists.
- `--core` (the IPC daemon) is not implemented yet, so the autostart option is
  not functional.
- The installer is unsigned until a certificate is purchased.
- `iscc` is required; it is not part of the repository.
