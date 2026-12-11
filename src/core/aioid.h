/* AIOStreams item ids <-> the Stremio ids the app keeps everywhere (library, Continue Watching, caches).
   A packed id (server packages/core/src/jellyfin/ids.ts tryPack: 16 bytes as 32 hex; [0]=a1, [1]=kind<<4|idtype,
   [2]=media type, [3..8] the number, [9..10] season, [11..12] episode) of an IMDb movie or series in its usual media
   type reads as "tt123" / "tt123:1:2"; any other id as "jf" + the id itself. Both ways are pure: no table. */
#ifndef AIOID_H
#define AIOID_H
#include <stddef.h>
void aioid_to_stremio(const char *jf, char *out, size_t cap);            /* "" for NULL */
/* type: the Stremio type asked with ("movie", "series"); a "tt" id without ":s:e" packs as that kind */
int  aioid_to_jf(const char *type, const char *sid, char *out, size_t cap); /* 0 when it is no id of ours */
#endif
