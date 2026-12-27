/* aawv_host.c - host test feeder: the shim built for the host (AAWV_HOST), its "real" SSL_read handing out the messages of a file
 * (one hex line each: 2-byte id + protobuf), one call per message, with a pause between them.
 *   aawv_host <messages.hex> [pause ms]
 * Build: cc -DAAWV_HOST -DRGD_SOCK_PATH='"<tmp>/carplay_rgd.sock"' -DSHIM_LOG='"<tmp>/aa-hud-shim.log"' -I aa tests/aawv_host.c -lpthread
 */
#include "../aa/en2_aawv_shim.c"
#include <stdlib.h>

static uint8_t g_msg[16384];
static int g_len;
int aawv_test_real_read(SSL *s, void *buf, int num) {
  (void)s;
  if (g_len <= 0 || g_len > num)
    return -1;
  memcpy(buf, g_msg, (size_t)g_len);
  int n = g_len;
  g_len = 0;
  return n;
}
static int hexv(int c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }
int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  int pause = argc > 2 ? atoi(argv[2]) : 300;
  FILE *f = fopen(argv[1], "r");
  if (!f)
    return 2;
  static char line[40000];
  SSL *ssl = (SSL *)(uintptr_t)0x1234;
  uint8_t out[16384];
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#' || line[0] == '\n')
      continue;
    if (!strncmp(line, "sleep ", 6)) {
      usleep((unsigned)atoi(line + 6) * 1000u);
      continue;
    }
    if (!strncmp(line, "end", 3)) {
      SSL_free(ssl);
      continue;
    }
    g_len = 0;
    for (char *p = line; p[0] && p[1] && p[0] != '\n'; p += 2)
      g_msg[g_len++] = (uint8_t)(hexv(p[0]) << 4 | hexv(p[1]));
    SSL_read(ssl, out, sizeof out);
    usleep((unsigned)pause * 1000u);
  }
  fclose(f);
  return 0;
}
