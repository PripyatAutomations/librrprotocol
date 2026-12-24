// RustyRig compact JSON codec; no application, UI or connection state.
//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.

#include <math.h>
#include <glib.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <librrprotocol/http.h>
#include <librrprotocol/wire.h>

typedef struct {
   const char *internal, *wire;
} rr_wire_field_t;
typedef struct {
   const char *operation, *type, *command_key, *command;
   const rr_wire_field_t *fields;
   size_t field_count;
} rr_wire_rule_t;
/* PARITY: rustyrig-www/js/webui.wire.registry.js */
#include <librrprotocol/wire-registry.h>

static GMutex wire_peers_lock;
static GHashTable *wire_peers;

bool rr_wire_feature_has(const char *features, const char *name) {
   if (!features || !name || !*name) return false;
   size_t n = strlen(name);
   for (const char *p = features; *p;) {
      while (*p == ' ' || *p == ',') p++;
      const char *end = p + strcspn(p, " ,");
      if ((size_t)(end - p) == n && !memcmp(p, name, n)) return true;
      p = end;
   }
   return false;
}
/* Single authority for feature identities and version minimums.
 * Future optional features should receive their own bit and gate. */
static const struct { const char *name; unsigned bit; } wire_features[] = {
   {"wire.json-v2", RR_WIRE_FEATURE_JSON_V2},
   {"binframe.v2", RR_WIRE_FEATURE_BINFRAME_V2},
   {"object.inventory-v2", RR_WIRE_FEATURE_INVENTORY_V2},
   {RR_WIRE_INVENTORY_DELTA_FEATURE, RR_WIRE_FEATURE_INVENTORY_DELTA},
   {RR_WIRE_ROOM_TREE_FEATURE, RR_WIRE_FEATURE_ROOM_TREE},
   {RR_WIRE_OPTIONAL_FEATURE, RR_WIRE_FEATURE_OPTIONAL_META}
};
unsigned rr_wire_feature_mask(const char *features) {
   unsigned mask = 0;
   for (unsigned i = 0; i < G_N_ELEMENTS(wire_features); i++)
      if (rr_wire_feature_has(features, wire_features[i].name)) mask |= wire_features[i].bit;
   return mask;
}
unsigned rr_wire_required_features(unsigned version) {
   return version == 2 ? RR_WIRE_FEATURE_BASELINE : 0;
}
bool rr_wire_feature_request_valid(unsigned version, const char *features, unsigned supported) {
   unsigned required = rr_wire_required_features(version);
   if (!required || !features || (rr_wire_feature_mask(features) & required) != required) return false;
   for (const char *p = features; *p;) {
      while (*p == ' ') p++;
      if (!*p) break;
      const char *end = p + strcspn(p, " ");
      bool known = false;
      for (unsigned i = 0; i < G_N_ELEMENTS(wire_features); i++)
         if ((supported & wire_features[i].bit) && strlen(wire_features[i].name) == (size_t)(end - p) &&
             !memcmp(p, wire_features[i].name, (size_t)(end - p))) known = true;
      if (!known) return false;
      p = end;
   }
   return true;
}
void rr_wire_peer_set(const void *peer, unsigned features) {
   if (!peer) return;
   g_mutex_lock(&wire_peers_lock);
   if (features) {
      if (!wire_peers) wire_peers = g_hash_table_new(g_direct_hash, g_direct_equal);
      g_hash_table_insert(wire_peers, (gpointer)peer, GUINT_TO_POINTER(features));
   } else if (wire_peers) {
      g_hash_table_remove(wire_peers, peer);
   }
   g_mutex_unlock(&wire_peers_lock);
}
unsigned rr_wire_peer_features(const void *peer) {
   g_mutex_lock(&wire_peers_lock);
   unsigned features = wire_peers ? GPOINTER_TO_UINT(g_hash_table_lookup(wire_peers, peer)) : 0;
   g_mutex_unlock(&wire_peers_lock);
   return features;
}
void rr_wire_peer_forget(const void *peer) { rr_wire_peer_set(peer, 0); }

