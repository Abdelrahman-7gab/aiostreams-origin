/* The id mapping's round trip. Run: tests/aioid/run.sh */
#include "core/aioid.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void trip(const char *type, const char *sid) { char jf[64], back[64]; assert(aioid_to_jf(type, sid, jf, sizeof jf)); aioid_to_stremio(jf, back, sizeof back); if (strcmp(back, sid)) { printf("FAIL %s -> %s -> %s\n", sid, jf, back); assert(0); } }
int main(void) {
  char o[80];
  /* tt0111161 as a movie: a1 11 01 | 00 00 00 01 b3 a1 | ff ff | ff ff | 00 00 00 (ids.ts tryPack) */
  aioid_to_jf("movie", "tt0111161", o, sizeof o); assert(!strcmp(o, "a1110100000001b239ffffffff000000"));
  aioid_to_stremio("a1110100000001b239ffffffff000000", o, sizeof o); assert(!strcmp(o, "tt0111161"));
  trip("movie", "tt0111161"); trip("series", "tt0903747"); trip("series", "tt0903747:1:2"); trip("series", "tt12345678:10:100"); trip("movie", "jfm01"); trip("series", "jfs01e101");
  /* an anime (media type 3) or a TMDB-packed id stays itself */
  aioid_to_stremio("a1210300000001b3a1ffffffff000000", o, sizeof o); assert(!strcmp(o, "jfa1210300000001b3a1ffffffff000000"));
  aioid_to_stremio("a1120100000001b3a1ffffffff000000", o, sizeof o); assert(!strncmp(o, "jf", 2));
  assert(!aioid_to_jf("movie", "tt00123", o, sizeof o)); assert(!aioid_to_jf("movie", "kitsu:1", o, sizeof o)); assert(!aioid_to_jf("movie", "tmdb:5", o, sizeof o));
  puts("aioid: ok"); return 0;
}
