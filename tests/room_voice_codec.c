// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <string.h>
#include <librrprotocol/codecneg.h>

int main(void) {
   rr_room_voice_choice_t choice;
   rr_room_voice_peer_t peers[] = {
      {.codecs = "pc16 flac opus g722", .bandwidth_kbps = 1500},
      {.codecs = "opus flac", .bandwidth_kbps = 1200}
   };
   assert(rr_room_voice_select(peers, 2, NULL, &choice));
   assert(!strcmp(choice.codec, "flac") && choice.changed);
   assert(rr_room_voice_select(peers, 2, "flac", &choice));
   assert(!choice.changed);
   peers[1].bandwidth_kbps = 96;
   assert(rr_room_voice_select(peers, 2, "flac", &choice));
   assert(!strcmp(choice.codec, "opus") && choice.changed);
   assert(rr_room_voice_select(peers, 2, "opus", &choice));
   assert(!choice.changed);
   peers[1].codecs = "g722 pc16";
   assert(rr_room_voice_select(peers, 2, "opus", &choice));
   assert(!strcmp(choice.codec, "g722"));
   peers[1].codecs = "pc16";
   assert(!rr_room_voice_select(peers, 2, "g722", &choice));
   assert(!choice.codec[0]);
   peers[1].codecs = "opuT opuP pc16";
   assert(!rr_room_voice_select(peers, 2, NULL, &choice));
   peers[1].codecs = "opus";
   peers[1].bandwidth_kbps = 10;
   assert(!rr_room_voice_select(peers, 2, NULL, &choice));
   peers[1].bandwidth_kbps = 64;
   assert(rr_room_voice_select(peers, 2, "opus", &choice));
   assert(!choice.changed);
   assert(!rr_room_voice_select(NULL, 0, NULL, &choice));
   assert(!rr_room_voice_select(peers, 2, NULL, NULL));
   const uint8_t opus[] = {0xf8, 0xff, 0x12, 0x34};
   uint8_t wrapped[sizeof(opus) + 1] = {0};
   size_t length = 0, compressed_length = 0;
   unsigned speaker = 0;
   const uint8_t *compressed = NULL;
   assert(rr_room_voice_payload_wrap(wrapped, sizeof(wrapped), 128, opus,
                                     sizeof(opus), &length));
   assert(length == sizeof(wrapped) && wrapped[0] == 128);
   assert(rr_room_voice_payload_unwrap(wrapped, length, &speaker,
                                       &compressed, &compressed_length));
   assert(speaker == 128 && compressed_length == sizeof(opus));
   assert(!memcmp(compressed, opus, sizeof(opus)));
   assert(!rr_room_voice_payload_wrap(wrapped, sizeof(wrapped), 129, opus,
                                      sizeof(opus), &length));
   assert(!rr_room_voice_payload_wrap(wrapped, sizeof(wrapped) - 1, 1, opus,
                                      sizeof(opus), &length));
   assert(!rr_room_voice_payload_wrap(wrapped, sizeof(wrapped), 0, opus,
                                      sizeof(opus), &length));
   assert(!rr_room_voice_payload_unwrap(wrapped, 1, &speaker,
                                        &compressed, &compressed_length));
   wrapped[0] = 0;
   assert(!rr_room_voice_payload_unwrap(wrapped, sizeof(wrapped), &speaker,
                                        &compressed, &compressed_length));
   return 0;
}
