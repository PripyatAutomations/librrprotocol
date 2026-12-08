> **Documentation status:** The reviewed protocol v2 contract is maintained in [rustyrig-doc](https://github.com/PripyatAutomations/rustyrig-doc/blob/main/reference/protocol/wire-v2.md). This source-tree document retains the engineering checklist and integration work; it is not a certification of live interoperability or a handbook input.

# RustyRig wire protocol v2 (pre-release)

## Compatibility boundaries

- Client WebSocket subprotocol: `rustyrig.v2`.
- Server-to-server WebSocket subprotocol: `rustyrig-link.v2`.
- Binary media/control frame: existing `RR` magic and 28-byte header, header byte 2 is now `0x02`. All current audio, video, waterfall, modem, file, control, host-log and keepalive frames use this header and reject other versions before dispatch.
- Local bridge `SOCK_SEQPACKET` IPC: independently versioned as `RRP_BRIDGE_IPC_VERSION=4`, with an explicit version check. Do **not** tie this local ABI to the network major version.

A v1 peer is incompatible and must reconnect to a v2 endpoint after upgrade. The WebSocket upgrade gate rejects a mismatched client subprotocol with HTTP 426. Server links similarly use their distinct v2 subprotocol.

## CAP handshake

Once the WebSocket upgrades successfully, the client sends:

```json
{"op":"cap.req","version":2,"features":"wire.json-v2 binframe.v2 object.inventory-v2"}
```

The server returns `cap.ack` with accepted features or `cap.nak` with an error reason. The client waits for `cap.ack` with its mandatory JSON and binary capabilities before sending HELLO/login.

`cap.ls` requests the advertised feature set. Tokens are space-separated, ASCII feature identifiers. Tokens not advertised by the server are rejected rather than presumed available.

This is the **initial capability baseline**, not yet a mechanism for changing the binary layout within v2. Future optional features must be gated by the negotiated feature set on every sender and receiver path; merely advertising a feature cannot activate it.

## Efficiency and evolution

The compact JSON operation registry already maps logical commands to single `op` names and short field names. v2 retains that wire layout while adding capability negotiation and stricter major-version boundaries. The binary header is unchanged in size.

Optimize envelope size and repeating inventory metadata only after collecting per-command byte counts and profiling the browser/native decoders; new encodings (CBOR, string tables, schema IDs, etc.) should be independently negotiated capabilities and must include test vectors for cross-language parity.

**Next work before release (December 8 audit):** the compact wire registry now defines the v2 required-feature mask, optional metadata feature bit, and node capability descriptors. These schema and helper changes do **not** establish live end-to-end negotiation coverage. Verify that rrclient, rrserver, links, and rrbridge consistently store and clear negotiated masks, gate every optional send/receive operation, handle CAP timeout/NAK/reconnect, and reject incompatible majors. Browser parity/regeneration, negative tests and live mixed-v2-node verification remain release gates..

## Deferred WebUI v2 migration checklist

**Status: intentionally deferred while native GTK/TUI client and rrserver v2 are stabilized.**
Do not interpret WebUI failure to connect to v2 rrserver as a CAT, GTK or server-link regression. Do not downgrade the v2 handshake to make the old browser work.

- [ ] Request `rustyrig.v2` explicitly in `new WebSocket(url, "rustyrig.v2")`; handle rejected upgrade with a useful incompatible-version message instead of an endless reconnect loop.
- [ ] Adopt the compact v2 `op` wire envelope, fields and strict registry mappings from `librrprotocol/wire-schema.json` (generated C: `librrprotocol/wire-registry.h`; generated browser artifact target: `www/js/webui.wire.registry.js`). Replace old nested `msg.type` payloads at every send/receive callsite; do not guess mappings.
- [ ] Implement `cap.ls` / `cap.req` / `cap.ack` / `cap.nak` / `cap.end` handling. Request `wire.json-v2 binframe.v2 object.inventory-v2` and only HELLO/login after required capabilities are acknowledged. Handle unsupported features and negotiation timeout.
- [ ] Parse/emit binary frames with version byte `0x02` in the existing 28-byte header. Update `js/webui.binframe.js` and tests for audio TX/RX, video, waterfall, serial/modem, file transfers, control and logging where supported; reject other versions.
- [ ] Bring browser object/property messages, rig controls, Explorer inventory, permission failures, media subscriptions, serial, file transfers, authentication, chat and latency/ping paths into parity with C clients.
- [ ] Add browser test vectors for compact JSON CAP messages and all other v2 operations, using the same authoritative schema as native tests. Include invalid/unknown fields, rejected v1 connections, partial/unknown CAP requests and binary version mismatch tests.
- [ ] Keep capability-dependent behavior off until negotiated; do not assume all v2 minor features are present. Mirror per-connection feature state when native implementation is finalized.
- [ ] Run a browser live test against a v2 rrserver (login, basic chat, Explorer/rig control, audio and reconnect) before calling the WebUI supported.

**Likely files:** `rustyrig-www/js/webui.js`, `rustyrig-www/js/webui.binframe.js`, `rustyrig-www/js/webui.auth.js`, `rustyrig-www/js/webui.media.js`, and the other `webui.*.js` producers/consumers. The schema generator in `librrprotocol/tests/generate_wire.py` targets a browser registry under `www/js`; verify its output path against the actual `rustyrig-www` checkout when implementing.

## Native v2 stabilization gate (current priority)

- [ ] Compile `librrprotocol`, rrserver and GTK rrclient together after each schema change.
- [ ] Test CAP before authentication, ACK/NAK, unknown feature requests, client timeout, reconnect, and mandatory-feature rejection.
- [ ] Confirm the server refuses incompatible major subprotocols; validate server-link `rustyrig-link.v2` across two upgraded servers.
- [ ] Confirm binary version `0x02` on both directions for audio, serial, media and logging, and reject version `0x01` cleanly.
- [ ] Test GTK Explorer inventory, Yaesu rig controls and room ownership with real linked servers.
- [ ] Audit persistent negotiated per-connection capability state **in every native transport**, including teardown and mandatory/optional send/receive gates. The registry/feature-mask primitives exist; completeness of live enforcement remains unverified.

## Rolling v2 upgrades

The baseline CAP tokens remain unchanged. Peers discover optional
`wire.optional-meta-v1` through CAP LS and explicitly request it; legacy
peers receive baseline descriptors without the additive `enabled` field.
The per-connection capability mask is cleared at transport teardown.

Descriptive object/property descriptors and inventory rows may ignore
unknown scalar root metadata. Vendor metadata may use `ext.<vendor>.<key>`
only on these operations; it is optional, not an application command, and
ignored by core receivers. Unknown nested envelope fields and all unknown
control/authentication fields remain invalid. Senders must register new
core fields; no arbitrary internal-envelope fallback is supported.
Unknown structurally valid operations are classified separately from malformed
frames; never dispatch them as internal commands. An upgraded server can
reply with a baseline error code and negotiated request correlation.

The version-to-required-feature mapping lives in `rr_wire_required_features()`.
The v2 baseline includes JSON v2, binary framing v2, and inventory v2. These
are wire-format support obligations, not a requirement to implement every
codec, physical device, renderer, or radio mode. New optional features must
be independently named/versioned and gated at their send/receive sites.
A peer's capability mask records the negotiated baseline as well as optional
features; no entry means negotiation has not completed. Unknown offered
capabilities are not requested; unknown requested capabilities receive NAK.

Node object descriptors may include the optional `capabilities` scalar, a
space-separated list of versioned end-to-end node services. This is distinct
from the client connection CAP mask and from immediate link capabilities.
The originating server signs the underlying catalog descriptor; relays do
not modify it. Client-facing projections omit it for baseline peers.
