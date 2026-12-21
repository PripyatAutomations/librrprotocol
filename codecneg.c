// librustyaxe/codecneg.c: support for using gstreamer for audio streams
//    https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
//
//
// Here we handle moving audio between the server and gstreamer
//
// Here we manage negotiating codecs that are supported between both sides
// and framing audio.
//
#include <stdint.h>
#include <limits.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/un.h>
#endif
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <librustyaxe/core.h>
#include <librrprotocol/rrprotocol.h>
#include <librrprotocol/codecneg.h>

/* A codec name identifies its decoded PCM shape as well as its
 * compression format. Never silently turn a stereo profile into mono. */
bool rr_audio_codec_format(const char codec[4], rr_audio_codec_format_t *out) {
   if (!codec || !out || strlen(codec) != 4) return false;
   static const struct {
      char id[5];
      rr_audio_codec_format_t format;
   } profiles[] = {
      {"opus", {16000, 1, 24000}},
      /* Shipped GStreamer oggv/flac pipelines both accept and emit
       * S16LE/16 kHz mono. They need explicit contracts on BOTH peers:
       * silently substituting unknown codec PCM is never permitted.
       * Lossless FLAC's nominal rate is a planning estimate, not a cap. */
      {"oggv", {16000, 1, 80000}},
      {"flac", {16000, 1, 768000}},
      {"op48", {48000, 1, 64000}},
      {"ops2", {48000, 2, 128000}},
      {"pc16", {16000, 1, 256000}},
      {"g722", {16000, 1, 64000}},
      {"mu16", {16000, 1, 128000}},
      {"mu08", {16000, 1, 64000}},
      {"aacv", {16000, 1, 32000}}
   };
   for (size_t i = 0; i < sizeof(profiles) / sizeof(profiles[0]); i++) {
      if (!memcmp(codec, profiles[i].id, 4)) {
         *out = profiles[i].format;
         return true;
      }
   }
   return false;
}
bool rr_audio_codec_is_hq(const char codec[4]) {
   return codec && strlen(codec) == 4 &&
          (!memcmp(codec, "op48", 4) || !memcmp(codec, "ops2", 4));
}

// if passed NULL for codecs, use all available codecs
dict *media_capab_prepare(const char *codecs) {
   if (!codecs) {
      return NULL;
   }
   dict *message = dict_new();

   if (!message) {
      return NULL;
   }
   dict_add(message, "msg.type", "media");
   dict_add(message, "media.cmd", "capab");
   dict_add(message, "media.codecs", codecs);

   return message;
}

char *codec_filter_common(const char *preferred, const char *available) {
   char *result = NULL;
   size_t res_sz = 0;

   if (!preferred || !available) {
      Log(LOG_WARN, "codecneg", "codec_filter_common: empty list -- preferred:<%p> available:<%p>", preferred, available);

      return NULL;
   }
   const char *p = preferred;
   while (*p) {
      while (*p == ' ') {
         p++;
      }

      if (!*p) {
         break;
      }
      const char *start = p;
      while (*p && *p != ' ') {
         p++;
      }
      size_t len = p - start;

      const char *a = available;
      while (*a) {
         while (*a == ' ') {
            a++;
         }

         if (!*a) {
            break;
         }
         const char *astart = a;
         while (*a && *a != ' ') {
            a++;
         }
         size_t alen = a - astart;

         if (len == alen && memcmp(start, astart, len) == 0) {
            char *new_result = realloc(result, res_sz + len + 2);

            if (!new_result) {
               free(result);

               return NULL;
            }
            result = new_result;
            memcpy(result + res_sz, start, len);
            res_sz += len;
            result[res_sz++] = ' ';
            result[res_sz] = '\0';
            break; // break out of 'available' loop, continue with next
            // preferred
         }
      }
   }

   if (res_sz > 0 && result[res_sz - 1] == ' ') {
      result[--res_sz] = 0;
   }
   Log(LOG_CRAZY, "codecneg", "codec_filter_common(|%s|, |%s|) returned |%s|", preferred, available, result);

   return result;
}

