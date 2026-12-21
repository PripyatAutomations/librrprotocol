//
// inc/librustyaxe/codecneg.h
//    This is part of rustyrig-fw.
// https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
//
#if !defined(__common_codecneg_h)
#define __common_codecneg_h
#include <stdint.h>
#include <stddef.h>
#include <librustyaxe/dict.h>
#include <stdbool.h>
#include <ctype.h>
#include <sys/types.h>

struct ws_frame {
   uint8_t magic[2];
   uint8_t *data;
   size_t len;
   enum { WS_MEDIA_NONE = 0, WS_MEDIA_AUDIO, WS_MEDIA_VIDEO, WS_MEDIA_FILE } data_type;
   struct ws_frame *next;
} __attribute__((packed));

// This is sent as json before any audio samples can be exchanged
struct audio_header {
   char codec[5];        // e.g. "mu16"
   uint32_t sample_rate; // sample rate in hz
   uint8_t channel_id;   // Channel ID: 0 for RX, 1 for TX, etc
} __attribute__((packed));
typedef struct audio_header au_header_t;

typedef struct audio_frame {
   uint8_t chan_id;          // Channel ID for sample
   uint16_t data_len;        // # of bytes in the data
   uint8_t *data;            // raw sample data
   struct audio_frame *next; // next frame
} au_frame_t;

/* Audio wire codec profiles are defined once for both sides of a stream.
 * Names are four bytes to fit the unchanged binary media frame.
 * "opus", "oggv", and "flac" currently declare 16 kHz mono S16LE
 * decoded PCM. HQ Opus profiles use separate IDs to prevent mono
 * decoders misclocking PCM. The bitrate field is a planning estimate
 * (especially for lossless FLAC), never a limit on encoded packets.
 * Codec support does not imply that an endpoint can execute the profile. */
typedef struct rr_audio_codec_format {
   uint32_t pcm_rate_hz;
   uint8_t pcm_channels;
   uint32_t target_bitrate_bps;
} rr_audio_codec_format_t;
/* Returns false for non-audio, unknown or custom codec IDs. Callers must
 * validate their actual pipeline contract independently for custom codecs. */
bool rr_audio_codec_format(const char codec[4], rr_audio_codec_format_t *out);
bool rr_audio_codec_is_hq(const char codec[4]);

// ws_send_media_capab: Send our media.capab message. If codecs is not NULL,
// send overlapping codecs, else send all preferred codecs.
extern dict *media_capab_prepare(const char *codecs);

// codec_filter_common: Return a string with only the codecs supported by both
// parties or NULL. *MUST* be freed if not NULL!
extern char *codec_filter_common(const char *preferred, const char *available);

// Return a copy of codecs with test IDs (the four-character IDs ending in
// uppercase 'T' or 'P') removed when test_mode is false. In test mode, add
// missing built-in tone/pink siblings for configured audio formats. The
// returned string must be freed by the caller.
extern char *codec_filter_test_mode(const char *codecs, bool test_mode);

// Test variants are server-side RX sources. They must not be selected for a
// radio TX channel, where the client supplies the audio.
extern bool codec_is_test_variant(const char codec[4]);


/* Room voice uses a single negotiated compressed codec for every participant.
 * Bandwidth is the participant's usable voice allocation, in kbit/s. This
 * policy is separate from rig RX/TX codec negotiation and never uses PCM16. */
typedef struct rr_room_voice_peer {
   const char *codecs;         /* Space-separated four-character codec IDs. */
   unsigned bandwidth_kbps;
} rr_room_voice_peer_t;

typedef struct rr_room_voice_choice {
   char codec[5];              /* Empty only when no viable common codec exists. */
   unsigned bandwidth_kbps;   /* Lowest participant bandwidth. */
   bool changed;              /* True only if active stream must change codec. */
} rr_room_voice_choice_t;

/* false means no safe mutually supported codec: do not enable room TX. */
bool rr_room_voice_select(const rr_room_voice_peer_t *peers, size_t count,
                          const char *active_codec, rr_room_voice_choice_t *out);

/* Room voice transport v1: a speaker slot (1..128), followed by untouched
 * compressed codec data. The receiver owns one decoder per active slot,
 * allowing local mixing without a server-side decode/re-encode step. */
#define RR_ROOM_VOICE_SPEAKER_MAX 128u
bool rr_room_voice_payload_wrap(uint8_t *out, size_t capacity, unsigned speaker,
                                const void *compressed, size_t bytes, size_t *written);
bool rr_room_voice_payload_unwrap(const void *packet, size_t bytes,
                                  unsigned *speaker, const uint8_t **compressed,
                                  size_t *compressed_bytes);

#endif // !defined(__common_codecneg_h)
