// SPDX-License-Identifier: MIT
#include "bridge.iq.h"
#include <errno.h>
#include <string.h>
#ifdef _WIN32
/* These framed bridge helpers operate on sockets, not CRT file handles.
 * Native clients may use Windows datagram sockets; WinSock reports
 * WSAEMSGSIZE on truncation even without POSIX MSG_TRUNC. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <librustyaxe/net.win32.h>
#ifndef MSG_DONTWAIT
#define MSG_DONTWAIT 0
#endif
#ifndef MSG_TRUNC
#define MSG_TRUNC 0
#endif
#else
#include <sys/socket.h>
#endif
/* RRIQ, version, sample format, zero flags, rate, center, sequence,
 * count, reserved. All integers big-endian; sample payload is as specified
 * by format. Untrusted messages are validated before graph publication. */
#define IQ_HEADER 28u
static void put32(uint8_t *p, uint32_t x) {
   p[0] = (uint8_t)(x >> 24);
   p[1] = (uint8_t)(x >> 16);
   p[2] = (uint8_t)(x >> 8);
   p[3] = (uint8_t)x;
}
static uint32_t get32(const uint8_t *p) {
   return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void put64(uint8_t *p, uint64_t x) {
   put32(p, (uint32_t)(x >> 32));
   put32(p + 4, (uint32_t)x);
}
static uint64_t get64(const uint8_t *p) {
   return (uint64_t)get32(p) << 32 | get32(p + 4);
}
size_t rrp_bridge_iq_sample_size(unsigned format) {
   switch (format) {
      case RRP_BRIDGE_IQ_CU8:
         return 2;
      case RRP_BRIDGE_IQ_CS16:
         return 4;
      case RRP_BRIDGE_IQ_CF32:
         return 8;
      default:
         return 0;
   }
}
int rrp_bridge_iq_send(int fd, const void *samples, size_t count, uint32_t rate, uint64_t center, unsigned format, uint32_t sequence) {
   size_t stride = rrp_bridge_iq_sample_size(format);
   if (fd < 0 || !samples || !stride || !count || count > RRP_BRIDGE_IQ_SAMPLES || rate < 8000 || rate > 40000000 || center < 1000 ||
       center > 1000000000000ULL) {
      return -1;
   }
   uint8_t wire[IQ_HEADER + RRP_BRIDGE_IQ_MAX_BYTES] = {0};
   memcpy(wire, "RRIQ", 4);
   wire[4] = 1;
   wire[5] = (uint8_t)format;
   put32(wire + 8, rate);
   put64(wire + 12, center);
   put32(wire + 20, sequence);
   wire[24] = (uint8_t)(count >> 8);
   wire[25] = (uint8_t)count;
   memcpy(wire + IQ_HEADER, samples, count * stride);
   ssize_t n;
   do {
      n = send(fd, wire, IQ_HEADER + count * stride, MSG_DONTWAIT | MSG_NOSIGNAL);
   } while (n < 0 && errno == EINTR);
   if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return 0;
   }
   return n == (ssize_t)(IQ_HEADER + count * stride) ? 1 : -1;
}
int rrp_bridge_iq_recv(int fd, rrp_bridge_iq_frame_t *frame) {
   if (fd < 0 || !frame) {
      return -1;
   }
   uint8_t wire[IQ_HEADER + RRP_BRIDGE_IQ_MAX_BYTES];
   ssize_t n;
   do {
      n = recv(fd, wire, sizeof(wire), MSG_DONTWAIT | MSG_TRUNC);
   } while (n < 0 && errno == EINTR);
   if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return 0;
   }
   if (n < (ssize_t)(IQ_HEADER + 2) || n > (ssize_t)sizeof(wire) || memcmp(wire, "RRIQ", 4) || wire[4] != 1 || wire[6] || wire[7] || wire[26] || wire[27]) {
      return -1;
   }
   size_t stride = rrp_bridge_iq_sample_size(wire[5]);
   uint32_t rate = get32(wire + 8);
   uint64_t center = get64(wire + 12);
   unsigned count = (unsigned)wire[24] << 8 | wire[25];
   if (!stride || count == 0 || count > RRP_BRIDGE_IQ_SAMPLES || rate < 8000 || rate > 40000000 || center < 1000 || center > 1000000000000ULL ||
       (size_t)n != IQ_HEADER + count * stride) {
      return -1;
   }
   frame->format = wire[5];
   frame->rate = rate;
   frame->center_hz = center;
   frame->sequence = get32(wire + 20);
   frame->count = (uint16_t)count;
   memcpy(frame->samples, wire + IQ_HEADER, count * stride);
   return 1;
}
