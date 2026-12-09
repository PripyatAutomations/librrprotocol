# RustyRig network protocol v3 (breaking alpha cutover)

This file is the in-tree contract for the **protocol-v3 development branch**. The authoritative machine-readable operation/field allowlist is `wire-schema.json`; `tests/generate_wire.py --check` must pass before release.

## Version boundary

- Client WebSocket subprotocol: `rustyrig.v3`
- Server mesh-link subprotocol: `rustyrig-link.v3`
- Binary media frame version byte: `0x03` in the existing 28-byte header
- Mandatory CAP baseline: `wire.json-v3 binframe.v3 object.inventory-v3`
- Optional capabilities must still be explicitly negotiated.
- A v2 connection, frame, or CAP request is rejected. There is **no fallback, conversion, dual parser, or automatic downgrade**.
- Local bridge IPC has a separate ABI/version; do not change it solely because the network major changed.

## Ownership of operation namespaces

Only chat, channel membership/presence, text messages, and chat moderation belong under `talk.*`. In v3, all administration, mesh administration, supervising users, quotas, accounts, and server lifecycle operations use their own `op` families.

| Wire operation | Internal type / command | Purpose |
| --- | --- | --- |
| `admin.request` | `admin` / `request` | Administrative command or graph operation |
| `admin.result` | `admin` / `result` | Server-owned result, including SrvRouting graph |
| `link.request` | `link` / `request` | Mesh link administration |
| `link.result` | `link` / `result` | Mesh link result |
| `supervision.request` | `supervision` / `request` | Elmer intervention decision |
| `supervision.result` | `supervision` / `result` | Supervision state/offer |
| `quota.request` | `quota` / `request` | Quota operations |
| `user.request` | `user` / `request` | Account management/password change |
| `server.shutdown` | `server` / `shutdown` | Server shutdown, privileged |
| `server.restart` | `server` / `restart` | Server restart, privileged |
| `server.syslog` | `server` / `syslog` | Host log streaming toggle |

`admin.action`, `admin.target`, `admin.data`, and `admin.server` are **not** `talk.*` keys. `admin.server` selects a remote destination **on requests only**. It must never be emitted by `admin.result` because a server cannot establish its own authority by supplying a claimed origin.

For mesh replies, the receiving relay authenticates the signed origin before embedding `mesh.reply.owner` and `mesh.reply.relayed` in the existing `admin.data` JSON payload. No unregistered wire fields are added.

## Non-negotiable validation and authorization

- The compact encoder and decoder reject unknown operations and unmapped fields.
- Client-supplied origin UUIDs are not trusted; a mesh relay applies destination-side grants to the authenticated origin.
- `admin.request` READ operations and mutating operations have distinct authorization requirements.
- The administrative transport cannot bypass PTT, rig, file, or hardware permission checks.
- Never put passwords or user administration results into chat history.

## v1.1 release gates

The work branch is **not** release-ready until all non-chat uses of `talk.*` are classified and migrated, the native server/client, mesh relay, browser WebUI, bridge and tests agree on v3, generated registries match, and native + browser + mesh tests pass. The existing browser UI has not yet been ported to the new compact schema; it must not silently negotiate or accept v2.

The v3 development branch intentionally makes incompatible peers fail rather than silently interoperate.