char *codec_filter_test_mode(const char *codecs, bool test_mode) {
   if (!codecs) {
      return NULL;
   }

   char *result = strdup("");

   if (!result) {
      return NULL;
   }
   size_t result_len = 0;
   const char *p = codecs;

   while (*p) {
      while (*p == ' ') {
         p++;
      }

      if (!*p) {
         break;
      }

      const char *start = p;
      while (*p && *p != ' ') {
         p++;
      }
      size_t len = (size_t)(p - start);

      if (!test_mode && len == 4 && codec_is_test_variant(start)) {
         continue;
      }

      size_t extra = len + (result_len ? 1 : 0);
      char *grown = realloc(result, result_len + extra + 1);

      if (!grown) {
         free(result);

         return NULL;
      }
      result = grown;

      if (result_len) {
         result[result_len++] = ' ';
      }
      memcpy(result + result_len, start, len);
      result_len += len;
      result[result_len] = '\0';
   }

   /* Test mode is deliberately additive for the built-in audio formats. This lets an older user config that lists the original tone variants pick up the newer
    * pink variants without silently changing production codec lists when test mode is disabled. */
   if (test_mode) {
      static const char *const variants[][3] = {{"pc16", "pc1T", "pc1P"}, {"g722", "g72T", "g72P"}, {"mu16", "mu1T", "mu1P"}, {"mu08", "mu0T", "mu0P"},
                                                {"opus", "opuT", "opuP"}, {"oggv", "oggT", "oggP"}, {"aacv", "aacT", "aacP"}, {"flac", "flaT", "flaP"}};

      for (size_t i = 0; i < sizeof(variants) / sizeof(variants[0]); i++) {
         bool enabled = false;

         for (size_t j = 0; j < 3; j++) {
            const char *q = codecs;
            while (*q) {
               while (*q == ' ') {
                  q++;
               }

               if (!*q) {
                  break;
               }
               const char *start = q;
               while (*q && *q != ' ') {
                  q++;
               }
               size_t len = (size_t)(q - start);

               if (len == 4 && memcmp(start, variants[i][j], 4) == 0) {
                  enabled = true;
                  break;
               }
            }

            if (enabled) {
               break;
            }
         }

         if (!enabled) {
            continue;
         }

         for (size_t j = 1; j < 3; j++) {
            bool present = false;
            const char *q = result;
            while (*q) {
               while (*q == ' ') {
                  q++;
               }

               if (!*q) {
                  break;
               }
               const char *start = q;
               while (*q && *q != ' ') {
                  q++;
               }
               size_t len = (size_t)(q - start);

               if (len == 4 && memcmp(start, variants[i][j], 4) == 0) {
                  present = true;
                  break;
               }
            }

            if (present) {
               continue;
            }
            size_t len = strlen(variants[i][j]);
            char *grown = realloc(result, result_len + len + (result_len ? 1 : 0) + 1);

            if (!grown) {
               free(result);

               return NULL;
            }
            result = grown;

            if (result_len) {
               result[result_len++] = ' ';
            }
            memcpy(result + result_len, variants[i][j], len);
            result_len += len;
            result[result_len] = '\0';
         }
      }
   }

   return result;
}

bool codec_is_test_variant(const char codec[4]) {
   return codec && codec[0] && codec[1] && codec[2] && (codec[3] == 'T' || codec[3] == 'P');
}

/* Never fall back to pc16 or the pseudo-codecs used by test generators.
 * Prefer lossless when the slowest peer can afford it; otherwise Opus
 * provides the best default quality at modest voice bitrates. This lookup
 * is intentionally explicit so newly installed codecs are not enabled
 * before their transport framing and bandwidth behavior are reviewed. */
static bool rr_room_voice_has_codec(const char *list, const char *codec) {
   if (!list || !codec) {
      return false;
   }
   while (*list) {
      while (*list == ' ' || *list == '\t') {
         list++;
      }
      const char *start = list;
      while (*list && *list != ' ' && *list != '\t') {
         list++;
      }
      if ((size_t)(list - start) == 4 && !memcmp(start, codec, 4)) {
         return true;
      }
   }
   return false;
}

bool rr_room_voice_select(const rr_room_voice_peer_t *peers, size_t count,
                          const char *active_codec, rr_room_voice_choice_t *out) {
   static const struct {
      const char *codec;
      unsigned min_kbps;
   } priority[] = {
      {"flac", 768}, {"opus", 24}, {"aacv", 96},
      {"oggv", 80}, {"g722", 48}
   };
   if (!out) {
      return false;
   }
   memset(out, 0, sizeof(*out));
   if (!peers || !count) {
      return false;
   }
   unsigned bandwidth = UINT_MAX;
   for (size_t i = 0; i < count; ++i) {
      if (!peers[i].codecs || !peers[i].bandwidth_kbps) {
         return false;
      }
      if (peers[i].bandwidth_kbps < bandwidth) {
         bandwidth = peers[i].bandwidth_kbps;
      }
   }
   out->bandwidth_kbps = bandwidth;
   for (size_t c = 0; c < sizeof(priority) / sizeof(priority[0]); ++c) {
      if (bandwidth < priority[c].min_kbps) {
         continue;
      }
      bool common = true;
      for (size_t i = 0; i < count; ++i) {
         if (!rr_room_voice_has_codec(peers[i].codecs, priority[c].codec)) {
            common = false;
            break;
         }
      }
      if (common) {
         memcpy(out->codec, priority[c].codec, 4);
         out->changed = !active_codec || strncmp(active_codec, out->codec, 5);
         return true;
      }
   }
   return false;
}

bool rr_room_voice_payload_wrap(uint8_t *out, size_t capacity, unsigned speaker,
                                const void *compressed, size_t bytes, size_t *written) {
   if (written) {
      *written = 0;
   }
   if (!out || !compressed || !bytes || !written ||
       !speaker || speaker > RR_ROOM_VOICE_SPEAKER_MAX ||
       bytes >= SIZE_MAX || capacity < bytes + 1) {
      return false;
   }
   out[0] = (uint8_t)speaker;
   memcpy(out + 1, compressed, bytes);
   *written = bytes + 1;
   return true;
}

bool rr_room_voice_payload_unwrap(const void *packet, size_t bytes,
                                  unsigned *speaker, const uint8_t **compressed,
                                  size_t *compressed_bytes) {
   if (!packet || bytes < 2 || !speaker || !compressed || !compressed_bytes) {
      return false;
   }
   const uint8_t *data = packet;
   if (!data[0] || data[0] > RR_ROOM_VOICE_SPEAKER_MAX) {
      return false;
   }
   *speaker = data[0];
   *compressed = data + 1;
   *compressed_bytes = bytes - 1;
   return true;
}
