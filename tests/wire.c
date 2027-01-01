#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <librrprotocol/wire.h>

static unsigned fields(dict *d) {
   unsigned count = 0;
   int rank = 0;
   const char *key;
   dict_value_t value;
   val_type_t type;

   while ((rank = dict_enumerate_typed(d, rank, &key, &value, &type)) >= 0) {
      count++;
   }
   return count;
}

static void equivalent(dict *a, dict *b) {
   assert(a && b && fields(a) == fields(b));
   int rank = 0;
   const char *key;
   dict_value_t value;
   val_type_t type;

   while ((rank = dict_enumerate_typed(a, rank, &key, &value, &type)) >= 0) {
      val_type_t other = dict_get_type(b, key);
      assert(other != VAL_END);

      if (type == VAL_STR) {
         assert(other == VAL_STR && !strcmp(value.s, dict_get(b, key, "")));
      } else if (type == VAL_BOOL || type == VAL_NULL) {
         assert(other == type);

         if (type == VAL_BOOL) {
            assert(dict_get_bool(a, key, false) == dict_get_bool(b, key, false));
         }
      } else {
         assert(dict_get_double(a, key, NAN) == dict_get_double(b, key, NAN));
      }
   }
}

int main(void) {
   FILE *input = fopen("tests/wire-vectors.jsonl", "r");
   assert(input);
   char *line = NULL;
   size_t capacity = 0;
   unsigned passed = 0;

   while (getline(&line, &capacity, input) >= 0) {
      dict *vector = json2dict(line);
      assert(vector);
      const char *reject = dict_get(vector, "reject", NULL);

      if (reject) {
         assert(!rr_wire_decode(reject));
      } else {
         dict *internal = json2dict(dict_get(vector, "internal", NULL));
         const char *expected = dict_get(vector, "wire", NULL);
         dict *decoded = rr_wire_decode(expected);
         equivalent(internal, decoded);
         char *encoded = rr_wire_encode(internal);
         assert(encoded && strlen(encoded) < strlen(dict_get(vector, "internal", "")));
         dict *actual_wire = json2dict(encoded), *expected_wire = json2dict(expected);
         equivalent(actual_wire, expected_wire);
         dict_free(actual_wire);
         dict_free(expected_wire);
         dict_free(decoded);
         free(encoded);
         dict_free(internal);
      }
      dict_free(vector);
      passed++;
   }
   assert(!ferror(input));
   fclose(input);
   free(line);
   assert(!rr_wire_encode(NULL) && !rr_wire_decode(NULL));
   /* Decoders already emit this family from serial.c. A missing registry
    * operation silently suppresses all remote modem subscriptions/events. */
   dict *modem = dict_new();
   assert(modem);
   dict_add(modem, "msg.type", "modem");
   dict_add(modem, "modem.cmd", "event");
   dict_add(modem, "modem.port", "ttyMODEM0");
   dict_add(modem, "modem.rig", "rig0");
   dict_add(modem, "modem.engine", "ft8");
   dict_add(modem, "modem.line", "CQ TEST");
   dict_add_uint(modem, "modem.seq", 42);
   char *modem_wire = rr_wire_encode(modem);
   assert(modem_wire);
   dict *modem_roundtrip = rr_wire_decode(modem_wire);
   equivalent(modem, modem_roundtrip);
   dict_free(modem_roundtrip);
   free(modem_wire);
   dict_free(modem);

   /* The server advertises negotiated PCM format before any audio frames.
    * A rejected media.available silently prevents RX subscriptions. */
   dict *available = dict_new();
   assert(available);
   dict_add(available,"msg.type","media");
   dict_add(available,"media.cmd","available");
   dict_add(available,"media.codec","opus");
   dict_add_uint(available,"media.pcm-rate",16000);
   dict_add_uint(available,"media.pcm-channels",1);
   char *available_wire=rr_wire_encode(available);
   assert(available_wire && strstr(available_wire,"pcm-rate") &&
          strstr(available_wire,"pcm-channels"));
   dict *available_decoded=rr_wire_decode(available_wire);
   equivalent(available,available_decoded);
   dict_free(available_decoded);
   free(available_wire);
   dict_add(available,"media.codec","ops2");
   dict_add_uint(available,"media.pcm-rate",48000);
   dict_add_uint(available,"media.pcm-channels",2);
   available_wire=rr_wire_encode(available);
   assert(available_wire);
   available_decoded=rr_wire_decode(available_wire);
   equivalent(available,available_decoded);
   dict_free(available_decoded);
   free(available_wire);
   dict_free(available);

   /* A SrvRouting command names the authenticated target node UUID.
    * The compact encoder must preserve the selector so the relay can
    * dispatch to the intended server rather than fail before transmission. */
   dict *admin = dict_new();
   assert(admin);
   dict_add(admin, "msg.type", "talk");
   dict_add(admin, "talk.cmd", "admin");
   dict_add(admin, "talk.action", "audio-routing-get");
   dict_add(admin, "talk.server", "12345678-1234-1234-1234-123456789abc");
   dict_add(admin, "talk.data", "");
   char *admin_wire = rr_wire_encode(admin);
   assert(admin_wire && strstr(admin_wire, "\"server\""));
   dict *admin_roundtrip = rr_wire_decode(admin_wire);
   equivalent(admin, admin_roundtrip);
   dict_free(admin_roundtrip);
   free(admin_wire);
   dict_free(admin);

   /* The receiver directory's upstream freshness and failure diagnostics are
    * real wire fields, not local-only metadata; reject missing schema entries. */
   dict *directory = dict_new();
   assert(directory);
   dict_add(directory, "msg.type", "receiver-directory");
   dict_add(directory, "directory.cmd", "status");
   dict_add(directory, "directory.provider", "kiwi");
   dict_add(directory, "directory.error", "upstream unavailable");
   dict_add_llong(directory, "directory.fetched", 1795482000);
   dict_add_llong(directory, "directory.published", 1795481000);
   dict_add_llong(directory, "directory.published-age", 1000);
   dict_add_llong(directory, "directory.last-attempt", 1795482100);
   dict_add_llong(directory, "directory.last-http", 200);
   dict_add_llong(directory, "directory.last-curl", 0);
   char *directory_wire = rr_wire_encode(directory);
   assert(directory_wire);
   dict *directory_roundtrip = rr_wire_decode(directory_wire);
   equivalent(directory, directory_roundtrip);
   dict_free(directory_roundtrip);
   free(directory_wire);
   dict_free(directory);
   /* The post-login domain announcement has no separate command field. */
   dict *domain = dict_new();
   assert(domain);
   dict_add(domain, "msg.type", "domain");
   dict_add(domain, "domain.name", "ham.example");
   dict_add(domain, "domain.station", "testsite");
   dict_add(domain, "domain.server", "01234567-89ab-cdef-0123-456789abcdef");
   char *domain_wire = rr_wire_encode(domain);
   assert(domain_wire);
   dict *domain_roundtrip = rr_wire_decode(domain_wire);
   /* A commandless operation has only msg.type and its declared fields. */
   assert(domain_roundtrip && fields(domain_roundtrip) == 4);
   assert(dict_get_type(domain_roundtrip, "domain.cmd") == VAL_END);
   equivalent(domain, domain_roundtrip);
   dict_free(domain_roundtrip);
   free(domain_wire);
   dict_free(domain);

   /* Graceful client disconnect is a top-level quit operation.
    * auth.cmd=quit is intentionally absent from the strict registry. */
   dict *goodbye = dict_new();
   assert(goodbye);
   dict_add(goodbye, "msg.type", "quit");
   dict_add(goodbye, "quit.reason", "Client exiting");
   char *bye_wire = rr_wire_encode(goodbye);
   assert(bye_wire);
   dict *bye_roundtrip = rr_wire_decode(bye_wire);
   equivalent(goodbye, bye_roundtrip);
   dict_free(bye_roundtrip);
   free(bye_wire);
   dict_free(goodbye);
   dict *invalid_bye = dict_new();
   assert(invalid_bye);
   dict_add(invalid_bye, "msg.type", "auth");
   dict_add(invalid_bye, "auth.cmd", "quit");
   assert(!rr_wire_encode(invalid_bye));
   dict_free(invalid_bye);

   /* TLS-only password login and browser password changes must round-trip through the strict compact-wire field/operation registry. */
   const char *auth_operations[] = {"pass", "challenge", "change-password", "password-changed", "password-change-failed"};

   for (size_t i = 0; i < sizeof(auth_operations) / sizeof(auth_operations[0]); ++i) {
      dict *auth = dict_new();
      assert(auth);
      dict_add(auth, "msg.type", "auth");
      dict_add(auth, "auth.cmd", auth_operations[i]);
      dict_add(auth, "auth.method", "tls-password-v1");
      dict_add(auth, "auth.user", "admin");
      dict_add(auth, "auth.token", "test-token");

      if (i == 0) {
         dict_add(auth, "auth.pass", "test-password");
      }

      if (i == 2) {
         dict_add(auth, "auth.new-password", "new test password");
      }

      if (i == 4) {
         dict_add(auth, "auth.reason", "test failure");
      }
      char *wire = rr_wire_encode(auth);
      assert(wire);
      dict *roundtrip = rr_wire_decode(wire);
      equivalent(auth, roundtrip);
      dict_free(roundtrip);
      free(wire);
      dict_free(auth);
   }

   /* Real device-key auth commands must survive the strict v2 codec.
    * Never place private keys on the wire; only public key and signed proof. */
   const char *key_commands[] = {
      "key-login", "key-proof", "enroll-key", "confirm-key",
      "key-enrolled", "key-enrollment-failed", "key-confirmed",
      "key-confirmation-failed"
   };
   for (size_t i = 0; i < sizeof(key_commands) / sizeof(key_commands[0]); ++i) {
      dict *key = dict_new();
      assert(key);
      dict_add(key, "msg.type", "auth");
      dict_add(key, "auth.cmd", key_commands[i]);
      dict_add(key, "auth.user", "operator");
      if (i == 1 || i == 2 || i == 3) {
         dict_add(key, "auth.token", "challenge-token");
         dict_add(key, "auth.key-id", "key-123");
         dict_add(key, "auth.signature", "signed-proof");
      }
      if (i == 1) dict_add(key, "auth.method", "ed25519-v1");
      if (i == 2) dict_add(key, "auth.public-key", "public-key-bytes");
      if (i == 4) dict_add(key, "auth.key-id", "key-123");
      char *encoded = rr_wire_encode(key);
      assert(encoded);
      dict *decoded = rr_wire_decode(encoded);
      equivalent(key, decoded);
      dict_free(decoded);
      free(encoded);
      dict_free(key);
   }

   /* Native CAT frontends send these commands, and the server handles both.
    * Split must retain the Boolean type through the compact-wire codec. */
   for (unsigned which = 0; which < 2; ++which) {
      dict *cat = dict_new();
      assert(cat);
      dict_add(cat, "msg.type", "cat");
      dict_add(cat, "cat.cmd", which ? "swap" : "split");
      dict_add(cat, "cat.room", "#rig0");
      dict_add(cat, "cat.vfo", "A");
      if (!which) dict_add_bool(cat, "cat.split", true);
      char *encoded = rr_wire_encode(cat);
      assert(encoded);
      dict *decoded = rr_wire_decode(encoded);
      equivalent(cat, decoded);
      dict_free(decoded);
      free(encoded);
      dict_free(cat);
   }

   /* TX power sliders send percentages, not watts. The unit is payload
    * metadata on cat.power, not an independent CAT command. */
   dict *power = dict_new();
   assert(power);
   dict_add(power, "msg.type", "cat");
   dict_add(power, "cat.cmd", "power");
   dict_add(power, "cat.room", "#rig1");
   dict_add(power, "cat.vfo", "A");
   dict_add_int(power, "cat.power", 25);
   dict_add(power, "cat.power-unit", "percent");
   char *power_wire = rr_wire_encode(power);
   assert(power_wire && strstr(power_wire, "power-unit"));
   dict *power_roundtrip = rr_wire_decode(power_wire);
   equivalent(power, power_roundtrip);
   dict_free(power_roundtrip);
   free(power_wire);
   dict_free(power);

   /* Administrative access approvals carry typed review fields, including a
    * Boolean remote-admin flag. Dropping or stringifying it is not acceptable. */
   dict *approval = dict_new();
   assert(approval);
   dict_add(approval, "msg.type", "talk");
   dict_add(approval, "talk.cmd", "admin");
   dict_add(approval, "talk.action", "access-request-review");
   dict_add(approval, "request.id", "access-123");
   dict_add(approval, "request.decision", "approve");
   dict_add(approval, "request.grants", "rx,remote-admin");
   dict_add_bool(approval, "request.remote", true);
   char *approval_encoded = rr_wire_encode(approval);
   assert(approval_encoded);
   dict *approval_decoded = rr_wire_decode(approval_encoded);
   equivalent(approval, approval_decoded);
   assert(dict_get_type(approval_decoded, "request.remote") == VAL_BOOL);
   assert(dict_get_bool(approval_decoded, "request.remote", false));
   dict_free(approval_decoded);
   free(approval_encoded);
   dict_free(approval);

   /* Directory error results are terminal protocol messages, not silently
    * dropped unknown operations that leave the client retrying. */
   const char *directory_errors[] = {"unavailable", "denied"};
   for (size_t i = 0; i < sizeof(directory_errors) / sizeof(directory_errors[0]); ++i) {
      dict *dir = dict_new();
      assert(dir);
      dict_add(dir, "msg.type", "receiver-directory");
      dict_add(dir, "directory.cmd", directory_errors[i]);
      dict_add(dir, "directory.provider", "kiwi");
      dict_add(dir, "directory.request", "request-123");
      dict_add(dir, "directory.error", "provider unavailable");
      char *encoded = rr_wire_encode(dir);
      assert(encoded);
      dict *decoded = rr_wire_decode(encoded);
      equivalent(dir, decoded);
      dict_free(decoded);
      free(encoded);
      dict_free(dir);
   }

   /* An upgraded native client may request FILE binary frame delivery,
    * but the transfer itself remains independently authorized. */
   dict *file = dict_new();
   assert(file);
   dict_add(file, "msg.type", "file");
   dict_add(file, "file.cmd", "begin");
   dict_add(file, "file.path", "/recordings/test.bin");
   dict_add(file, "request.id", "aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee");
   dict_add_bool(file, "file.binary", true);
   char *file_wire = rr_wire_encode(file);
   assert(file_wire);
   dict *file_roundtrip = rr_wire_decode(file_wire);
   equivalent(file, file_roundtrip);
   dict_free(file_roundtrip);
   free(file_wire);
   dict_free(file);

   /* Hardware/worker management is not a talk/admin command. Verify both
    * wire families preserve typed operation and structured payloads. */
   const struct {
      const char *type, *key, *command, *data_key, *target_key;
   } peripheral_ops[] = {{"sdr", "sdr.cmd", "devices-list", "sdr.data", "sdr.target"}, {"sdr", "sdr.cmd", "devices-rescan", "sdr.data", "sdr.target"},
                         {"sdr", "sdr.cmd", "config-list", "sdr.data", "sdr.target"},  {"sdr", "sdr.cmd", "configure", "sdr.data", "sdr.target"},
                         {"sdr", "sdr.cmd", "tune", "sdr.data", "sdr.target"},         {"sdr", "sdr.cmd", "remove", "sdr.data", "sdr.target"},
                         {"sdr", "sdr.cmd", "slices-list", "sdr.data", "sdr.target"},  {"sdr", "sdr.cmd", "request-slice", "sdr.data", "sdr.target"},
                         {"sdr", "sdr.cmd", "result", "sdr.data", "sdr.target"},       {"bridge", "bridge.cmd", "connect", "bridge.data", NULL},
                         {"bridge", "bridge.cmd", "add", "bridge.data", NULL},         {"bridge", "bridge.cmd", "disconnect", "bridge.data", NULL},
                         {"bridge", "bridge.cmd", "result", "bridge.data", NULL}};
   for (size_t i = 0; i < sizeof(peripheral_ops) / sizeof(peripheral_ops[0]); i++) {
      dict *command = dict_new();
      assert(command);
      dict_add(command, "msg.type", peripheral_ops[i].type);
      dict_add(command, peripheral_ops[i].key, peripheral_ops[i].command);
      dict_add(command, peripheral_ops[i].data_key, "{}");
      if (peripheral_ops[i].target_key) {
         dict_add(command, peripheral_ops[i].target_key, "server-sdr-devices");
         dict_add(command, "sdr.owner", "12345678-1234-1234-1234-123456789abc");
         dict_add(command, "sdr.room", "#sdr-00112233");
      }
      char *encoded = rr_wire_encode(command);
      assert(encoded);
      dict *decoded = rr_wire_decode(encoded);
      equivalent(command, decoded);
      dict_free(decoded);
      free(encoded);
      dict_free(command);
   }

   dict *alias = dict_new();
   dict_add(alias, "msg.type", "auth");
   dict_add(alias, "auth.cmd", "error");
   dict_add(alias, "auth.error", "alias");
   assert(!rr_wire_encode(alias));
   dict_free(alias);
   dict *internal = dict_new();
   dict_add(internal, "msg.type", "property");
   dict_add(internal, "property.cmd", "set");
   dict_add_ullong(internal, "property.value", 9007199254740992ULL);
   assert(!rr_wire_encode(internal));
   dict_add_double(internal, "property.value", INFINITY);
   assert(!rr_wire_encode(internal));
   dict_add_ptr(internal, "property.value", internal);
   assert(!rr_wire_encode(internal));
   dict_free(internal);
   char *large = malloc(65537);
   memset(large, ' ', 65536);
   large[65536] = '\0';
   assert(!rr_wire_decode(large));
   free(large);
   /* Unknown operations are never dispatched, but can be correlated. */
   rr_wire_diagnostic_t diagnostic;
   assert(!rr_wire_decode_ex("{\"op\":\"plugin.future\",\"request\":{\"id\":\"req-1\"}}", &diagnostic));
   assert(diagnostic.status == RR_WIRE_UNSUPPORTED && !strcmp(diagnostic.request, "req-1"));
   assert(!rr_wire_decode_ex("{\"op\":\"plugin.future\",\"msg\":{}}", &diagnostic));
   assert(diagnostic.status == RR_WIRE_INVALID);
   dict *meta = rr_wire_decode("{\"op\":\"object.descriptor\",\"name\":\"radio\",\"future\":true,\"ext\":{\"vendor\":{\"label\":\"test\"}}}");
   assert(meta && !strcmp(dict_get(meta, "object.name", ""), "radio"));
   assert(dict_get_type(meta, "future") == VAL_END && dict_get_type(meta, "ext.vendor.label") == VAL_END);
   dict_add_bool(meta, "object.enabled", false);
   dict_add(meta, "object.capabilities", "relay.files-v1 relay.sdr-v1");
   dict_add(meta, "ext.vendor.label", "test");
   int peer;
   char *legacy = rr_wire_encode_peer(meta, &peer);
   assert(legacy && !strstr(legacy, "enabled") && !strstr(legacy, "vendor") && !strstr(legacy, "capabilities"));
   free(legacy);
   rr_wire_peer_set(&peer, RR_WIRE_FEATURE_OPTIONAL_META);
   char *modern = rr_wire_encode_peer(meta, &peer);
   assert(modern && strstr(modern, "enabled") && strstr(modern, "vendor") && strstr(modern, "capabilities"));
   dict *node_meta = rr_wire_decode(modern);
   assert(node_meta && !strcmp(dict_get(node_meta, "object.capabilities", ""), "relay.files-v1 relay.sdr-v1"));
   dict_free(node_meta);
   free(modern);
   rr_wire_peer_forget(&peer);
   assert(!rr_wire_peer_features(&peer));
   dict_free(meta);
   /* A server's post-login LIST must survive even when the peer lacks
    * the newly negotiated presentation tree field. */
   dict *rooms = dict_new();
   dict_add(rooms, "msg.type", "talk");
   dict_add(rooms, "talk.cmd", "room-list");
   dict_add(rooms, "talk.rooms", "#site #site-rig0");
   dict_add(rooms, "talk.tree", "site\\n  #site-rig0");
   rr_wire_peer_set(&peer, RR_WIRE_FEATURE_BASELINE | RR_WIRE_FEATURE_OPTIONAL_META | RR_WIRE_FEATURE_INVENTORY_DELTA);
   legacy = rr_wire_encode_peer(rooms, &peer);
   assert(legacy);
   dict *flat = rr_wire_decode(legacy);
   assert(flat && !strcmp(dict_get(flat, "talk.rooms", ""), "#site #site-rig0"));
   assert(dict_get_type(flat, "talk.tree") == VAL_END);
   dict_free(flat);
   free(legacy);
   rr_wire_peer_set(&peer, RR_WIRE_FEATURE_BASELINE | RR_WIRE_FEATURE_ROOM_TREE);
   modern = rr_wire_encode_peer(rooms, &peer);
   assert(modern);
   dict *full = rr_wire_decode(modern);
   equivalent(rooms, full);
   dict_free(full);
   free(modern);
   rr_wire_peer_forget(&peer);
   dict_free(rooms);
   /* Room voice transitions must survive the strict wire registry. */
    dict *roomvoice = dict_new();
    dict_add(roomvoice, "msg.type", "roomvoice");
    dict_add(roomvoice, "roomvoice.cmd", "changed");
    dict_add(roomvoice, "roomvoice.room", "#lounge");
    dict_add(roomvoice, "roomvoice.codec", "opus");
    dict_add(roomvoice, "roomvoice.reason", "participant joined");
    dict_add(roomvoice, "roomvoice.bandwidth-kbps", "96");
    dict_add(roomvoice, "roomvoice.speakers", "3");
    char *voice_encoded = rr_wire_encode(roomvoice);
    assert(voice_encoded);
    dict *voice_decoded = rr_wire_decode(voice_encoded);
    assert(voice_decoded);
    equivalent(roomvoice, voice_decoded);
    dict_free(voice_decoded);
    free(voice_encoded);
    dict_free(roomvoice);
    roomvoice = dict_new();
    dict_add(roomvoice, "msg.type", "roomvoice");
    dict_add(roomvoice, "roomvoice.cmd", "speaker-left");
    dict_add(roomvoice, "roomvoice.room", "#lounge");
    dict_add(roomvoice, "roomvoice.stream", "128");
    dict_add(roomvoice, "roomvoice.speaker", "42");
    voice_encoded = rr_wire_encode(roomvoice);
    assert(voice_encoded);
    voice_decoded = rr_wire_decode(voice_encoded);
    assert(voice_decoded);
    equivalent(roomvoice, voice_decoded);
    dict_free(voice_decoded);
    free(voice_encoded);
    dict_free(roomvoice);
    roomvoice = dict_new();
    dict_add(roomvoice, "msg.type", "roomvoice");
    dict_add(roomvoice, "roomvoice.cmd", "frame");
    dict_add(roomvoice, "roomvoice.room", "#lounge");
    dict_add(roomvoice, "roomvoice.data", "UklHMg==");
    voice_encoded = rr_wire_encode(roomvoice);
    assert(voice_encoded);
    voice_decoded = rr_wire_decode(voice_encoded);
    assert(voice_decoded);
    equivalent(roomvoice, voice_decoded);
    dict_free(voice_decoded);
    free(voice_encoded);
    dict_free(roomvoice);
    assert(rr_wire_feature_mask(RR_WIRE_ROOM_TREE_FEATURE) == RR_WIRE_FEATURE_ROOM_TREE);
   assert(!rr_wire_decode("{\"op\":\"property.set\",\"ext\":{\"vendor\":{\"label\":\"test\"}}}"));
   assert(!rr_wire_decode("{\"op\":\"object.descriptor\",\"request\":{\"unknown\":true}}"));
   assert(rr_wire_feature_has("wire.json-v2 wire.optional-meta-v1", RR_WIRE_OPTIONAL_FEATURE));
   assert(!rr_wire_feature_has("not-wire.optional-meta-v1", RR_WIRE_OPTIONAL_FEATURE));
   unsigned all = RR_WIRE_FEATURE_BASELINE | RR_WIRE_FEATURE_OPTIONAL_META;
   assert(rr_wire_required_features(2) == RR_WIRE_FEATURE_BASELINE);
   assert(!rr_wire_required_features(1) && !rr_wire_required_features(3));
   assert(rr_wire_feature_mask(RR_WIRE_BASE_FEATURES " future.video-v9") == RR_WIRE_FEATURE_BASELINE);
   assert(rr_wire_feature_request_valid(2, RR_WIRE_BASE_FEATURES, all));
   assert(rr_wire_feature_request_valid(2, RR_WIRE_BASE_FEATURES " " RR_WIRE_OPTIONAL_FEATURE, all));
   assert(rr_wire_feature_mask(RR_WIRE_INVENTORY_DELTA_FEATURE) == RR_WIRE_FEATURE_INVENTORY_DELTA);
   assert(rr_wire_feature_request_valid(2, RR_WIRE_BASE_FEATURES " " RR_WIRE_INVENTORY_DELTA_FEATURE,
                                        all | RR_WIRE_FEATURE_INVENTORY_DELTA));
   assert(!rr_wire_feature_request_valid(2, RR_WIRE_BASE_FEATURES " " RR_WIRE_INVENTORY_DELTA_FEATURE, all));
   assert(!rr_wire_feature_request_valid(2, RR_WIRE_BASE_FEATURES " " RR_WIRE_OPTIONAL_FEATURE, RR_WIRE_FEATURE_BASELINE));
   assert(!rr_wire_feature_request_valid(2, RR_WIRE_BASE_FEATURES " future.video-v9", all));
   assert(!rr_wire_feature_request_valid(2, "wire.json-v2 binframe.v2", all));
   assert(!rr_wire_feature_request_valid(1, RR_WIRE_BASE_FEATURES, all));
   assert(!rr_wire_feature_request_valid(2, "wire.json-v2,binframe.v2 object.inventory-v2", all));
   /* External cache distribution must survive compact serialization.
    * A successful upstream fetch is useless if status/chunk frames are
    * dropped by the wire registry. Metadata must survive unchanged. */
   const char *snapshot_types[]={"ionosonde-cache","resource-snapshot"};
   const char *snapshot_keys[]={"iono","resource"};
   for(unsigned i=0;i<2;i++) {
      dict *message=dict_new();
      assert(message);
      dict_add(message,"msg.type",snapshot_types[i]);
      char cmd[48],field[48];
      snprintf(cmd,sizeof(cmd),"%s.cmd",snapshot_keys[i]);
      dict_add(message,cmd,"chunk");
      snprintf(field,sizeof(field),"%s.digest",snapshot_keys[i]);
      dict_add(message,field,
          "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
      snprintf(field,sizeof(field),"%s.sequence",snapshot_keys[i]);
      dict_add_uint(message,field,0);
      snprintf(field,sizeof(field),"%s.total",snapshot_keys[i]);
      dict_add_uint(message,field,1);
      snprintf(field,sizeof(field),"%s.encoding",snapshot_keys[i]);
      dict_add(message,field,"base64");
      snprintf(field,sizeof(field),"%s.data",snapshot_keys[i]);
      dict_add(message,field,"e30=");
      if(i==0) {
         dict_add(message,"iono.provider","kc2g-giro");
         dict_add(message,"iono.request","nonce-1");
      } else {
         dict_add(message,"resource.id","ionosphere.kc2g.stations");
         dict_add(message,"resource.origin","11111111-1111-4111-8111-111111111111");
         dict_add(message,"resource.codec","none");
         dict_add_llong(message,"resource.expires",1780000000);
      }
      char *wire=rr_wire_encode(message);
      assert(wire);
      dict *decoded=rr_wire_decode(wire);
      equivalent(message,decoded);
      dict_free(decoded);free(wire);dict_free(message);
   }
   dict *resource_desc=dict_new();
   assert(resource_desc);
   dict_add(resource_desc,"msg.type","object");
   dict_add(resource_desc,"object.cmd","descriptor");
   dict_add(resource_desc,"object.type","service");
   dict_add(resource_desc,"object.uuid","service:cache");
   dict_add(resource_desc,"resource.id","sdr.kiwi.directory");
   dict_add(resource_desc,"resource.origin","11111111-1111-4111-8111-111111111111");
   dict_add(resource_desc,"resource.digest",
       "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
   dict_add_llong(resource_desc,"resource.fetched",1779999000);
   dict_add_llong(resource_desc,"resource.expires",1780000000);
   dict_add_ullong(resource_desc,"resource.bytes",24680);
   char *descriptor_wire=rr_wire_encode(resource_desc);
   assert(descriptor_wire);
   dict *descriptor_decoded=rr_wire_decode(descriptor_wire);
   equivalent(resource_desc,descriptor_decoded);
   dict_free(descriptor_decoded);free(descriptor_wire);dict_free(resource_desc);

   printf("PASS: %u shared compact wire vectors, legacy rejection and numeric/size limits\n", passed);

   return 0;
}