static const rr_wire_rule_t *rule_for(dict *in, bool encode) {
   const char *identity = dict_get(in, encode ? "msg.type" : "op", NULL);

   if (!identity || dict_get_type(in, encode ? "msg.type" : "op") != VAL_STR) {
      return NULL;
   }

   for (unsigned i = 0; i < sizeof(wire_rules) / sizeof(wire_rules[0]); i++) {
      const rr_wire_rule_t *rule = &wire_rules[i];

      if (strcmp(identity, encode ? rule->type : rule->operation)) {
         continue;
      }

      if (!encode) {
         return rule;
      }

      /* Operations without a command key are identified by msg.type alone. Their wire operation name need not be present in the internal dict. */
      if (!rule->command_key) {
         return rule;
      }
      const char *command = dict_get(in, rule->command_key, NULL);

      if ((!command && !rule->command) || (command && rule->command && !strcmp(command, rule->command))) {
         return rule;
      }
   }

   return NULL;
}

static bool field_path(const rr_wire_rule_t *rule, const char *key, bool encode, char *path, size_t capacity) {
   for (unsigned i = 0; i < rule->field_count; i++) {
      const char *from = encode ? rule->fields[i].internal : rule->fields[i].wire;
      const char *to = encode ? rule->fields[i].wire : rule->fields[i].internal;
      size_t length = strlen(from);

      if (length && from[length - 1] == '*') {
         if (strncmp(key, from, length - 1) || !key[length - 1] || strchr(key + length - 1, '.')) {
            continue;
         }

         return snprintf(path, capacity, "%.*s%s", (int)strlen(to) - 1, to, key + length - 1) < (int)capacity;
      }

      if (!strcmp(from, key)) {
         return snprintf(path, capacity, "%s", to) < (int)capacity;
      }
   }

   return false;
}

static bool copy_value(dict *out, const char *key, dict *in, const char *source, val_type_t type, const dict_value_t *v) {
   /* Reject paths already present rather than letting dictionary overwrite resolve ambiguous envelopes. Values are scalars in this initial schema. */
   if (dict_get_type(out, key) != VAL_END) {
      return false;
   }

   if (type != VAL_NULL && type != VAL_STR && type != VAL_BOOL && type != VAL_CHAR) {
      double number = dict_get_double(in, source, NAN);

      if (!isfinite(number) || (trunc(number) == number && fabs(number) > 9007199254740991.0)) {
         return false;
      }
   }
   int error;

   switch (type) {
      case VAL_NULL: {
         error = dict_add_null(out, key);
         break;
      }
      case VAL_STR: {
         error = dict_add(out, key, v->s);
         break;
      }
      case VAL_BOOL: {
         error = dict_add_bool(out, key, v->i);
         break;
      }
      case VAL_CHAR: {
         error = dict_add_char(out, key, v->c);
         break;
      }
      case VAL_INT: {
         error = dict_add_int(out, key, v->i);
         break;
      }
      case VAL_UINT: {
         error = dict_add_uint(out, key, v->ui);
         break;
      }
      case VAL_LONG: {
         error = dict_add_long(out, key, v->l);
         break;
      }
      case VAL_ULONG: {
         error = dict_add_ulong(out, key, v->ul);
         break;
      }
      case VAL_LLONG: {
         error = dict_add_llong(out, key, v->ll);
         break;
      }
      case VAL_ULLONG: {
         error = dict_add_ullong(out, key, v->ull);
         break;
      }
      case VAL_FLOAT:
      case VAL_FLOATP:
      case VAL_DOUBLE:
      case VAL_DOUBLEP: {
         double number = dict_get_double(in, source, NAN);

         if (!isfinite(number)) {
            return false;
         }
         error = dict_add_double(out, key, number);
         break;
      }
      default: {
         return false;
      }
   }

   return error == 0;
}

