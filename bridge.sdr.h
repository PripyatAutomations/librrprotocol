//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
// Shared receiver-driver ABI. Drivers run inside an isolated rrbridge process.
#ifndef RRPROTOCOL_BRIDGE_SDR_H
#define RRPROTOCOL_BRIDGE_SDR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RRP_SDR_ABI_VERSION 8u

typedef struct rrp_sdr_host {
   void (*audio_pcm16)(void *user, const int16_t *samples, size_t count, unsigned sample_rate);
   void (*status)(void *user, const char *message);
   // Actual hardware state, independent of command acceptance and module load.
   void (*state)(void *user, bool available, uint64_t hz, const char *mode);
   void (*complete)(void *user, uint64_t request, bool success);
   const char *(*setting)(void *user, const char *key);
   void *user;
   void (*metadata)(void *user, const char *key, const char *value);
   /* Typed RF I/Q; never silently convert full-rate I/Q into PCM.
    * Payload is interleaved complex samples in bridge.iq.h format. */
   void (*iq)(void *user, const void *samples, size_t complex_count, uint32_t sample_rate, uint64_t center_hz, unsigned format);
} rrp_sdr_host_t;

/* Additive extension of the v8 host ABI: a single isolated bridge may
 * opt into native interleaved PCM16. Old modules retain their callback;
 * new modules fall back to mono when the host has not opted in.
 * Set/clear on the bridge host thread, before/after driver lifetime. */
typedef void (*rrp_sdr_pcm16_format_fn)(void *user, const int16_t *samples, size_t frames, unsigned rate, unsigned channels);
void rrp_sdr_host_set_pcm16_format(void *user, rrp_sdr_pcm16_format_fn callback);
void rrp_sdr_host_emit_pcm16_format(const rrp_sdr_host_t *host, const int16_t *samples, size_t frames, unsigned rate, unsigned channels);

/* Hardware capabilities, not authorization or instantaneous availability. RX/TX must be checked independently. A bridge may report TX even when rrserver policy
 * forbids it; neither implies permission to transmit.
 * mode strings use the same space-separated spelling as property.enum. The caller must not free strings; they remain owned by the driver.
 */
typedef struct rrp_sdr_capabilities {
   bool rx;
   bool tx;
   bool rx_audio;
   bool rx_iq;
   bool rx_waterfall;
   bool waterfall_zoom;
   uint16_t waterfall_zoom_min, waterfall_zoom_max;
   bool tx_audio;
   uint64_t rx_min_hz, rx_max_hz;
   uint64_t tx_min_hz, tx_max_hz;
   const char *rx_modes;
   const char *tx_modes;
} rrp_sdr_capabilities_t;

typedef struct rrp_sdr_driver {
   uint32_t abi_version;
   const char *name;
   // Each opened receiver has independent state; opaque instance belongs to driver.
   void *(*create)(const rrp_sdr_host_t *host);
   void (*destroy)(void *instance);
   // Queried again before online state: may reflect newly learned device limits.
   bool (*capabilities)(void *instance, rrp_sdr_capabilities_t *out);
   // Called on the host thread. Drivers own external transport/protocol details.
   // start/poll must not block; state reports connection readiness separately.
   bool (*start)(void *instance);
   void (*poll)(void *instance);
   // true accepts a request; complete must follow, after device confirmation.
   // false rejects immediately. Only one request is outstanding per instance.
   bool (*set_receiver)(void *instance, uint64_t request, uint64_t hz, const char *mode);
   // Optional formatter and transport-payload hooks, also useful to driver tests.
   bool (*tune)(void *instance, uint64_t hz, const char *mode, char *command, size_t capacity);
   // Incoming WebSocket payload, NOT a raw TCP stream.
   bool (*receive)(void *instance, const void *frame, size_t length);
   /* Optional RF waterfall control, called on the bridge host thread. */
   bool (*set_waterfall)(void *instance, bool enabled, unsigned zoom, uint64_t center_hz);
   /* Optional device-specific, validated controls. Never block on I/O. */
   bool (*set_control)(void *instance, const char *name, const char *value);
} rrp_sdr_driver_t;

// true = success, false = failure.
bool rrp_sdr_register(const rrp_sdr_driver_t *driver);
void rrp_sdr_unregister(const rrp_sdr_driver_t *driver);
const rrp_sdr_driver_t *rrp_sdr_find(const char *name);
#endif
