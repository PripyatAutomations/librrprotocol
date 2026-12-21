#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <librrprotocol/codecneg.h>

time_t now;

int main(void) {
   assert(codec_is_test_variant("opuT"));
   assert(codec_is_test_variant("opuP"));
   assert(!codec_is_test_variant("opus"));

   char *normal = codec_filter_test_mode("pc16 pc1T g722 g72T opus opuT pc1P", false);
   assert(normal);
   assert(strcmp(normal, "pc16 g722 opus") == 0);
   free(normal);

   char *testing = codec_filter_test_mode("pc16 pc1T g722 g72T pc1P", true);
   assert(testing);
   assert(strcmp(testing, "pc16 pc1T g722 g72T pc1P g72P") == 0);
   free(testing);

   char *pink = codec_filter_test_mode("opus opuT", true);
   assert(pink);
   assert(strcmp(pink, "opus opuT opuP") == 0);
   free(pink);

   rr_audio_codec_format_t fmt = {0};
   assert(rr_audio_codec_format("opus", &fmt));
   assert(fmt.pcm_rate_hz == 16000 && fmt.pcm_channels == 1 &&
          fmt.target_bitrate_bps == 24000);
   assert(rr_audio_codec_format("oggv", &fmt));
   assert(fmt.pcm_rate_hz == 16000 && fmt.pcm_channels == 1 &&
          fmt.target_bitrate_bps == 80000);
   assert(rr_audio_codec_format("flac", &fmt));
   assert(fmt.pcm_rate_hz == 16000 && fmt.pcm_channels == 1 &&
          fmt.target_bitrate_bps == 768000);
   assert(!rr_audio_codec_is_hq("oggv"));
   assert(!rr_audio_codec_is_hq("flac"));
   assert(rr_audio_codec_format("op48", &fmt));
   assert(fmt.pcm_rate_hz == 48000 && fmt.pcm_channels == 1 &&
          fmt.target_bitrate_bps == 64000);
   assert(rr_audio_codec_format("ops2", &fmt));
   assert(fmt.pcm_rate_hz == 48000 && fmt.pcm_channels == 2 &&
          fmt.target_bitrate_bps == 128000);
   assert(rr_audio_codec_is_hq("op48"));
   assert(rr_audio_codec_is_hq("ops2"));
   assert(!rr_audio_codec_is_hq("opus"));
   assert(!rr_audio_codec_format("zzzz", &fmt));
   assert(!rr_audio_codec_format("", &fmt));
   assert(!rr_audio_codec_format("op4", &fmt));
   assert(!rr_audio_codec_is_hq("op4"));
   puts("PASS: test-mode codec filtering");

   return 0;
}
