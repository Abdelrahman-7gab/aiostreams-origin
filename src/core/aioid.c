/* See aioid.h. */
#include "core/aioid.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { K_MOVIE = 1, K_SERIES = 2, K_EPISODE = 4, ID_IMDB = 1, MT_MOVIE = 1, MT_SERIES = 2 };
static int hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

void aioid_to_stremio(const char *jf, char *out, size_t cap) {
  if (!cap) return; out[0] = 0; if (!jf) return;
  unsigned char b[16]; int ok = strlen(jf) == 32;
  for (int i = 0; ok && i < 16; i++) { int h = hexval(jf[2 * i]), l = hexval(jf[2 * i + 1]); ok = h >= 0 && l >= 0; b[i] = (unsigned char)(h << 4 | l); }
  if (ok && b[0] == 0xa1 && (b[1] & 15) == ID_IMDB) {
    int kind = b[1] >> 4, mt = b[2]; unsigned long long num = 0; for (int i = 3; i < 9; i++) num = num << 8 | b[i];
    unsigned se = (unsigned)b[9] << 8 | b[10], ep = (unsigned)b[11] << 8 | b[12];
    if (kind == K_MOVIE && mt == MT_MOVIE) { snprintf(out, cap, "tt%07llu", num); return; }
    if (kind == K_SERIES && mt == MT_SERIES) { snprintf(out, cap, "tt%07llu", num); return; }
    if (kind == K_EPISODE && mt == MT_SERIES && se != 0xffff && ep != 0xffff) { snprintf(out, cap, "tt%07llu:%u:%u", num, se, ep); return; }
  }
  snprintf(out, cap, "jf%s", jf); /* anything else (anime, TMDB, hashed, a stock server's GUIDs): itself */
}

int aioid_to_jf(const char *type, const char *sid, char *out, size_t cap) {
  if (!cap) return 0; out[0] = 0; if (!sid) return 0;
  if (!strncmp(sid, "jf", 2) && sid[2]) { snprintf(out, cap, "%s", sid + 2); return 1; }
  if (sid[0] != 't' || sid[1] != 't') return 0;
  char *e; unsigned long long num = strtoull(sid + 2, &e, 10); if (e == sid + 2) return 0;
  char back[24]; snprintf(back, sizeof back, "tt%07llu", num); if (strncmp(back, sid, (size_t)(e - sid)) || (size_t)(e - sid) != strlen(back)) return 0; /* (as tryPack: only an id that reads back the same) */
  int kind = type && !strcmp(type, "movie") ? K_MOVIE : K_SERIES, mt = kind == K_MOVIE ? MT_MOVIE : MT_SERIES; unsigned se = 0xffff, ep = 0xffff;
  if (*e == ':') { char *e2; se = (unsigned)strtoul(e + 1, &e2, 10); if (*e2 != ':') return 0; ep = (unsigned)strtoul(e2 + 1, &e, 10); if (*e || se >= 0xffff || ep >= 0xffff) return 0; kind = K_EPISODE; mt = MT_SERIES; }
  else if (*e) return 0;
  unsigned char b[16] = { 0xa1, (unsigned char)(kind << 4 | ID_IMDB), (unsigned char)mt };
  for (int i = 8; i >= 3; i--) { b[i] = (unsigned char)(num & 255); num >>= 8; }
  b[9] = (unsigned char)(se >> 8); b[10] = (unsigned char)se; b[11] = (unsigned char)(ep >> 8); b[12] = (unsigned char)ep;
  if (cap < 33) return 0; for (int i = 0; i < 16; i++) snprintf(out + 2 * i, 3, "%02x", b[i]); return 1;
}
