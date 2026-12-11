//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
#include <librrprotocol/bridge.media.h>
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

int rrp_bridge_media_send_format(int fd, const int16_t *samples, size_t frames, unsigned rate, unsigned channels) {
   if (fd < 0 || !samples || !frames || (channels != 1 && channels != 2) ||
       frames > RRP_BRIDGE_MEDIA_SAMPLES / channels || rate < 8000 || rate > 48000) {
      return -1;
   }
   const size_t count = frames * channels;
   uint8_t wire[12 + 2 * RRP_BRIDGE_MEDIA_SAMPLES] = {'R', 'R', 'B', 'A', 1, 1, 0, 0};
   if (channels == 2) {
      wire[4] = 2;
      wire[6] = 2;
   }
   for (int i = 0; i < 4; i++) {
      wire[8 + i] = rate >> (24 - 8 * i);
   }
   for (size_t i = 0; i < count; i++) {
      wire[12 + 2 * i] = (uint16_t)samples[i];
      wire[13 + 2 * i] = (uint16_t)samples[i] >> 8;
   }
   ssize_t n;
   do {
      n = send(fd, wire, 12 + 2 * count, MSG_DONTWAIT | MSG_NOSIGNAL);
   } while (n < 0 && errno == EINTR);

   if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return 0;
   }
   return n == (ssize_t)(12 + 2 * count) ? 1 : -1;
}

int rrp_bridge_media_send(int fd, const int16_t *samples, size_t count, unsigned rate) {
   return rrp_bridge_media_send_format(fd, samples, count, rate, 1);
}

int rrp_bridge_media_recv_format(int fd, struct rrp_bridge_pcm_format *frame) {
   if (fd < 0 || !frame) {
      return -1;
   }
   uint8_t wire[12 + 2 * RRP_BRIDGE_MEDIA_SAMPLES];
   ssize_t n = recv(fd, wire, sizeof(wire), MSG_DONTWAIT | MSG_TRUNC);

   if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
      return 0;
   }
   if (n < 14 || n > (ssize_t)sizeof(wire) || (n & 1) || memcmp(wire, "RRBA", 4) || wire[5] != 1 || wire[7]) {
      return -1;
   }
   unsigned channels;
   if (wire[4] == 1 && !wire[6]) {
      channels = 1;
   } else if (wire[4] == 2 && (wire[6] == 1 || wire[6] == 2)) {
      channels = wire[6];
   } else {
      return -1;
   }
   const size_t samples = (size_t)(n - 12) / 2;
   if (samples % channels) {
      return -1;
   }
   const unsigned rate = ((uint32_t)wire[8] << 24) | ((uint32_t)wire[9] << 16) | ((uint32_t)wire[10] << 8) | wire[11];
   if (rate < 8000 || rate > 48000) {
      return -1;
   }
   frame->rate = rate;
   frame->channels = channels;
   frame->count = samples / channels;
   for (size_t i = 0; i < samples; i++) {
      frame->samples[i] = (int16_t)((uint16_t)wire[12 + 2 * i] | ((uint16_t)wire[13 + 2 * i] << 8));
   }
   return 1;
}

int rrp_bridge_media_recv(int fd, struct rrp_bridge_pcm *frame) {
   if (!frame) {
      return -1;
   }
   struct rrp_bridge_pcm_format native;
   int result = rrp_bridge_media_recv_format(fd, &native);
   if (result != 1) {
      return result;
   }
   frame->rate = native.rate;
   frame->count = native.count;
   if (native.channels == 1) {
      memcpy(frame->samples, native.samples, native.count * sizeof(int16_t));
   } else {
      for (size_t i = 0; i < native.count; i++) {
         frame->samples[i] = (int16_t)(((int32_t)native.samples[2 * i] + native.samples[2 * i + 1]) / 2);
      }
   }
   return 1;
}
