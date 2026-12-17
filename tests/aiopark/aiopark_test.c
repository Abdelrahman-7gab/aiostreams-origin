/* tests/aiopark: when a paused play ends on the server, and when the player closing tells it (src/core/aiopark.h).
   tests/aiopark/run.sh */
#include "core/aiopark.h"
#include <stdio.h>

static int pass, fail;
static void check(const char *what, int got, int want) {
  if (got == want) pass++; else { fail++; printf("FAIL  %s: got %d, want %d\n", what, got, want); }
}

int main(void) {
  /* the TV left paused at 5:05 (the Black Clover S2E04 case) */
  check("paused 9 min: still a play", aioplay_park_due(2, 1000, 1000 + 540), 0);
  check("paused 10 min: ended on the server", aioplay_park_due(2, 1000, 1000 + 600), 1);
  check("paused two hours: ended", aioplay_park_due(2, 1000, 1000 + 7200), 1);
  check("playing: never", aioplay_park_due(1, 1000, 1000 + 7200), 0);
  check("state unknown: never", aioplay_park_due(0, 1000, 1000 + 7200), 0);
  check("no pause time: never", aioplay_park_due(2, 0, 7200), 0);

  check("not parked: the close is told", aioplay_end_reports(0, 0, 305), 1);
  check("parked, closed where it stopped: nothing told", aioplay_end_reports(1, 304.6, 304.6), 0);
  check("parked, a second off: nothing told", aioplay_end_reports(1, 304.6, 305.5), 0);
  check("parked, seeked on: told", aioplay_end_reports(1, 304.6, 400), 1);
  check("parked, seeked back: told", aioplay_end_reports(1, 304.6, 100), 1);
  check("parked, no place known: nothing told", aioplay_end_reports(1, 304.6, -1), 0);

  printf("%d passed, %d failed\n", pass, fail);
  return fail != 0;
}
