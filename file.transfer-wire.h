// SPDX-License-Identifier: GPL-2.0-only
#ifndef RR_FILE_TRANSFER_WIRE_H
#define RR_FILE_TRANSFER_WIRE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* FILE binframe codec "fl01". The full binary frame remains on a reliable
 * ordered WebSocket; this is only its bounded payload. Each chunk is bound
 * to a 36-byte UUID transfer ID, an absolute offset and an explicit FIN.
 * No sender, recipient, room or privilege is trusted from the payload. */
#define RR_FILE_FRAME_CODEC "fl01"
#define RR_FILE_FRAME_PREFIX 45u
#define RR_FILE_FRAME_MAX_CHUNK 24576u
#define RR_FILE_FRAME_FIN 0x01u

typedef struct rr_file_chunk {
   char id[37];
   uint64_t offset;
   const uint8_t *bytes;
   size_t length;
   bool fin;
} rr_file_chunk_t;

bool rr_file_uuid_valid(const char *id);

bool rr_file_chunk_pack(uint8_t *out, size_t cap, const char *id, uint64_t offset, const void *bytes, size_t len, bool fin, size_t *written);

bool rr_file_chunk_unpack(rr_file_chunk_t *chunk, const uint8_t *data, size_t len);

/* Offer deadline: room membership at send time never implies consent. */
#define RR_FILE_OFFER_WAIT_SECONDS 30u
bool rr_file_offer_accepts(uint64_t opened_monotonic_s, uint64_t now_monotonic_s);
#endif
