/* arrive.c - has the car come home?
 *
 * This opens a garage, so it must never happen by mistake. The Wi-Fi alone cannot tell: an app sees only the car's own
 * modem, and Home Assistant also comes back after a restart or a power cut while the car stands in the garage. So the car must
 *   1. have been AWAY_M away for a while, by several positions (one alone may be a bad one),
 *   2. be back within NEAR_M of home, by a position that is not old,
 *   3. reach Home Assistant at its address at home (home.c), and that soon after 2.
 * Each trip gives one arrival at most. Nothing is kept over a restart: then it needs to be away anew. */
#include "app.h"

static double cosine(double degrees)
{
  double x = degrees * 0.017453292519943295, s = x * x;
  return 1 - s / 2 * (1 - s / 12 * (1 - s / 30 * (1 - s / 56 * (1 - s / 90))));
}

int geo_metres(int lat, int lon, int lat2, int lon2)
{
  double x, y, sq, root;
  int d = lon2 - lon, i;
  if (d > 180000000) d -= 360000000; else if (d < -180000000) d += 360000000;
  x = d * cosine(lat / 1000000.0) * 0.11132; y = (lat2 - lat) * 0.11132;
  sq = x * x + y * y;
  if (sq < 1) return 0;
  for (root = 10000, i = 0; i < 40; i++) root = (root + sq / root) / 2;      /* Newton's square root */
  return (int)root;
}

void arrive_fix(arrival *a, const arrive_times *t, int lat, int lon, u32 now)
{
  u32 gap = now - a->fix_at;
  int before = a->metres;
  a->fix_at = now;
  a->metres = a->known ? geo_metres(a->home_lat, a->home_lon, lat, lon) : -1;
  if (a->metres < 0) return;
  if (a->metres >= AWAY_M) {
    if (!a->far_n || before < AWAY_M || gap > t->fix_ms) { a->far_at = now; a->far_n = 0; }
    if (a->far_n < 1000) a->far_n++;
    if (a->far_n >= 4 && now - a->far_at >= t->away_ms) a->left = 1;
    a->near_at = 0;
  } else {
    a->far_n = 0;
    if (a->metres <= NEAR_M) { if (!a->near_at) a->near_at = now | 1u; }
  }
}

int arrive_due(arrival *a, const arrive_times *t, u32 now)
{
  if (!a->known || !a->left || !a->near_at || a->metres < 0 || a->metres > NEAR_M) return 0;
  if ((int)(now - a->near_at) > (int)t->near_ms) { a->left = 0; return 0; }      /* parked nearby for long: that was no coming home */
  return (int)(now - a->fix_at) <= (int)t->fix_ms;      /* it may be a millisecond ahead */
}
