Current protocol reference: https://github.com/PripyatAutomations/rustyrig-doc/blob/main/reference/protocol/wire-v2.md
Verification and interoperability limitations: https://github.com/PripyatAutomations/rustyrig-doc/blob/main/verification.md

librrprotocol — RustyRig wire protocol and transport helpers
===========================================================

Status: under active development (December 2026). The current authoritative
wire schema is wire-schema.json. Its version is 2 and its WebSocket client
subprotocol is rustyrig.v2; server links use rustyrig-link.v2. The network
protocol major version is independent of RustyRig application release numbers
and of the local rrbridge IPC version.

START HERE
----------
- API.md: library API and ownership rules for C consumers.
- doc/wire-v2.md: protocol handshake, baseline CAP features, optional
  capabilities, interoperability limitations and implementation checklist.
- wire-schema.json: current compact JSON operation/field registry.
- wire-version.h: generated protocol version and WebSocket subprotocol.
- wire.h: compact encoder/decoder declarations and feature masks.
- tests/wire.c and tests/wire-vectors.jsonl: wire behavior and fixtures.

This library is shared by rrserver, rrclient, rrbridge and other RustyRig
components. It is not a complete client or server on its own. Install the
matching librustyaxe and librrprotocol development packages for consumers.

The compact wire registry rejects unsupported operations and unexpected
fields. Add new operations and fields to the authoritative schema and
regenerate/check the registry rather than treating arbitrary internal
dictionary keys as network fields. Version 2 has a required capability
baseline and optional feature negotiation. Optional descriptor metadata
is gated by the negotiated peer feature mask; this is not a generic
forward-compatible bypass for control or authentication operations.

Compatibility and security
--------------------------
- v1 and v2 endpoints are incompatible at the WebSocket subprotocol
  boundary. Do not assume clients or linked servers can be rolled between
  these majors without a coordinated upgrade.
- Even with v2, individual optional capabilities may differ between
  nodes. The implementation and live mixed-version compatibility tests
  are evolving; consult doc/wire-v2.md before relying on rolling upgrades.
- Do not expose an untested rrserver directly to the public internet.
  Prefer controlled LAN/VPN test deployments, valid TLS and appropriate
  authentication. TLS alone is not a guarantee that this beta is secure.

Documentation describing individual script event names belongs in
rustyrig-fw/doc/RUSTYSCRIPT.md and the relevant specialized event docs;
the obsolete rustyrig-fw/doc/EVENT_REGISTRY reference is not authoritative.

This README describes the current source layout; it deliberately avoids
promising functionality that has not been verified end to end.
