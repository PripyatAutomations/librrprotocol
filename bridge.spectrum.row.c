// SPDX-License-Identifier: GPL-2.0-only
#include <librrprotocol/bridge.spectrum.row.h>
#ifdef _WIN32
#include <winsock2.h>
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

bool rr_bridge_spectrum_valid(const rr_bridge_spectrum_row *r) {
   return r && r->magic == RR_BRIDGE_SPECTRUM_MAGIC && r->version == 1 && r->bins == RR_BRIDGE_SPECTRUM_BINS && r->high_hz > r->low_hz &&
          r->high_hz <= UINT64_C(10000000000);
}

int rr_bridge_spectrum_send(int fd, const rr_bridge_spectrum_row *r) {
   if (!rr_bridge_spectrum_valid(r)) {
      return -1;
   }
   ssize_t n = send(fd, r, sizeof(*r), MSG_DONTWAIT | MSG_NOSIGNAL);

   if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
      return 0;
   }

   return n == sizeof(*r) ? 1 : -1;
}

int rr_bridge_spectrum_recv(int fd, rr_bridge_spectrum_row *r) {
   ssize_t n = recv(fd, r, sizeof(*r), MSG_DONTWAIT | MSG_TRUNC);

   if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
      return 0;
   }

   return n == sizeof(*r) && rr_bridge_spectrum_valid(r) ? 1 : -1;
}
