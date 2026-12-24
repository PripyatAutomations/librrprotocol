//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
// Compact RustyRig wire boundary. Application events retain their own keys.
#ifndef RR_PROTOCOL_WIRE_H
#define RR_PROTOCOL_WIRE_H
#include <librustyaxe/core.h>
#include <librrprotocol/wire-version.h>

/* Single-version transport codec; internal event dictionaries are not wire JSON. Returned strings/dictionaries are owned by the caller. NULL means invalid
 * input, unsupported operation, exceeded limits or allocation failure. PARITY: rustyrig-www/js/webui.wire.js */
char *rr_wire_encode(dict *message);
dict *rr_wire_decode(const char *json);

/* Optional v2 capabilities never change the shared rrconn ABI. Store only
 * negotiated bits, forget on transport teardown before the pointer is reused. */
#define RR_WIRE_BASE_FEATURES "wire.json-v2 binframe.v2 object.inventory-v2"
#define RR_WIRE_OPTIONAL_FEATURE "wire.optional-meta-v1"
#define RR_WIRE_INVENTORY_DELTA_FEATURE "object.inventory-delta-v1"
#define RR_WIRE_FEATURE_OPTIONAL_META 1u
#define RR_WIRE_FEATURE_JSON_V2 2u
#define RR_WIRE_FEATURE_BINFRAME_V2 4u
#define RR_WIRE_FEATURE_INVENTORY_V2 8u
#define RR_WIRE_FEATURE_INVENTORY_DELTA 16u
#define RR_WIRE_ROOM_TREE_FEATURE "talk.room-tree-v1"
#define RR_WIRE_FEATURE_ROOM_TREE 32u
#define RR_WIRE_FEATURE_BASELINE (RR_WIRE_FEATURE_JSON_V2 | RR_WIRE_FEATURE_BINFRAME_V2 | RR_WIRE_FEATURE_INVENTORY_V2)
/* Unknown advertised tokens are ignored when selecting an intersection.
 * A CAP REQ, by contrast, must be composed exclusively of supported tokens. */
unsigned rr_wire_feature_mask(const char *features);
unsigned rr_wire_required_features(unsigned version);
bool rr_wire_feature_request_valid(unsigned version, const char *features, unsigned supported);
bool rr_wire_feature_has(const char *features, const char *name);
void rr_wire_peer_set(const void *peer, unsigned features);
unsigned rr_wire_peer_features(const void *peer);
void rr_wire_peer_forget(const void *peer);
/* Legacy peers receive baseline fields; optional fields are sent only after ACK. */
char *rr_wire_encode_peer(dict *message, const void *peer);

typedef enum {
   RR_WIRE_INVALID = 0, RR_WIRE_OK, RR_WIRE_UNSUPPORTED
} rr_wire_status_t;
typedef struct {
   rr_wire_status_t status;
   char operation[72], request[65];
} rr_wire_diagnostic_t;
/* Unknown well-formed operations are classified but NEVER returned as
 * application dictionaries. Diagnostics contain no payload or credentials. */
dict *rr_wire_decode_ex(const char *json, rr_wire_diagnostic_t *diagnostic);
/* Top incoming JSON operations, bytes/rejections/parser time; fifteen-minute limit. Compiles to a no-op without USE_PROFILING. Does not include handler or binary
 * media time. */
void rr_wire_profile_dump(void);
typedef struct rr_wire_profile_summary {
   uint64_t messages, bytes, rejected, processing_us;
   uint64_t json_messages, binary_messages;
} rr_wire_profile_summary_t;
/* Thread-safe cumulative process-local snapshot; false when profiling is off. */
bool rr_wire_profile_summary(rr_wire_profile_summary_t *out);
/* Incoming server binary frames; elapsed includes routing/handler work. */
void rr_wire_profile_binary(const void *data, size_t length, bool accepted, uint64_t elapsed_us);
#endif
