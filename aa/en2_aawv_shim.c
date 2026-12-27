/* en2_aawv_shim.c - EntryNav2 Android Auto HUD Wide View (MINI custom).
 *
 * LD_PRELOAD into entry-aad (Jiraiya43/EntryNav2-Android-Auto, unmodified; the installer's wrapper in /opt/aa/entry-aad execs
 * entry-aad.orig with it). entry-aad decrypts each Android Auto frame with OpenSSL's SSL_read; we read the plaintext it got (never
 * change it), keep the navigation channel's guidance (aa_nav.h: maneuver, distance, road, lanes, the step after, remaining distance,
 * arrival time) and hand it to our own copy of the EntryNav2 Wide View renderer (mini_hud_aa: the same build as the "EntryNav2 CarPlay
 * HUD" Wide View, its own settings /var/local/data/aahud and RAM files /tmp/aahud, its own service en2-aa-hud) the way cerary's
 * carplay-shim hands CarPlay's to the CarPlay one: iAP2 route guidance messages to /tmp/aahud/carplay_rgd.sock
 *   0x5201 RouteGuidanceUpdate, 0x5202 RouteGuidanceManeuverUpdate, 0x5204 LaneGuidanceInformation
 * so the same decoder (rghook.c) and the same Wide View picture draw Android Auto's directions.
 *
 * No channel number reaches SSL_read: a message is taken as navigation by its id and shape (as the NBT AA HUD Wide View does):
 *   0x8003 NavigationStatus {1 status 1..3}, at most 6 bytes (the media status 0x8003 starts with a string);
 *   0x8006 NavigationState / 0x8007 NavigationCurrentPosition: field 1 is a message.
 * The cluster arrows of entry-aad (kombi) are not used: they are off (kombi-off) and need not be on.
 *
 * Off for a while: /var/local/data/AA/aa-hud-off (the wrapper then starts entry-aad without us). Log: /tmp/aa-hud-shim.log.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define AA_MEM_DECLS /* string.h has them */
#include "aa_to_rg.h" /* -> aa_nav.h */

#ifndef RGD_SOCK_PATH
#define RGD_SOCK_PATH "/tmp/aahud/carplay_rgd.sock" /* our own renderer's (mini_hud_aa), not CarPlay's */
#endif
#ifndef SHIM_LOG
#define SHIM_LOG "/tmp/aa-hud-shim.log"
#endif
#ifndef OFF_FLAG
#define OFF_FLAG "/var/local/data/AA/aa-hud-off"
#endif
#define LOG_CAP 131072

typedef struct ssl_st SSL;
typedef struct ssl_ctx_st SSL_CTX;

static pthread_mutex_t g_lk = PTHREAD_MUTEX_INITIALIZER;
static int g_active = -1; /* -1 not decided, 0 pass-through, 1 in entry-aad (decide(), once) */
static int g_fd = -1;
static aa_nav_t g_nav;
static SSL *g_ssl;
static unsigned g_sent, g_navmsgs;
static int g_route_on; /* a route was sent: a stop is owed when it ends */

