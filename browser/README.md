# Browser extension

## Load unpacked (development)

Chromium (Chrome/Edge): `chrome://extensions` -> Developer mode -> Load
unpacked -> `browser/chromium`.

Firefox: `about:debugging` -> This Firefox -> Load Temporary Add-on ->
`browser/firefox/manifest.json`.

## Native host registration

The host `com.zeyqen.host` must be registered with the browser and its
executable path must point at `zeyqen-host.exe`. The Inno installer writes:

- `HKCU\Software\Google\Chrome\NativeMessagingHosts\com.zeyqen.host`
- `HKCU\Software\Microsoft\Edge\NativeMessagingHosts\com.zeyqen.host`
- `HKCU\Software\Mozilla\NativeMessagingHosts\com.zeyqen.host`

Each registry value is the full path of the manifest JSON. The manifest's
`allowed_origins` (Chromium) or `allowed_extensions` (Firefox) must contain the
extension identity, and the host additionally validates the origin it receives
on the command line against `%LOCALAPPDATA%\ZEYQEN\allowed_origins.txt`.

For development without the installer, set `ZEYQEN_ALLOWED_ORIGINS` to the
extension ID (comma separated) before loading the host.

## Behaviour

The extension never cancels a browser download until the core has confirmed a
durable acceptance. If the core is unavailable or rejects the request, the
browser download stays untouched.
