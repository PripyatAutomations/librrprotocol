/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <librrprotocol/receiver.catalog-wire.h>

int main(void) {
   const char *digest = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
   uint8_t body[RR_CATALOG_CHUNK_MAX];
   for (unsigned i = 0; i < sizeof(body); ++i) body[i] = (uint8_t)(i * 73u + 11u);
   uint8_t *wire = NULL;
   int n = rr_catalog_wire_pack(&wire, "receiverbook", "client-42", digest,
                                UINT64_C(0x1020304050607080), 6, 12, body, sizeof(body));
   assert(n == RR_BINFRAME_HDR_LEN + RR_CATALOG_PREFIX_LEN + sizeof(body));
   struct rr_binframe frame;
   assert(rr_binframe_parse(wire, (size_t)n, &frame) == 0);
   rr_catalog_wire_chunk_t chunk;
   assert(rr_catalog_wire_unpack(&frame, &chunk));
   assert(!strcmp(chunk.provider, "receiverbook"));
   assert(!strcmp(chunk.request, "client-42"));
   assert(!strcmp(chunk.digest, digest));
   assert(chunk.generation == UINT64_C(0x1020304050607080));
   assert(chunk.sequence == 6 && chunk.total == 12);
   assert(chunk.length == sizeof(body) && !memcmp(chunk.data, body, sizeof(body)));
   assert(rr_catalog_wire_pack(&wire, "receiverbook", "token", digest, 1, 12, 12,
                               body, sizeof(body)) < 0);
   wire[RR_BINFRAME_HDR_LEN + 154] = 0;
   wire[RR_BINFRAME_HDR_LEN + 155] = 0;
   wire[RR_BINFRAME_HDR_LEN + 156] = 0;
   wire[RR_BINFRAME_HDR_LEN + 157] = 0; /* No zero-total transfers. */
   assert(rr_binframe_parse(wire, (size_t)n, &frame) == 0);
   assert(!rr_catalog_wire_unpack(&frame, &chunk));
   free(wire);
   puts("PASS: native SDR catalog chunk framing, integrity metadata and bounds");
   return 0;
}