/* ---- log ---------------------------------------------------------------------------------------------------------------------- */
static void shim_log(const char *fmt, ...) {
  FILE *f = fopen(SHIM_LOG, "a");
  if (!f)
    return;
  if (ftell(f) > LOG_CAP) { /* keep it small: start over */
    fclose(f);
    f = fopen(SHIM_LOG, "w");
    if (!f)
      return;
  }
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  fprintf(f, "[%ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(f, fmt, ap);
  va_end(ap);
  fputc('\n', f);
  fclose(f);
}

/* entry-aad only (the wrapper execs entry-aad.orig: comm "entry-aad.orig"), never what it spawns */
static int in_entry_aad(void) {
#ifdef AAWV_HOST
  return 1;
#endif
  char comm[64] = {0};
  FILE *f = fopen("/proc/self/comm", "r");
  if (!f)
    return 0;
  if (!fgets(comm, sizeof comm, f)) {
    fclose(f);
    return 0;
  }
  fclose(f);
  return strncmp(comm, "entry-aad", 9) == 0;
}
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static void decide(void) { /* once, whichever thread reads first (entry-aad reads on more than one) */
  g_active = in_entry_aad() && access(OFF_FLAG, F_OK) != 0;
  if (g_active) {
    memset(&g_nav, 0, sizeof g_nav);
    g_nav.active = -1;
    shim_log("aa-hud-shim active (pid %ld): Android Auto guidance -> Wide View (%s)", (long)getpid(), RGD_SOCK_PATH);
  }
}
static int active(void) {
  pthread_once(&g_once, decide);
  return g_active;
}

/* ---- iAP2 messages: 40 40 | length(be16, the whole datagram) | message id(be16) | params: length(be16, +4) id(be16) value -------- */
typedef struct {
  uint8_t b[1400];
  size_t n;
} Msg;
static void be16(uint8_t *p, unsigned v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void m_begin(Msg *m, unsigned id) {
  m->b[0] = m->b[1] = 0x40;
  be16(m->b + 2, 0);
  be16(m->b + 4, id);
  m->n = 6;
}
static void m_raw(Msg *m, unsigned id, const void *v, size_t n) {
  if (m->n + 4 + n > sizeof m->b)
    return;
  be16(m->b + m->n, (unsigned)(n + 4));
  be16(m->b + m->n + 2, id);
  if (n)
    memcpy(m->b + m->n + 4, v, n);
  m->n += 4 + n;
}
static void m_u8(Msg *m, unsigned id, unsigned v) { uint8_t x = (uint8_t)v; m_raw(m, id, &x, 1); }
static void m_u16(Msg *m, unsigned id, unsigned v) { uint8_t x[2]; be16(x, v); m_raw(m, id, x, 2); }
static void m_u32(Msg *m, unsigned id, uint32_t v) {
  uint8_t x[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  m_raw(m, id, x, 4);
}
static void m_str(Msg *m, unsigned id, const char *s) { m_raw(m, id, s, strlen(s) + 1); } /* iAP2 strings end in NUL */
static void m_send(Msg *m) {
  be16(m->b + 2, (unsigned)m->n);
  if (g_fd < 0) {
    g_fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (g_fd < 0)
      return;
  }
  struct sockaddr_un a;
  memset(&a, 0, sizeof a);
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof a.sun_path, "%s", RGD_SOCK_PATH);
  if (sendto(g_fd, m->b, m->n, MSG_DONTWAIT, (struct sockaddr *)&a, sizeof a) >= 0)
    g_sent++;
}

/* "1.2 km" / "300 m": the display value and unit the phone sends; the metres formatted when it sends none */
static void dist_text(char *o, size_t cap, const char *txt, int unit, int metres) {
  if (txt[0] && aa_unit_label(unit)[0])
    snprintf(o, cap, "%s %s", txt, aa_unit_label(unit));
  else if (metres < 1000)
    snprintf(o, cap, "%d m", metres);
  else
    snprintf(o, cap, "%d.%d km", metres / 1000, (metres % 1000) / 100);
}

/* one maneuver: index, type (iAP2), road after it, step length, driving side, exit angle */
static void send_maneuver(unsigned idx, int type, int exit_number, int exit_angle, const char *road, int metres) {
  Msg m;
  m_begin(&m, 0x5202);
  m_u16(&m, 1, idx);
  m_u8(&m, 3, aa_rg_type(type, exit_number, exit_angle));
  m_str(&m, 4, road);
  m_u32(&m, 5, (uint32_t)(metres > 0 ? metres : 0));
  m_u8(&m, 8, aa_rg_side(type));
  m_u16(&m, 11, (unsigned)(uint16_t)(int16_t)aa_rg_angle(type, exit_angle));
  m_send(&m);
}

/* the lanes of the current maneuver (index 0): position, status (2 preferred / 0), angles, the highlighted angle (1000 none) */
static void send_lanes(const aa_nav_t *o) {
  Msg m;
  m_begin(&m, 0x5204);
  m_u16(&m, 1, 0);
  for (int i = 0; i < o->n_lanes; i++) {
    uint8_t g[64];
    size_t k = 0;
    int pref = 0, hl = 1000;
    uint8_t ang[2 * AA_MAX_DIRS];
    size_t na = 0;
    for (int j = 0; j < o->lane[i].n && j < 4; j++) {
      int a = aa_lane_angle(o->lane[i].dir[j].shape);
      be16(ang + na, (unsigned)(uint16_t)(int16_t)a);
      na += 2;
      if (o->lane[i].dir[j].highlighted) {
        pref = 1;
        hl = a;
      }
    }
    be16(g + k, 6); be16(g + k + 2, 0); be16(g + k + 4, (unsigned)i); k += 6;          /* position */
    be16(g + k, 5); be16(g + k + 2, 1); g[k + 4] = (uint8_t)(pref ? 2 : 0); k += 5;  /* status */
    be16(g + k, (unsigned)(4 + na)); be16(g + k + 2, 2); memcpy(g + k + 4, ang, na); k += 4 + na; /* angles */
    be16(g + k, 6); be16(g + k + 2, 3); be16(g + k + 4, (unsigned)(uint16_t)(int16_t)hl); k += 6; /* highlight */
    m_raw(&m, 2, g, k);
  }
  m_send(&m);
}

/* the whole guidance as CarPlay's would come (under g_lk) */
static void send_all(const aa_nav_t *o) {
  /* a route: guiding (or not told yet) and a maneuver known; the phone's status 2 (inactive) ends it even from a fresh start */
  int route = (o->active == 1 || o->active == 3 || o->active < 0) && o->have_maneuver;
  if (!route) {
    if (g_route_on || o->active == 2) {
      Msg u;
      m_begin(&u, 0x5201);
      m_u8(&u, 1, 0); /* NoRouteSet */
      m_send(&u);
      if (g_route_on)
        shim_log("route ended (status %d)", o->active);
      g_route_on = 0;
    }
    return;
  }
  if (o->have_maneuver) {
    send_maneuver(0, o->maneuver_type, o->exit_number, o->exit_angle, o->have_road_next ? o->road_next : "",
                  o->have_dist ? o->dist_m : 0);
    if (o->have_next)
      send_maneuver(1, o->next_type, o->next_exit_number, o->next_exit_angle, o->road_next2, 0);
    if (o->n_lanes > 0)
      send_lanes(o);
  }
  Msg u;
  char ds[32], rs[32];
  m_begin(&u, 0x5201);
  m_u8(&u, 1, o->active == 3 ? 5 : 1); /* RouteSet / Rerouting */
  m_u8(&u, 2, 0);                      /* ManeuverState: continue */
  m_str(&u, 3, o->have_road_cur ? o->road_cur : "");
  if (o->eta_text[0])
    m_str(&u, 6, o->eta_text); /* "15:07" (the MINI patch chain's eta_string) */
  if (o->have_rem) {
    m_u32(&u, 7, (uint32_t)o->rem_m);
    dist_text(rs, sizeof rs, o->rem_text, o->rem_unit, o->rem_m);
    m_str(&u, 8, rs);
    m_u8(&u, 9, (unsigned)aa_unit_to_iap2(o->rem_unit));
  }
  if (o->have_dist) {
    m_u32(&u, 10, (uint32_t)o->dist_m);
    dist_text(ds, sizeof ds, o->dist_text, o->dist_unit, o->dist_m);
    m_str(&u, 11, ds);
    m_u8(&u, 12, (unsigned)aa_unit_to_iap2(o->dist_unit));
  }
  if (o->have_maneuver) {
    uint8_t cur[4];
    be16(cur, 0);
    be16(cur + 2, 1);
    m_raw(&u, 13, cur, o->have_next ? 4 : 2); /* ManeuverCurrentList: [0] or [0, 1] */
  }
  m_u16(&u, 16, 0);                        /* LaneGuidanceIndex */
  m_u8(&u, 18, o->n_lanes > 0 ? 1 : 0);    /* LaneGuidanceShowing */
  m_str(&u, 19, "Android Auto");           /* SourceName */
  m_send(&u);
  if (!g_route_on)
    shim_log("route on: maneuver %d (iAP2 %u), %d m, road \"%s\"", o->maneuver_type,
             aa_rg_type(o->maneuver_type, o->exit_number, o->exit_angle), o->have_dist ? o->dist_m : -1,
             o->have_road_next ? o->road_next : "");
  g_route_on = 1;
}

/* ---- navigation by id and shape ----------------------------------------------------------------------------------------------- */
static int nav_looks(unsigned id, const uint8_t *b, size_t n) {
  if (id == 0x8003) {
    uint64_t s;
    return n <= 6 && n >= 2 && b[0] == 0x08 && aa_scan(b, n, 1, 0, 0, 0, &s) && s >= 1 && s <= 3;
  }
  if (id == 0x8006 || id == 0x8007) {
    const uint8_t *sp;
    size_t sl;
    return n < 16384 && aa_scan(b, n, 1, 2, &sp, &sl, 0);
  }
  return 0;
}

/* ---- hooks: the real function first, its result untouched -------------------------------------------------------------------- */
typedef int (*ssl_read_fn)(SSL *, void *, int);
typedef void (*ssl_free_fn)(SSL *);
static ssl_read_fn real_read;
static ssl_free_fn real_free;

#ifdef AAWV_HOST /* the host test: its own "real" OpenSSL, and every process counts as entry-aad */
extern int aawv_test_real_read(SSL *, void *, int);
#define REAL_READ() ((ssl_read_fn)aawv_test_real_read)
#define REAL_FREE() ((ssl_free_fn)0)
#else
#define REAL_READ() ((ssl_read_fn)dlsym(RTLD_NEXT, "SSL_read"))
#define REAL_FREE() ((ssl_free_fn)dlsym(RTLD_NEXT, "SSL_free"))
#endif

int SSL_read(SSL *ssl, void *buf, int num) {
  if (!real_read)
    real_read = REAL_READ();
  int ret = real_read ? real_read(ssl, buf, num) : -1;
  if (ret > 2 && buf && active()) {
    const uint8_t *p = (const uint8_t *)buf;
    unsigned id = (unsigned)(p[0] << 8 | p[1]);
    if (nav_looks(id, p + 2, (size_t)ret - 2)) {
      pthread_mutex_lock(&g_lk);
      if (g_ssl != ssl) { /* a new session: the old route forgotten */
        memset(&g_nav, 0, sizeof g_nav);
        g_nav.active = -1;
        g_ssl = ssl;
      }
      aa_nav_feed(&g_nav, (uint16_t)id, p + 2, (size_t)ret - 2);
      if ((g_navmsgs++ % 200) == 0)
        shim_log("navigation message 0x%04X (%d bytes): %u so far, %u sent to Wide View", id, ret - 2, g_navmsgs, g_sent);
      send_all(&g_nav);
      pthread_mutex_unlock(&g_lk);
    }
  }
  return ret;
}

void SSL_free(SSL *ssl) {
  if (!real_free)
    real_free = REAL_FREE();
  if (ssl && g_active == 1) {
    pthread_mutex_lock(&g_lk);
    if (ssl == g_ssl) { /* the session is over (phone out, AA stopped): the route down, the HUD free */
      memset(&g_nav, 0, sizeof g_nav);
      g_nav.active = 2;
      send_all(&g_nav);
      g_nav.active = -1;
      g_ssl = 0;
      shim_log("Android Auto session ended");
    }
    pthread_mutex_unlock(&g_lk);
  }
  if (real_free)
    real_free(ssl);
}
