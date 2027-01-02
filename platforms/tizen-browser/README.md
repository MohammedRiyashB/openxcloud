# TV Browser for Samsung Tizen

A standalone, remote-friendly WGT browser shell for Samsung Smart TVs, targeted at Tizen 5.5 and the TV's existing Samsung Web Runtime.

## Target device

- Samsung UA32T4310BKXXL
- Tizen 5.5
- Observed browser User-Agent: Chrome/94.0.4606.31
- The reported version is runtime information from the TV. This project does not bundle Chromium or update Samsung's embedded engine.

## Features in this first build

- TV remote-friendly address/search bar and navigation controls
- New tab, close tab, and up to four in-app tabs
- Home shortcuts for GeForce NOW, Xbox Cloud Gaming, YouTube, and Google
- Local bookmarks using localStorage
- Browser diagnostics for WebGL, WebRTC, WebAudio, WebAssembly, Gamepad, media codecs, and related APIs
- Back-key handling for Samsung TV remotes
- Tizen 5.5 WGT manifest and a GitHub Actions package workflow

## Important browser-engine limitation

This is a WGT web application. It uses the Web Runtime already provided by the TV and displays websites in an iframe. It is not a replacement Chromium engine, and page JavaScript cannot replace the TV's User-Agent or browser internals.

A website can refuse to load in an iframe with X-Frame-Options or Content-Security-Policy frame-ancestors. The browser shell cannot bypass those website security policies. DRM playback, protected media, login popups, downloads, external protocol handlers, and cloud-gaming input may also need native integration and real-TV testing. GeForce NOW and Xbox Cloud Gaming must be tested on the TV; their presence as shortcuts is not a claim of compatibility.

A full browser that controls top-level navigation and owns a separate WebView requires a native Tizen application and supported native WebView APIs. A normal WGT cannot turn its own page into a privileged system browser.

## Build

The GitHub Actions workflow at .github/workflows/tizen-browser.yml validates the source, packages the WGT using the repository's Tizen Studio build container, and uploads the package as an Actions artifact.

For local validation:

    node --check platforms/tizen-browser/app/browser.js
    python3 platforms/tizen-browser/scripts/check_browser.py

## Signing and installation

The GitHub Actions workflow intentionally creates an **unsigned WGT**. Download the artifact, then sign it locally with your own Samsung TV-authorized Tizen Studio certificate profile before installing it. Keep your private author and distributor keys/passwords off GitHub and out of the repository.

Typical local signing command (replace the profile name with the one configured in Tizen Studio):

    tizen package -t wgt -s YOUR_PROFILE -o signed -- TVBrowser_Tizen55.wgt

If your Tizen Studio version does not accept a WGT file as package input, extract the WGT, sign the extracted widget directory, and package that directory instead.

## Test checklist on the actual TV

1. Install the WGT through the TV's developer installation flow.
2. Check remote focus movement, on-screen keyboard, Enter, Back, and tab controls.
3. Open ordinary HTTPS pages and check whether they permit iframe embedding.
4. Open the diagnostics report and compare detected capabilities against the TV's browser test results.
5. Test GeForce NOW and Xbox Cloud Gaming separately. Record frame restrictions, login behavior, video, audio, and controller behavior independently.
