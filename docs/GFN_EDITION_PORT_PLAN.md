# GeForce NOW edition port plan

## Goal

Create a separate GeForce NOW client edition for Samsung Tizen 5.5+ while preserving the existing Xbox Cloud Gaming edition on `main`.

This branch is a porting workstream, not a claim that GeForce NOW streaming already works on Tizen. A successful WGT build or install is not proof of authentication, session creation, media playback, audio, or controller support.

## Existing OpenXCloud architecture

The current project is a native C++17 TV client with platform composition roots. Its reusable areas include the SDL-based TV shell, navigation and focus handling, settings/storage abstractions, input mapping, media queues, transport interfaces, and Tizen EMSS media output.

The existing Xbox-specific adapters must not be relabelled as NVIDIA. In particular, Xbox device-code authentication, Xbox catalog/product identifiers, Cloud Gaming session creation, transfer authorization, keep-alive, and Xbox signaling are protocol-specific.

## Proposed GeForce NOW architecture

Implement a separate provider adapter set behind the existing domain ports:

- `GfnAuthAdapter`: NVIDIA/GeForce NOW account sign-in and credential/session handling, using only documented or independently verified flows.
- `GfnCatalogAdapter`: public catalog and account/library metadata, where available.
- `GfnSessionAdapter`: GFN session preparation, creation, polling, and teardown.
- `GfnSignalingAdapter`: GFN signaling and candidate exchange.
- `GfnTransportAdapter`: the GFN media transport and controller-input protocol.
- Tizen media adapter: reuse the existing Tizen media output only after verifying that the GFN stream codec, packetization, timing, and audio format match its contract.

Keep provider-specific wire fields and JSON outside `packages/core/`. Do not add NVIDIA wire vocabulary to the pure domain layer.

## Streaming research reference

Two independent references were examined: OpenCloudGaming/OpenNOW (modern native NVST) and
OpenCloudGaming/OpenNOW-Switch (browser-style WebRTC with a GFN-specific signaling WebSocket
and SDP preparation). This branch selects the WebRTC variant because OpenXCloud already uses
libdatachannel, ICE/DTLS-SRTP and H.264/Opus processing. Neither client is a drop-in Tizen WGT;
custom signaling, SDP, GFN input and hardware behavior still require a clean port.

References: https://github.com/OpenCloudGaming/OpenNOW and
https://github.com/OpenCloudGaming/OpenNOW-Switch

NVIDIA's public GeForce NOW SDK is aimed at integrating games, apps, launchers, and publisher services with GFN. It is not a turnkey third-party TV streaming-client SDK.

Reference: https://developer.nvidia.com/industries/game-development/geforce-now

## Tizen 5.5 constraints

- Preserve the Tizen 5.5 Chromium 69 JavaScript compatibility gate.
- Preserve the existing Samsung Emscripten 1.39.4.7 fastcomp and ARM32/WASM constraints.
- Do not assume the desktop OpenNOW Qt/Rust build can be compiled as a Tizen WGT.
- Validate codecs, hardware decode, audio output, input latency, TLS/DTLS, and sustained network performance on the actual UA32T4310BKXXL TV.
- No PC or local streaming host is part of the target architecture.

## Milestones

1. Inventory the current Xbox adapters and their interfaces, then document provider-specific dependencies.
2. Audit OpenNOW's license and the exact streamer modules/dependencies that could be ported.
3. Build isolated GFN protocol and parsing tests on the host before touching TV media output.
4. Implement provider adapters behind the existing ports without changing the Xbox edition.
5. Port only the minimal compatible transport/media pieces needed by the Tizen target.
6. Add a GFN-specific Tizen app identity, configuration, and WGT packaging.
7. Run host tests and Tizen build gates.
8. Hardware-test sign-in, catalog, session creation, video, audio, controller input, reconnect, and session teardown.

## Current status

- [x] Created the `gfn-edition` branch from the existing `main` commit.
- [x] Recorded this migration plan.
- [x] Audit current adapter boundaries and record the GFN NVST transport requirements.
- [ ] Complete protocol/dependency and authentication-flow audit.
- [ ] GFN authentication/catalog/session adapters.
- [ ] GFN media transport port.
- [ ] Tizen WGT packaging and hardware verification.

No NVIDIA credentials, user tokens, account cookies, or session secrets should be committed. The project remains independent and is not affiliated with NVIDIA.

## Implementation update (2027-01-02)

- [x] Added the isolated `packages/gfn/` CMake target.
- [x] Added fail-closed GFN WebRTC readiness gates for secure WebSocket signaling, PeerConnection, ICE, DTLS-SRTP, data channels, H.264/Opus decode, media sink and controller input.
- [x] Added deterministic host tests for all readiness gates.
- [x] Kept Xbox protocol and stream sources unchanged.
- [ ] Wire GFN WebRTC readiness to a real GFN signaling/transport adapter and the Tizen app.

See [GFN_PORT_AUDIT.md](GFN_PORT_AUDIT.md) for the boundary and platform audit. The readiness
contract is not an authentication or streaming implementation, and no working GFN WGT is
claimed by this commit series.

### Account adapter milestone (2027-01-02)

- `GfnAuthClient` now discovers the current provider through the GFN service URL endpoint.
- NVIDIA OAuth device-code authorize/token polling, cancellation, user profile, refresh and
  storage are implemented behind existing OpenXCloud ports.
- The Tizen platform target now compiles the GFN package; no Xbox protocol source was changed.
- Scripted host tests cover the authorization challenge, token exchange, profile, persistence,
  restore and cloud credential mapping.
- This is account integration only. Catalog, CloudMatch session lifecycle, GFN WebRTC signaling,
  input protocol and real TV playback remain unimplemented or unverified.

### CloudMatch session milestone (2027-01-02)

- Added a GFN-specific session request body and HTTP headers; no Xbox endpoint is reused.
- Added a persistent installation UUID shared by device sign-in and CloudMatch, plus a
  separate per-client UUID for the CloudMatch client header. CloudMatch uses the selected
  numeric launch-variant ID for both `appId` and `cmsId`, matching the reference.
- Added queue/provisioning/connecting/streaming state mapping, queue position extraction,
  signaling/session metadata retention and best-effort cleanup on rejected launch states.
- Added scripted host tests for start/poll/stop, device identity, invalid IDs and unsupported
  queue-ad flows.
- The Tizen runtime composition root remains Xbox-wired. GFN UI selection, game catalog,
  WebSocket signaling, peer negotiation, media, controller protocol and a working WGT remain
  outstanding.

### Transport selection correction (2027-01-02)

The implementation is following the OpenNOW-Switch WebRTC client architecture, not the
newer OpenNOW native Mjolnir/NVST streamer. The readiness test now covers the selected
WebRTC components. Tizen 5.5 compatibility is still unverified, and no claim of working
streaming is made.
