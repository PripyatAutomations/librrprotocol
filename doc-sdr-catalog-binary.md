# SDR directory binary catalog chunks

The normal `receiver-directory` JSON command remains the control plane:
`status`, `refresh`, `list`, `denied`, `unavailable`, and transfer
metadata. Only snapshot chunks move to binary frames.

Clients opt in by including `"directory.encoding":"binframe"` in each
`list` request. Old clients, including the browser Web UI, omit it and
continue to receive the existing JSON chunks with base64 data.

Binary replies use RustyRig binframe v2:

- Subsystem: CONTROL (`0x06`)
- Codec: `sdir`
- Direction: RX; rig/VFO: N/A; stream: zero
- Binframe sequence: chunk index (zero based)
- Payload: `provider[16]`, `request[65]`, `sha256_hex[65]`,
  `generation[8]` (big endian), `total[4]` (big endian), then
  1–12,000 raw bytes.

All strings are NUL-padded; the SHA256 field must be exactly 64
hex characters. A client validates authentication, provider, request token,
generation, count, sequence, and digest before accepting a chunk. Completion
requires all indexed chunks and a matching SHA256 over the reassembled bytes.

The page format remains eight chunks per `list` request. The sender may
pause a page when its transport is under backpressure; the receiver retries
the current page to retrieve missing chunks. The transport must not close
an authenticated session because a catalog page temporarily cannot be
enqueued. The client retains the last verified cache until a replacement
has passed validation.

The format implementation is in `receiver.catalog-wire.h`. Its opt-in
encoding keeps older servers/clients operational across an incremental
update; an older server simply ignores the encoding and returns JSON.
