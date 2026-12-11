//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// SPDX-License-Identifier: GPL-2.0-only
/* Versioned bounded RF spectrum rows from rrbridge to its local host. Deliberately independent of audio and control channels. */
#ifndef RRBRIDGE_SPECTRUM_ROW_H
#define RRBRIDGE_SPECTRUM_ROW_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
/* Protocol layout has no dependency on the host socket implementation. */
#define RR_BRIDGE_SPECTRUM_FD 5
#define RR_BRIDGE_SPECTRUM_BINS 1024
typedef struct {
   uint32_t magic, version;
   uint64_t low_hz, high_hz;
   uint32_t sequence, bins;
   uint8_t power[RR_BRIDGE_SPECTRUM_BINS];
} rr_bridge_spectrum_row;
#define RR_BRIDGE_SPECTRUM_MAGIC UINT32_C(0x52525350)
bool rr_bridge_spectrum_valid(const rr_bridge_spectrum_row *r);

/* Native fixed-layout IPC is same-build, same-host only. Never send over a network; remote spectrum publication requires an independently versioned
 * endianness-defined protocol. */
int rr_bridge_spectrum_send(int fd, const rr_bridge_spectrum_row *r);

int rr_bridge_spectrum_recv(int fd, rr_bridge_spectrum_row *r);

#endif
