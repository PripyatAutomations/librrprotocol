// SPDX-License-Identifier: MIT
/* Local, bounded complex-I/Q channel. Wire samples are interleaved I,Q:
 * CU8, little-endian CS16 or little-endian IEEE754 CF32.
 * Independent of bridge control (FD3), PCM (FD4), RF spectrum (FD5).
 * The producer owns RF center/rate; consumers must never infer either. */
#ifndef RRPROTOCOL_BRIDGE_IQ_H
#define RRPROTOCOL_BRIDGE_IQ_H
#include <stddef.h>
#include <stdint.h>
#define RRP_BRIDGE_IQ_FD 6
#define RRP_BRIDGE_IQ_SAMPLES 1024u
#define RRP_BRIDGE_IQ_MAX_BYTES (8u * RRP_BRIDGE_IQ_SAMPLES)
#define RRP_BRIDGE_IQ_CU8 1u
#define RRP_BRIDGE_IQ_CS16 2u
#define RRP_BRIDGE_IQ_CF32 3u
typedef struct rrp_bridge_iq_frame {
   uint64_t center_hz;
   uint32_t rate, sequence;
   uint16_t count;
   uint8_t format;
   uint8_t samples[RRP_BRIDGE_IQ_MAX_BYTES];
} rrp_bridge_iq_frame_t;
size_t rrp_bridge_iq_sample_size(unsigned format);
/* send: 1=sent, 0=dropped under backpressure, -1=invalid/closed.
 * recv: 1=complete validated record, 0=would block, -1=invalid/closed.
 * Only one fixed-size SOCK_SEQPACKET record at a time. */
int rrp_bridge_iq_send(int fd, const void *samples, size_t complex_count,
   uint32_t rate, uint64_t center_hz, unsigned format, uint32_t sequence);
int rrp_bridge_iq_recv(int fd, rrp_bridge_iq_frame_t *frame);
#endif
