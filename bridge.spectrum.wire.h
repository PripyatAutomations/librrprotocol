// This is part of RustyRig: https://github.com/PripyatAutomations/rustyrig-fw
// SPDX-License-Identifier: GPL-2.0-only
// See doc/LICENSE for the full GNU General Public License version 2 text.
// RustyRig RF spectrum network payload v1 (GPL-2.0-only).
// This is separate from rrbridge's host-local native struct/seqpacket ABI.
#ifndef RRBRIDGE_SPECTRUM_WIRE_H
#define RRBRIDGE_SPECTRUM_WIRE_H
#include <librrprotocol/bridge.spectrum.row.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* "RFR1", version=1; fixed offsets, network byte order. The outer RR_BINFRAME_SUBSYS_WATERFALL header carries stream identity, room admission and fanout
 * sequence. Only power bins are quantized as bytes. */
#define RR_RF_WIRE_CODEC "rf01"
#define RR_RF_WIRE_LEN (32u + RR_BRIDGE_SPECTRUM_BINS)
void rr_rf_put32(uint8_t *p, uint32_t v);

uint32_t rr_rf_get32(const uint8_t *p);

void rr_rf_put64(uint8_t *p, uint64_t v);

uint64_t rr_rf_get64(const uint8_t *p);

bool rr_rf_wire_pack(uint8_t out[RR_RF_WIRE_LEN], const rr_bridge_spectrum_row *row);

bool rr_rf_wire_unpack(rr_bridge_spectrum_row *row, const void *packet, size_t length);

#endif
