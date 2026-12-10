#include <librrprotocol/bridge.ipc.h>
#include <librrprotocol/bridge.media.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void media_frames(void) {
   int fd[2];
   assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, fd));
   int16_t pcm[RRP_BRIDGE_MEDIA_SAMPLES] = {-32768, 32767, -1, 0};
   struct rrp_bridge_pcm decoded;
   assert(rrp_bridge_media_send(fd[0], pcm, 4, 12000) == 1);
   assert(rrp_bridge_media_recv(fd[1], &decoded) == 1);
   assert(decoded.rate == 12000 && decoded.count == 4 && !memcmp(decoded.samples, pcm, 8));
   assert(rrp_bridge_media_recv(fd[1], &decoded) == 0);
   struct rrp_bridge_pcm_format native;
   assert(rrp_bridge_media_send(fd[0], pcm, 4, 12000) == 1);
   assert(rrp_bridge_media_recv_format(fd[1], &native) == 1);
   assert(native.rate == 12000 && native.channels == 1 && native.count == 4);
   assert(!memcmp(native.samples, pcm, 8));
   assert(rrp_bridge_media_send_format(fd[0], pcm, 2, 48000, 2) == 1);
   assert(rrp_bridge_media_recv_format(fd[1], &native) == 1);
   assert(native.rate == 48000 && native.channels == 2 && native.count == 2);
   assert(!memcmp(native.samples, pcm, 8));
   assert(rrp_bridge_media_send_format(fd[0], pcm, 2, 48000, 2) == 1);
   assert(rrp_bridge_media_recv(fd[1], &decoded) == 1);
   assert(decoded.rate == 48000 && decoded.count == 2 && decoded.samples[0] == 0 && decoded.samples[1] == 0);
   assert(rrp_bridge_media_send_format(fd[0], pcm, 1025, 48000, 2) == -1);
   assert(rrp_bridge_media_send_format(fd[0], pcm, 2, 48000, 3) == -1);
   const unsigned char partial_stereo[] = {'R','R','B','A',2,1,2,0,0,0,187,128,1,0};
   assert(send(fd[0], partial_stereo, sizeof(partial_stereo), 0) == sizeof(partial_stereo));
   assert(rrp_bridge_media_recv_format(fd[1], &native) == -1);
   assert(rrp_bridge_media_send(fd[0], pcm, 4, 0) == -1);
   assert(rrp_bridge_media_send(fd[0], pcm, RRP_BRIDGE_MEDIA_SAMPLES + 1, 12000) == -1);
   assert(send(fd[0], "bad", 3, 0) == 3);
   assert(rrp_bridge_media_recv(fd[1], &decoded) == -1);
   int sent = 0;
   while (sent < 512 && rrp_bridge_media_send(fd[0], pcm, RRP_BRIDGE_MEDIA_SAMPLES, 12000) == 1) {
      sent++;
   }
   assert(sent && sent < 512); // Full audio queues drop complete records without blocking.
   close(fd[0]);
   close(fd[1]);
}

int main(void) {
   media_frames();
   int fd[2];
   assert(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, fd));
   rrp_bridge_ipc_message_t m, got;
   rrp_bridge_ipc_init(&m, RRP_BRIDGE_IPC_HELLO);
   snprintf(m.name, sizeof(m.name), "east");
   snprintf(m.driver, sizeof(m.driver), "mock");
   assert(rrp_bridge_ipc_recv(fd[1], &got) == 0);
   assert(rrp_bridge_ipc_send(fd[0], &m));
   assert(rrp_bridge_ipc_recv(fd[1], &got) == 1);
   assert(!memcmp(&got, &m, sizeof(m)));
   m.type = RRP_BRIDGE_IPC_CAPABILITIES;
   m.flags = RRP_BRIDGE_RX;
   m.rx_min_hz = 100000;
   m.rx_max_hz = 30000000;
   strcpy(m.rx_modes, "USB AM CW");
   assert(rrp_bridge_ipc_valid(&m));
   assert(rrp_bridge_mode_valid(m.rx_modes, "USB"));
   assert(!rrp_bridge_mode_valid(m.rx_modes, "US"));
   assert(!rrp_bridge_mode_valid(m.rx_modes, "USB AM"));
   m.rx_min_hz = 30000001;
   assert(!rrp_bridge_ipc_send(fd[0], &m));
   m.rx_min_hz = 100000;
   m.flags |= 128;
   assert(!rrp_bridge_ipc_valid(&m));
   m.flags = RRP_BRIDGE_TX_AUDIO;
   assert(!rrp_bridge_ipc_valid(&m));
   m.flags = RRP_BRIDGE_RX;
   memset(m.name, 'x', sizeof(m.name));
   assert(!rrp_bridge_ipc_valid(&m));
   strcpy(m.name, "east");
   /* Kiwi startup sends namespaced metadata before becoming online.
    * Rejecting its connection.progress key made send_message fail and
    * immediately shut down the otherwise healthy bridge subprocess. */
   rrp_bridge_ipc_init(&m, RRP_BRIDGE_IPC_METADATA);
   strcpy(m.name, "east");
   strcpy(m.driver, "kiwi");
   strcpy(m.metadata_key, "connection.progress");
   strcpy(m.metadata_value, "Connecting to Kiwi receiver (attempt 1 of 3)");
   assert(rrp_bridge_ipc_send(fd[0], &m));
   assert(rrp_bridge_ipc_recv(fd[1], &got) == 1);
   assert(!strcmp(got.metadata_key, "connection.progress"));
   strcpy(m.metadata_key, "traffic.rx");
   assert(rrp_bridge_ipc_valid(&m));
   strcpy(m.metadata_key, "_rr_stats");
   assert(rrp_bridge_ipc_valid(&m));
   for (const char *const *bad = (const char *const[]){".progress", "connection.", "connection..progress", "connection/progress", NULL};
        *bad; bad++) {
      strcpy(m.metadata_key, *bad);
      assert(!rrp_bridge_ipc_valid(&m));
   }
   strcpy(m.metadata_key, "connection.progress");
   m.type = RRP_BRIDGE_IPC_CONTROL;
   assert(!rrp_bridge_ipc_valid(&m)); /* Control names remain plain tokens. */
   rrp_bridge_ipc_init(&m, RRP_BRIDGE_IPC_SET);
   strcpy(m.name, "east");
   strcpy(m.driver, "mock");
   assert(!rrp_bridge_ipc_valid(&m));
   m.request = 1;
   strcpy(m.mode, "USB");
   assert(rrp_bridge_ipc_valid(&m));
   m.version++;
   assert(send(fd[0], &m, sizeof(m), 0) == sizeof(m));
   assert(rrp_bridge_ipc_recv(fd[1], &got) == -1);
   m.version--;
   char oversize[RRP_BRIDGE_IPC_MAX + 1] = {0};
   memcpy(oversize, &m, sizeof(m));
   assert(send(fd[0], oversize, sizeof(oversize), 0) == sizeof(oversize));
   assert(rrp_bridge_ipc_recv(fd[1], &got) == -1);
   assert(send(fd[0], &m, 8, 0) == 8);
   assert(rrp_bridge_ipc_recv(fd[1], &got) == -1);
   assert(rrp_bridge_ipc_send(fd[0], &m));
   assert(rrp_bridge_ipc_recv(fd[1], &got) == 1);
   close(fd[0]);
   assert(rrp_bridge_ipc_recv(fd[1], &got) == -1);
   close(fd[1]);
   puts("PASS: bridge IPC records, bounds, truncation, versions and validation");

   return 0;
}
