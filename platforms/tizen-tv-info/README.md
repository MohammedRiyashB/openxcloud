# TV Info Lab — Samsung Tizen TV Diagnostics

A standalone TV diagnostics WGT for Samsung Tizen 5.5. It is separate from TV Browser and does not modify the system browser.

## What it reports

- Samsung ProductInfo: model, model code, real model, firmware, ProductInfo plugin version, local set, Smart TV server version and supported panel flags when exposed.
- Tizen platform capabilities and SystemInfo properties: BUILD, CPU, DISPLAY, MEMORY, STORAGE, NETWORK, WIFI_NETWORK, ETHERNET_NETWORK, PANEL and SOURCE_INFO, when supported by the TV.
- Browser identity: full User-Agent, Chrome/Chromium token, AppleWebKit token, SamsungBrowser/Edge/Firefox/Opera tokens, navigator properties and User-Agent Client Hints when exposed.
- Chromium/Blink assessment: reports the Chromium token and clearly marks Blink version as not separately exposed.
- JavaScript engine: documents that ordinary web pages cannot read the exact V8 build version.
- Graphics: WebGL 1/2, WebGPU presence, renderer/vendor strings, GLSL version, texture and viewport limits, extension count.
- Web APIs: WebAssembly, WebRTC, WebAudio, MediaDevices, MediaRecorder, MSE, EME, Gamepad, Fullscreen, storage, observers and workers.
- Media probes: audio/video canPlayType, MSE MIME support, MediaRecorder MIME support and non-destructive EME key-system configuration probes.
- Network: online state, active connection type, gateway status and TV name where the Samsung Network API exposes them.

## Privacy

The report deliberately omits DUID, serial number, MAC address, IP address, BSSID, Wi-Fi SSID, passwords and tokens. SystemInfo objects are filtered before display and export. Review the report before sharing it.

## Limitations

A WGT uses the Samsung TV Web Runtime already installed on the device. This app inspects only what that runtime and the available Samsung APIs expose. It cannot read privileged kernel internals, the exact V8 version, hidden DRM keys or every physical component identifier. A User-Agent Chromium token is a browser-reported version string, not cryptographic engine attestation. A detected media codec or API does not guarantee playback on every website.

## Build

The workflow at .github/workflows/tizen-tv-info.yml validates the JavaScript, validates the manifest, creates a deterministic unsigned WGT and uploads an Actions artifact. Sign the result with your own Samsung-authorised certificate profile using Apps2Samsung before TV installation.

Target device:
- Samsung UA32T4310BKXXL
- Tizen 5.5
- Package ID: TVINFO0001
- Application ID: TVINFO0001.TVDiagnostics

No private signing certificates or keys are stored in this repository.