/* Logs schema metadata only: never serialize rejected payloads or credentials. */
static const char *wire_safe_label(const char *src, char *dst, size_t size) {
   if (!src || !*src) {
      return "(missing)";
   }
   size_t i = 0;

   for (; src[i] && i + 1 < size; i++) {
      unsigned char c = (unsigned char)src[i];

      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')) {
         return "(invalid)";
      }
      dst[i] = (char)c;
   }

   if (src[i]) {
      return "(too-long)";
   }
   dst[i] = '\0';

   return dst;
}

/* Only descriptive data is extensible. Never silently discard unknown
 * command arguments, routing envelopes, property state or security fields. */
static bool metadata_operation(const rr_wire_rule_t *rule) {
   return !strcmp(rule->operation, "object.descriptor") ||
          !strcmp(rule->operation, "object.added") ||
          !strcmp(rule->operation, "object.inventory-entry") ||
          !strcmp(rule->operation, "property.descriptor");
}
static bool extension_path(const char *key) {
   if (strncmp(key, "ext.", 4)) return false;
   const char *dot = strchr(key + 4, '.');
   return dot && dot > key + 4 && dot[1] && !strchr(dot + 1, '.');
}
static bool scalar_valid(dict *in, const char *key, val_type_t type) {
   switch (type) {
      case VAL_NULL: case VAL_STR: case VAL_BOOL: case VAL_CHAR: return true;
      case VAL_INT: case VAL_UINT: case VAL_LONG: case VAL_ULONG:
      case VAL_LLONG: case VAL_ULLONG: case VAL_FLOAT: case VAL_FLOATP:
      case VAL_DOUBLE: case VAL_DOUBLEP: {
         double n = dict_get_double(in, key, NAN);
         return isfinite(n) && (trunc(n) != n || fabs(n) <= 9007199254740991.0);
      }
      default: return false;
   }
}
static bool optional_field(const rr_wire_rule_t *rule, const char *key) {
   return (metadata_operation(rule) && (!strcmp(key, "object.enabled") || !strcmp(key, "object.capabilities") || extension_path(key))) ||
          (!strcmp(rule->operation, "error") && !strcmp(key, "request.id"));
}
static dict *transform(dict *in, bool encode, const rr_wire_rule_t **selected,
                       unsigned features, rr_wire_diagnostic_t *diagnostic) {
   const rr_wire_rule_t *rule = rule_for(in, encode);

   if (selected) {
      *selected = rule;
   }

   if (!rule) {
      if (encode) {
         /* Include the subcommand: msg.type alone is not enough to identify
          * a missing generated registry rule or a misrouted admin request. */
         const char *type = dict_get(in, "msg.type", "missing");
         const char *command_key = !strcmp(type, "talk") ? "talk.cmd" :
                                   !strcmp(type, "sdr") ? "sdr.cmd" :
                                   !strcmp(type, "cat") ? "cat.cmd" :
                                   !strcmp(type, "media") ? "media.cmd" :
                                   !strcmp(type, "serial") ? "serial.cmd" : NULL;
         const char *command = command_key ? dict_get(in, command_key, "(missing)") : "";
         Log(LOG_WARN, "wire", "Unsupported outgoing operation: %.48s%s%.64s",
             type, command_key ? "/" : "", command);
      } else {
         char op[72];
         const char *name = dict_get(in, "op", NULL);
         const char *safe = wire_safe_label(name, op, sizeof(op));
         bool valid = name && dict_get_type(in, "op") == VAL_STR && safe == op;
         int rank = 0;
         const char *key;
         dict_value_t value;
         val_type_t type;
         while (valid && (rank = dict_enumerate_typed(in, rank, &key, &value, &type)) >= 0)
            valid = scalar_valid(in, key, type);
         if (valid) {
            if (diagnostic) {
               diagnostic->status = RR_WIRE_UNSUPPORTED;
               snprintf(diagnostic->operation, sizeof(diagnostic->operation), "%s", op);
               const char *request = dict_get(in, "request.id", NULL);
               char id[65];
               if (dict_get_type(in, "request.id") == VAL_STR &&
                   wire_safe_label(request, id, sizeof(id)) == id)
                  snprintf(diagnostic->request, sizeof(diagnostic->request), "%s", id);
            }
            Log(LOG_DEBUG, "wire", "Unsupported incoming operation: %s", op);
         } else Log(LOG_WARN, "wire", "Rejected incoming message: invalid operation identifier");
      }

      return NULL;
   }
   dict *out = dict_new();

   if (!out) {
      return NULL;
   }

   if (encode ? dict_add(out, "op", rule->operation)
              : (dict_add(out, "msg.type", rule->type) || (rule->command_key && rule->command && dict_add(out, rule->command_key, rule->command)))) {
      goto invalid;
   }
   int rank = 0;
   const char *key;
   dict_value_t value;
   val_type_t type;
   while ((rank = dict_enumerate_typed(in, rank, &key, &value, &type)) >= 0) {
      if (encode ? (!strcmp(key, "msg.type") || (rule->command_key && !strcmp(key, rule->command_key))) : !strcmp(key, "op")) {
         continue;
      }
      char path[128];

      bool mapped = field_path(rule, key, encode, path, sizeof(path));
      /* These inventory metadata fields were already produced by the
       * relay catalog but absent from older v2 decoders. Do not send
       * them to peers which have not negotiated the new registry. */
      if (encode && !strcmp(rule->operation, "object.inventory-entry") &&
          !(features & RR_WIRE_FEATURE_INVENTORY_DELTA) &&
          (!strcmp(key, "inventory.profile") || !strcmp(key, "inventory.serial") ||
           !strcmp(key, "inventory.uri") || !strcmp(key, "inventory.owner"))) {
         if (!scalar_valid(in, key, type)) goto invalid;
         continue;
      }
      /* Room directory trees are presentation only; an older peer must
       * still receive the authoritative flat room list. */
      if (encode && !strcmp(rule->operation, "talk.room-list") &&
          !strcmp(key, "talk.tree") && !(features & RR_WIRE_FEATURE_ROOM_TREE)) {
         if (!scalar_valid(in, key, type)) goto invalid;
         continue;
      }
      if (encode && optional_field(rule, key) && !(features & RR_WIRE_FEATURE_OPTIONAL_META)) {
         if (!scalar_valid(in, key, type)) goto invalid;
         continue;
      }
      if (!mapped && metadata_operation(rule) && extension_path(key)) {
         /* Explicit vendor extension keys are optional and non-authoritative.
          * Send them only to negotiated peers; never dispatch them as core fields. */
         if (!scalar_valid(in, key, type)) goto invalid;
         if (!encode) continue;
         mapped = snprintf(path, sizeof(path), "%s", key) < (int)sizeof(path);
      }
      if (!mapped && !encode && metadata_operation(rule) && !strchr(key, '.') && scalar_valid(in, key, type)) {
         /* Additive root metadata from a later v2 registry is safe to ignore.
          * Nested request/stream/result fields remain strictly validated. */
         Log(LOG_DEBUG, "wire", "Ignoring unrecognized optional metadata on %s", rule->operation);
         continue;
      }
      if (!mapped || !copy_value(out, path, in, key, type, &value)) {
         if (encode) {
            Log(LOG_WARN, "wire", "Invalid outgoing field %s for %s", key, rule->operation);
         } else {
            char field[72];
            Log(LOG_WARN, "wire", "Rejected incoming %s: unmapped or invalid field=%s (type/schema mismatch)", rule->operation,
                wire_safe_label(key, field, sizeof(field)));
         }
         goto invalid;
      }
   }
   return out;
invalid:
   dict_free(out);

   return NULL;
}

