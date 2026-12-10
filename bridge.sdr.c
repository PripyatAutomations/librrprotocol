//      This is part of rustyrig-fw. https://github.com/pripyatautomations/rustyrig-fw
//
// Do not pay money for this, except donations to the project, if you wish to.
// The software is not for sale. It is freely available, always.
//
// Licensed under MIT license, if built without mongoose or GPL if built with.
#include "bridge.sdr.h"
#include <string.h>

// A single driver per isolated rrbridge process. No global device instance.
static const rrp_sdr_driver_t *registered_driver;
static void *pcm16_format_user;
static rrp_sdr_pcm16_format_fn pcm16_format_callback;

void rrp_sdr_host_set_pcm16_format(void *user, rrp_sdr_pcm16_format_fn callback) {
   pcm16_format_user = callback ? user : NULL;
   pcm16_format_callback = callback;
}

void rrp_sdr_host_emit_pcm16_format(const rrp_sdr_host_t *host, const int16_t *samples, size_t frames, unsigned rate, unsigned channels) {
   if (!host || !samples || !frames || (channels != 1 && channels != 2) ||
       rate < 8000 || rate > 48000 || frames > SIZE_MAX / channels) {
      return;
   }
   if (pcm16_format_callback && pcm16_format_user == host->user) {
      pcm16_format_callback(host->user, samples, frames, rate, channels);
   } else if (host->audio_pcm16) {
      if (channels == 1) {
         host->audio_pcm16(host->user, samples, frames, rate);
      } else {
         int16_t mono[1024];
         while (frames) {
            const size_t n = frames < 1024 ? frames : 1024;
            for (size_t i = 0; i < n; i++) {
               mono[i] = (int16_t)(((int32_t)samples[i * 2] + samples[i * 2 + 1]) / 2);
            }
            host->audio_pcm16(host->user, mono, n, rate);
            samples += 2 * n;
            frames -= n;
         }
      }
   }
}

bool rrp_sdr_register(const rrp_sdr_driver_t *driver) {
   if (!driver || driver->abi_version != RRP_SDR_ABI_VERSION || !driver->name || !driver->create || !driver->destroy || !driver->capabilities ||
       !driver->start || !driver->poll || !driver->set_receiver || registered_driver) {
      return false;
   }
   registered_driver = driver;

   return true;
}

void rrp_sdr_unregister(const rrp_sdr_driver_t *driver) {
   if (registered_driver == driver) {
      registered_driver = NULL;
   }
}

const rrp_sdr_driver_t *rrp_sdr_find(const char *name) {
   return registered_driver && name && strcmp(registered_driver->name, name) == 0 ? registered_driver : NULL;
}
