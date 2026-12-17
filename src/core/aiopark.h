/* A play left paused (the TV asleep, the app behind another one, the viewer gone) is ended on the server after
   AIOPLAY_PARK_S: one stop at its place, then nothing until it plays again, which starts a new play. Without it the
   server took the paused player's reports as someone still watching: every report wrote its place back, so marking
   the episode watched, or taking it out of Continue Watching, came back as long as the player stayed open. The
   player closed later tells the server nothing more unless its place moved, or that close would undo it the same
   way. Pure decisions, tested in tests/aiopark. */
#ifndef SB_AIOPARK_H
#define SB_AIOPARK_H
#define AIOPLAY_PARK_S 600.0  /* ten minutes paused */
#define AIOPLAY_MOVED_S 2.0   /* a place that moved this much while parked is worth telling */

/* state: 1 playing, 2 paused (0 unknown); pausedAt: when it paused (0 not paused); now: the same clock */
static inline int aioplay_park_due(int state, double pausedAt, double now) {
  return state == 2 && pausedAt > 0 && now - pausedAt >= AIOPLAY_PARK_S;
}
/* the player closing: does the server hear of it? (parked: only if the place moved since the stop) */
static inline int aioplay_end_reports(int parked, double parkedPos, double pos) {
  if (!parked) return 1;
  double d = pos - parkedPos; if (d < 0) d = -d;
  return pos >= 0 && d >= AIOPLAY_MOVED_S;
}
#endif