static bool literal_keys(const char *json);

static char *wire_encode_features(dict *message, unsigned features) {
   dict *wire = transform(message, true, NULL, features, NULL);

   if (!wire) {
      return NULL;
   }
   char *json = dict2json(wire);
   dict_free(wire);

   if (json && (strlen(json) > HTTP_WS_MAX_MSG || !literal_keys(json))) {
      free(json);
      json = NULL;
   }

   return json;
}

char *rr_wire_encode(dict *message) {
   return wire_encode_features(message, RR_WIRE_FEATURE_OPTIONAL_META | RR_WIRE_FEATURE_INVENTORY_DELTA | RR_WIRE_FEATURE_ROOM_TREE);
}
char *rr_wire_encode_peer(dict *message, const void *peer) {
   return wire_encode_features(message, rr_wire_peer_features(peer));
}

/* Field names are literal ASCII identifiers, never dotted/escaped aliases. Empty containers and arrays have no meaning in this scalar initial schema. JSON
 * syntax/duplicate checks remain owned by json2dict(). */
static bool literal_keys(const char *json) {
   for (const char *p = json; *p; p++) {
      if (*p == '[') {
         return false;
      }

      if (*p == '{') {
         const char *q = p + 1;
         while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') {
            q++;
         }

         if (*q == '}') {
            return false;
         }
      }

      if (*p != '"') {
         continue;
      }
      const char *start = ++p;
      while (*p && *p != '"') {
         if (*p == '\\') {
            if (!p[1]) {
               return false;
            }
            p++;
         }
         p++;
      }

      if (!*p) {
         return false;
      }
      const char *next = p + 1;
      while (*next == ' ' || *next == '\t' || *next == '\r' || *next == '\n') {
         next++;
      }

      if (*next == ':') {
         if (p == start || p - start > 63 || *start < 'a' || *start > 'z') {
            return false;
         }

         for (const char *q = start; q < p; q++) {
            if (!(*q >= 'a' && *q <= 'z') && !(*q >= '0' && *q <= '9') && *q != '_' && *q != '-') {
               return false;
            }
         }

         if ((p - start == 3 && !memcmp(start, "msg", 3)) || (p - start == 3 && !memcmp(start, "cmd", 3)) || (p - start == 6 && !memcmp(start, "object", 6)) ||
             (p - start == 8 && !memcmp(start, "property", 8))) {
            return false;
         }
      }
   }

   return true;
}

