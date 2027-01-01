# GeForce NOW adapter package

This package owns only GeForce NOW-specific transport policy and adapters. It must not
modify or reinterpret Xbox protocol code in `packages/xbox/`.

## Invariants

- Keep provider wire fields and NVST packet parsing out of `packages/core/`.
- The selected client path is GFN browser-style WebRTC with custom GFN signaling/SDP and a
  standard PeerConnection, ICE, DTLS-SRTP and data channels. Keep native NVST/Mjolnir transport
  as a distinct alternative; do not mix its packet path into this adapter.
- Readiness is fail-closed: an unverified capability is false, not assumed available.
- Do not invent NVIDIA endpoints, authentication grants, packet formats, keys, or session
  responses. Add parsers only against captured, documented, or independently verified fixtures.
- Never persist or commit account cookies, access tokens, refresh tokens, or session secrets.
- Keep host tests deterministic and the implementation ISO C++17 with `-Wall -Wextra`.
- Tizen hardware support must be reported as unverified until tested on a physical TV.
