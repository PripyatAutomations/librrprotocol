/* SPDX-License-Identifier: MIT
 * SDR catalog chunk wire format, opt-in via directory.encoding="binframe".
 * JSON status/requests remain unchanged. Older peers retain base64 JSON.
 *
 * rr_binframe v2: CONTROL / "sdir" / RX / stream 0 / seq=chunk index
 * Payload (network order):
 *   provider[16] NUL-padded, request[65] NUL-padded,
 *   sha256_hex[65] NUL-padded, generation[8] big endian,
 *   total_chunks[4] big endian, raw chunk bytes (1..12000).
 */
#ifndef RR_CATALOG_WIRE_H
#define RR_CATALOG_WIRE_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <librrprotocol/ws.binframe.h>

#define RR_CATALOG_CODEC "sdir"
#define RR_CATALOG_FRAME_EVENT "receiver.catalog.chunk"
#define RR_CATALOG_CHUNK_MAX 12000u
#define RR_CATALOG_PREFIX_LEN (16u + 65u + 65u + 8u + 4u)
typedef struct {
   char provider[16], request[65], digest[65];
   uint64_t generation;
   uint32_t sequence, total;
   const uint8_t *data;
   size_t length;
} rr_catalog_wire_chunk_t;

static inline uint32_t rr_catalog_be32(const uint8_t *p) {
   return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
          ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t rr_catalog_be64(const uint8_t *p) {
   uint64_t value = 0;
   for (unsigned i = 0; i < 8; ++i) value = (value << 8) | p[i];
   return value;
}
static inline bool rr_catalog_wire_unpack(const struct rr_binframe *f, rr_catalog_wire_chunk_t *out) {
   if (!f || !out || f->hdr.subsystem != RR_BINFRAME_SUBSYS_CONTROL ||
       memcmp(f->hdr.codec, RR_CATALOG_CODEC, 4) ||
       f->hdr.direction != RR_BINFRAME_DIR_RX ||
       f->hdr.vfo != RR_BINFRAME_VFO_NA || f->hdr.rig != RR_BINFRAME_RIG_NA ||
       f->hdr.stream != RR_BINFRAME_STREAM_NONE ||
       f->len <= RR_CATALOG_PREFIX_LEN ||
       f->len > RR_CATALOG_PREFIX_LEN + RR_CATALOG_CHUNK_MAX) return false;
   const uint8_t *p = f->data;
   if (!memchr(p, 0, 16) || !memchr(p + 16, 0, 65) ||
       p[16 + 65 + 64] || !memchr(p + 16 + 65, 0, 65)) return false;
   memset(out, 0, sizeof(*out));
   memcpy(out->provider, p, 16);
   memcpy(out->request, p + 16, 65);
   memcpy(out->digest, p + 81, 65);
   out->generation = rr_catalog_be64(p + 146);
   out->total = rr_catalog_be32(p + 154);
   out->sequence = f->hdr.seq;
   out->data = p + RR_CATALOG_PREFIX_LEN;
   out->length = f->len - RR_CATALOG_PREFIX_LEN;
   return out->total && out->total <= 1024 && out->sequence < out->total &&
          strlen(out->digest) == 64 && out->length <= RR_CATALOG_CHUNK_MAX;
}
static inline int rr_catalog_wire_pack(uint8_t **out, const char *provider,
                                       const char *request, const char *digest,
                                       uint64_t generation, uint32_t sequence,
                                       uint32_t total, const void *bytes, size_t length) {
   if (!out || !provider || !request || !digest || !bytes ||
       !*provider || !*request || strlen(provider) >= 16 ||
       strlen(request) >= 65 || strlen(digest) != 64 ||
       !total || total > 1024 || sequence >= total ||
       !length || length > RR_CATALOG_CHUNK_MAX) return -1;
   const size_t payload_len = RR_CATALOG_PREFIX_LEN + length;
   const size_t frame_len = RR_BINFRAME_HDR_LEN + payload_len;
   uint8_t *frame = malloc(frame_len);
   if (!frame) return -1;
   if (rr_binframe_pack_hdr(frame, RR_BINFRAME_HDR_LEN, RR_BINFRAME_SUBSYS_CONTROL,
                            RR_CATALOG_CODEC, RR_BINFRAME_DIR_RX,
                            RR_BINFRAME_VFO_NA, RR_BINFRAME_RIG_NA,
                            RR_BINFRAME_STREAM_NONE, sequence, (uint32_t)payload_len, 0) < 0) {
      free(frame);
      return -1;
   }
   uint8_t *p = frame + RR_BINFRAME_HDR_LEN;
   memset(p, 0, RR_CATALOG_PREFIX_LEN);
   memcpy(p, provider, strlen(provider));
   memcpy(p + 16, request, strlen(request));
   memcpy(p + 81, digest, 64);
   for (unsigned i = 0; i < 8; ++i) p[146 + i] = (uint8_t)(generation >> (56 - 8 * i));
   for (unsigned i = 0; i < 4; ++i) p[154 + i] = (uint8_t)(total >> (24 - 8 * i));
   memcpy(p + RR_CATALOG_PREFIX_LEN, bytes, length);
   *out = frame;
   return (int)frame_len;
}
#endif