static dict *wire_decode(const char *json, size_t length, const rr_wire_rule_t **selected, rr_wire_diagnostic_t *diagnostic) {
   if (!json || length > HTTP_WS_MAX_MSG) {
      Log(LOG_WARN, "wire", "Rejected incoming message: %s (bytes=%zu, maximum=%u)", !json ? "null frame" : "frame too large", length,
          (unsigned)HTTP_WS_MAX_MSG);

      return NULL;
   }
   const char *root = json;
   while (*root == ' ' || *root == '\t' || *root == '\r' || *root == '\n') {
      root++;
   }

   if (*root != '{') {
      Log(LOG_WARN, "wire", "Rejected incoming message: expected JSON object");

      return NULL;
   }

   if (!literal_keys(root)) {
      Log(LOG_WARN, "wire", "Rejected incoming message: invalid JSON key, container, or reserved field");

      return NULL;
   }
   dict *wire = json2dict(json);

   if (!wire) {
      Log(LOG_WARN, "wire", "Rejected incoming message: malformed JSON or duplicate/invalid fields");
   }
   dict *message = wire ? transform(wire, false, selected, 0, diagnostic) : NULL;
   if (message && diagnostic) diagnostic->status = RR_WIRE_OK;
   dict_free(wire);

   return message;
}

