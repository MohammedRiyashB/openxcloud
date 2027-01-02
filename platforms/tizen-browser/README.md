# TV Browser for Samsung Tizen

A standalone, remote-friendly WGT browser shell for Samsung Smart TVs, targeted at Tizen 5.5 and the TV's existing Samsung Web Runtime.

## Target device

- Samsung UA32T4310BKXXL
- Tizen 5.5
- Observed browser User-Agent: Chrome/94.0.4606.31
- This project does not bundle Chromium or update Samsung's embedded engine.

## What this build does

- Remote-friendly address/search bar and navigation controls
- Up to four in-app tabs
- Local bookmarks
- Browser diagnostics for WebGL, WebRTC, WebAudio, WebAssembly, Gamepad, and media codecs
- Back-key handling for Samsung TV remotes
- External-browser handoff using Tizen Application Control
- GeForce NOW, Xbox Cloud Gaming, YouTube, and Google shortcuts open in the TV Internet Browser

## Important limitation

This WGT uses the Web Runtime already provided by the TV. It is not a replacement Chromium engine.

Pages typed into the address bar are initially displayed in an iframe. Websites can prohibit iframe embedding with X-Frame-Options or Content-Security-Policy frame-ancestors, so a blank or blocked iframe is not necessarily a network failure. Use the **↗** button to ask Tizen to open the current URL in the system TV Internet Browser. This handoff uses the documented `http://tizen.org/appcontrol/operation/view` Application Control and requires the public `http://tizen.org/privilege/application.launch` privilege.

The system browser handoff depends on the TV having an application registered to handle web-page view requests. If no compatible handler is registered, the app reports the launch error. DRM playback, protected media, login popups, downloads, external protocols, and cloud-gaming input still depend on the TV's actual browser and hardware support.

A normal WGT cannot bypass website framing security policies, replace Samsung's browser engine, or become a full independent browser with privileged top-level navigation.

## Build

GitHub Actions validates the JavaScript, checks the manifest and required APIs, packages a clean unsigned WGT, and uploads the artifact.

For local validation:

    node --check platforms/tizen-browser/app/browser.js
    python3 platforms/tizen-browser/scripts/check_browser.py

## Signing and installation

The workflow intentionally creates an unsigned WGT. Download the artifact, then sign it with your own Samsung TV-authorized Tizen certificate profile before installing it. Keep private author and distributor keys/passwords off GitHub and out of the repository.
