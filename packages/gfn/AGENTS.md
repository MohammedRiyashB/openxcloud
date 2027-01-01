# GeForce NOW adapter package

This package owns only GeForce NOW-specific transport policy and adapters. It must not
modify or reinterpret Xbox protocol code in `packages/xbox/`.

## Invariants

- Keep provider wire fields and NVST packet parsing out of `packages/core/`.
- Treat the native NVST video datagram path separately from the ICE/DTLS/SCTP control and
  audio path. Do not route NVST video through the existing Xbox WebRTC RTP pipeline.
- Readiness is fail-closed: an unverified capability is false, not assumed available.
- Do not invent NVIDIA endpoints, authentication grants, packet formats, keys, or session
  responses. Add parsers only against captured, documented, or independently verified fixtures.
- Never persist or commit account cookies, access tokens, refresh tokens, or session secrets.
- Keep host tests deterministic and the implementation ISO C++17 with `-Wall -Wextra`.
- Tizen hardware support must be reported as unverified until tested on a physical TV.