#ifdef USE_PROFILING
#include <pthread.h>
#define WIRE_PROFILE_INVALID (sizeof(wire_rules) / sizeof(wire_rules[0]))
#define WIRE_PROFILE_JSON_ROWS (WIRE_PROFILE_INVALID + 1)
#define WIRE_PROFILE_ROWS (WIRE_PROFILE_JSON_ROWS + 9)
static const char *binary_labels[] = {"binary/unknown", "binary/audio",   "binary/video", "binary/waterfall", "binary/modem",
                                      "binary/file",    "binary/control", "binary/log",   "binary/keepalive"};

typedef struct {
   uint64_t count, rejected, bytes, parse_us;
} wire_profile_count_t;
typedef struct {
   const char *operation;
   wire_profile_count_t counts;
} wire_profile_row_t;
static wire_profile_count_t wire_profile_counts[WIRE_PROFILE_ROWS];
static pthread_mutex_t wire_profile_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t wire_profile_started, wire_profile_last_dump;
static bool wire_profile_has_dumped;

static int wire_profile_compare(const void *a, const void *b) {
   const wire_profile_row_t *left = a, *right = b;

   if (left->counts.count != right->counts.count) {
      return left->counts.count < right->counts.count ? 1 : -1;
   }

   return strcmp(left->operation, right->operation);
}

#endif

/* Process-local parser instrumentation: fixed registry rows, no payload data or attacker-controlled labels. Snapshot before logging so log forwarding/re-entry
 * cannot deadlock or change the rows being printed. */
/* Dynamically grow profiling reports so one Log() call owns each dump. */
static bool profile_report_append(char **text, size_t *used, size_t *capacity, const char *format, ...) {
   va_list args, measure;
   va_start(args, format);
   va_copy(measure, args);
   int needed = vsnprintf(NULL, 0, format, measure);
   va_end(measure);

   if (needed < 0 || (size_t)needed > SIZE_MAX - *used - 1) {
      va_end(args);

      return false;
   }
   size_t required = *used + (size_t)needed + 1;

   if (required > *capacity) {
      size_t grown = *capacity ? *capacity : 512;
      while (grown < required) {
         if (grown > SIZE_MAX / 2) {
            grown = required;
            break;
         }
         grown *= 2;
      }
      char *replacement = realloc(*text, grown);

      if (!replacement) {
         va_end(args);

         return false;
      }
      *text = replacement;
      *capacity = grown;
   }
   vsnprintf(*text + *used, *capacity - *used, format, args);
   *used += (size_t)needed;
   va_end(args);

   return true;
}

void rr_wire_profile_dump(void) {
#ifdef USE_PROFILING
   wire_profile_row_t rows[WIRE_PROFILE_ROWS];
   size_t used = 0;
   uint64_t current = mono_us();
   pthread_mutex_lock(&wire_profile_lock);

   if (!wire_profile_started || (wire_profile_has_dumped && current - wire_profile_last_dump < UINT64_C(900000000))) {
      pthread_mutex_unlock(&wire_profile_lock);

      return;
   }
   wire_profile_last_dump = current;
   wire_profile_has_dumped = true;
   uint64_t elapsed = current - wire_profile_started;

   for (size_t i = 0; i < WIRE_PROFILE_ROWS; i++) {
      if (wire_profile_counts[i].count) {
         rows[used].operation = i >= WIRE_PROFILE_JSON_ROWS ? binary_labels[i - WIRE_PROFILE_JSON_ROWS]
                                : i == WIRE_PROFILE_INVALID ? "<invalid/unknown>"
                                                            : wire_rules[i].operation;
         rows[used++].counts = wire_profile_counts[i];
      }
   }

   pthread_mutex_unlock(&wire_profile_lock);
   qsort(rows, used, sizeof(*rows), wire_profile_compare);
   char *duration = time_t2dhms(elapsed / 1000000);
   char *report = NULL;
   size_t report_len = 0, report_capacity = 0;
   bool report_ok = profile_report_append(&report, &report_len, &report_capacity,
                                          "WebSocket JSON parser / binary dispatch counts (cumulative, sampling=%s):", duration ? duration : "unknown");
   free(duration);
   size_t json_rows = 0;

   for (size_t i = 0; i < used; i++) {
      if (strncmp(rows[i].operation, "binary/", 7) && json_rows++ >= 32) {
         continue;
      }
      const wire_profile_count_t *c = &rows[i].counts;
      report_ok = report_ok && profile_report_append(&report, &report_len, &report_capacity,
                                                     "\n  %s: %llu messages, %llu bytes, %llu rejected, %llu processing us (%llu avg us)", rows[i].operation,
                                                     (unsigned long long)c->count, (unsigned long long)c->bytes, (unsigned long long)c->rejected,
                                                     (unsigned long long)c->parse_us, (unsigned long long)(c->parse_us / c->count));
   }

   if (report_ok) {
      Log(LOG_DEBUG, "profile", "%s", report ? report : "");
   }
   free(report);

#endif
}

