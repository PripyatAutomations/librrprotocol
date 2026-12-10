//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
// Bounded local PCM transport, independent of bridge control records.
#ifndef RRPROTOCOL_BRIDGE_MEDIA_H
#define RRPROTOCOL_BRIDGE_MEDIA_H
#include <stddef.h>
#include <stdint.h>
#define RRP_BRIDGE_MEDIA_FD 4
#define RRP_BRIDGE_MEDIA_SAMPLES 2048
struct rrp_bridge_pcm {
   unsigned rate;
   size_t count;
   int16_t samples[RRP_BRIDGE_MEDIA_SAMPLES];
};
/* Native PCM records contain mono or interleaved stereo S16LE.
 * Count is frames, and the total number of samples is bounded. Legacy
 * mono records are unchanged; stereo uses a versioned header. */
struct rrp_bridge_pcm_format {
   unsigned rate;
   unsigned channels;
   size_t count;
   int16_t samples[RRP_BRIDGE_MEDIA_SAMPLES];
};
int rrp_bridge_media_send_format(int fd, const int16_t *samples, size_t frames, unsigned rate, unsigned channels);
int rrp_bridge_media_recv_format(int fd, struct rrp_bridge_pcm_format *frame);
// Send: 1=sent, 0=dropped under backpressure, -1=invalid/closed.
int rrp_bridge_media_send(int fd, const int16_t *samples, size_t count, unsigned rate);
// Legacy mono receive: stereo records are explicitly downmixed.
int rrp_bridge_media_recv(int fd, struct rrp_bridge_pcm *frame);
#endif
