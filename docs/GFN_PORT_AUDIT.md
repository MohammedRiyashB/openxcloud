# GeForce NOW port audit

Date: 2027-01-02

## Result

The existing application is not provider-neutral at the wire/session boundary. The Tizen
composition root currently owns Xbox-specific authentication, catalog, and stream adapters.
A GeForce NOW edition must provide its own adapters and must not relabel the existing Xbox
implementations.

## Existing integration points

- `AuthPort` covers sign-in, session restore, profile and sign-out. The current
  `XboxAuthClient` implements it with Microsoft device-code, Xbox Live and XSTS flows.
- `CatalogPort` exposes cloud games and recently played titles. The current
  `XboxCatalogClient` parses Xbox catalog and entitlement data.
- `SessionPort` exposes start, state, keep-alive and stop. The current
  `StreamSessionAdapter` constructs the Xbox `Stream` and performs Xbox session setup.
- `SignalingPort` describes SDP offer/answer and ICE candidate exchange. GFN NVST session
  setup is not the same as the existing Xbox SDP exchange.
- `TransportPort` currently models a WebRTC-style transport with control and input sends.
  It does not represent the separate NVST video datagram/SRTP path by itself.
- Tizen media output uses the existing stream pipeline and Samsung EMSS sink. Reuse is not
  approved until the GFN codec, packet format, timestamps, keying and audio format are proven
  compatible.

## GeForce NOW transport requirements

The OpenNOW project is an independent protocol research reference, not an NVIDIA SDK or
official client. Its documented native streamer separates:

1. RTSPS session negotiation.
2. A dedicated Mjolnir video socket carrying SRTP-protected video.
3. An NVST ICE/DTLS/SCTP bundle used for audio, microphone, RTCP and input/control traffic.

This means the existing Xbox WebRTC RTP receive pipeline cannot be treated as a drop-in GFN
video transport. The app needs a real NVST video receive/decrypt/depacketize implementation
and a separate, verified control/media channel.

OpenNOW's current Qt/Rust desktop streamer is not a Tizen WGT library. Its dependencies and
socket assumptions must be audited and ported deliberately; importing the desktop client or
spoofing its user-agent does not produce a Tizen-native client.

## Tizen 5.5 risks to verify

- Whether the current Emscripten 1.39.4.7/WASM runtime can provide the raw UDP socket behavior
  required by the dedicated GFN video socket. Existing browser-worker socket support is not
  proof of raw UDP compatibility.
- Whether a usable DTLS/SCTP implementation can operate over the required network path on
  this Tizen target.
- Whether the NVST SRTP key schedule, packet framing, timing and recovery can be implemented
  within the available crypto and memory budget.
- Whether the GFN codecs and audio formats can be decoded and fed into the TV's EMSS pipeline.
- Controller mapping, reconnect, pause, teardown and sustained playback on the actual TV.

## GFN account adapter progress

The branch now includes `GfnAuthClient`, implemented against the existing HTTP, storage and
clock ports. It performs service-provider discovery, NVIDIA OAuth device authorization,
cancellable device-code polling, token refresh, user-info profile lookup, scoped persistence,
and exposes the signed ID token plus streaming-service base URL through
`SessionAuthPort`. The account adapter is compiled into the Tizen platform target and has
scripted host tests.

The current provider flow is based on the public implementation reference
[OpenNOW-Switch](https://github.com/OpenCloudGaming/OpenNOW-Switch), whose repository is
MIT-licensed. The client ID, device identity headers and endpoints are reverse-engineered
client details, not an NVIDIA-supported SDK contract; NVIDIA can change or reject them.
This branch has not verified account login against a live NVIDIA account.

## Work completed in this branch

- Added the isolated `packages/gfn/` CMake package. It depends on core ports and the existing
  JSON target, not on Xbox protocol code or SDL.
- Added a fail-closed `RuntimeCapabilities` contract for the distinct NVST paths.
- Added the GFN device-code account adapter and wired it into the Tizen target's build graph.
- Added deterministic host tests for transport readiness and scripted device-code sign-in,
  profile mapping, token persistence and session restore.
- Kept the existing Xbox source tree unchanged.

This readiness contract is policy groundwork only. It is not connected to the Tizen app and
does not implement NVIDIA sign-in, catalog access, session creation, NVST encryption,
video/audio decoding, or controller streaming. The branch does not yet produce a working
GeForce NOW client or a GFN WGT.

## Next engineering steps

1. Identify and document the exact GFN account/session flows used by the independent reference,
   including credential storage and service terms.
2. Prototype RTSPS/NVST handshakes and parsers on the host with sanitized fixtures.
3. Verify raw UDP, DTLS and SCTP feasibility on the target platform before implementing the
   complete Tizen media path.
4. Implement separate GFN authentication, catalog, session, transport and media adapters.
5. Wire a dedicated GFN Tizen composition root and package identity only after the adapters
   have a real implementation.
6. Run host tests, a reproducible Tizen WGT build, and hardware verification on the target TV.

Do not commit NVIDIA credentials, cookies, tokens, private session data or packet captures
containing account identifiers.