bool rr_wire_profile_summary(rr_wire_profile_summary_t *out) {
   if (!out) {
      return false;
   }
   memset(out, 0, sizeof(*out));
#ifdef USE_PROFILING
   pthread_mutex_lock(&wire_profile_lock);

   for (size_t i = 0; i < WIRE_PROFILE_ROWS; i++) {
      const wire_profile_count_t *p = &wire_profile_counts[i];
      out->messages += p->count;
      out->bytes += p->bytes;
      out->rejected += p->rejected;
      out->processing_us += p->parse_us;

      if (i >= WIRE_PROFILE_JSON_ROWS) {
         out->binary_messages += p->count;
      } else {
         out->json_messages += p->count;
      }
   }

   pthread_mutex_unlock(&wire_profile_lock);

   return true;
#else

   return false;
#endif
}

void rr_wire_profile_binary(const void *data, size_t length, bool accepted, uint64_t elapsed_us) {
#ifdef USE_PROFILING
   const unsigned char *frame = data;
   unsigned subsystem = length >= 4 && frame && frame[0] == 'R' && frame[1] == 'R' ? frame[3] : 0;
   unsigned bucket = subsystem == 255 ? 8 : subsystem <= 7 ? subsystem : 0;
   uint64_t current = mono_us();
   pthread_mutex_lock(&wire_profile_lock);

   if (!wire_profile_started) {
      wire_profile_started = current;
   }
   wire_profile_count_t *counts = &wire_profile_counts[WIRE_PROFILE_JSON_ROWS + bucket];
   counts->count++;
   counts->bytes += length;
   counts->rejected += !accepted;
   counts->parse_us += elapsed_us;
   pthread_mutex_unlock(&wire_profile_lock);
   rr_wire_profile_dump();
#else
   (void)data;
   (void)length;
   (void)accepted;
   (void)elapsed_us;
#endif
}

dict *rr_wire_decode_ex(const char *json, rr_wire_diagnostic_t *diagnostic) {
   if (diagnostic) memset(diagnostic, 0, sizeof(*diagnostic));
#ifdef USE_PROFILING
   uint64_t start = mono_us();
   const rr_wire_rule_t *rule = NULL;
   size_t length = json ? strlen(json) : 0;
   dict *message = wire_decode(json, length, &rule, diagnostic);
   uint64_t elapsed = mono_us() - start;
   size_t row = rule ? (size_t)(rule - wire_rules) : WIRE_PROFILE_INVALID;
   pthread_mutex_lock(&wire_profile_lock);

   if (!wire_profile_started) {
      wire_profile_started = start;
   }
   wire_profile_count_t *counts = &wire_profile_counts[row];
   counts->count++;
   counts->rejected += message == NULL;
   counts->bytes += length;
   counts->parse_us += elapsed;
   pthread_mutex_unlock(&wire_profile_lock);
   rr_wire_profile_dump();

   return message;
#else

   return wire_decode(json, json ? strlen(json) : 0, NULL, diagnostic);
#endif
}
dict *rr_wire_decode(const char *json) {
   return rr_wire_decode_ex(json, NULL);
}
