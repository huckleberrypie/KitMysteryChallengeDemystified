/* Replays tests/tank_original.txt through src/phys.c. The file was traced from
   the original ARM code (FUN_0207c5a8) in an emulator. The original rounds to
   1/4096 in every step and the port does not. step:  every tick starts from the
   original's state, so nothing adds up. Allowed: 0.004 units, the same heading
   and the same clip. One tick per scenario may fall on the other side of a
   threshold. drift: the port runs on its own for the whole scenario; for
   information. 30 Hz: the version that the game uses, on its own. Allowed: 3 %
   of the distance plus 0.2 units. */
#include "../src/game.h"
#include <stdarg.h>

void wf_log(const char *f, ...) {
  va_list a;
  va_start(a, f);
  vprintf(f, a);
  va_end(a);
  puts("");
}

static struct {
  v3 n;
  float d;
} pl[8];
static int npl;
static bool ray(void *ud, v3 o, v3 d, float max, float *t, v3 *n) {
  bool hit = false;
  (void)ud;
  for (int i = 0; i < npl; i++) {
    float dn = dot(pl[i].n, d), k;
    if (dn >= -1e-6f) continue;
    k = (pl[i].d - dot(pl[i].n, o)) / dn;
    if (k >= 0 && k < max) {
      max = *t = k;
      *n = pl[i].n;
      hit = true;
    }
  }
  return hit;
}
static const TankParams KIT = {0.02783203125f, 0.059814453125f, 0.119873046875f,
                               -0.059814453125f, 2867 / 4096.f};
int main(int argc, char **argv) {
  FILE *f = fopen(argc > 1 ? argv[1] : "tests/tank_original.txt", "r");
  char l[256], name[32] = "", k[8];
  int bad = 0;
  if (!f) {
    puts("trace not found");
    return 2;
  }
  Tank t, h, s;
  m34 m = m_id(), g = m_id(), q1 = m_id();
  float ds = 0, dp = 0, dy = 0, dh = 0, walked = 0;
  v3 last = {0, 0, 0};
  int n = 0, off = 0, wrong = 0, first = -1;
  bool any = false, only15 = false;
  for (bool more = true; more;) {
    more = fgets(l, sizeof l, f) != NULL;
    if (!more || !strncmp(l, "scenario", 8)) {
      if (any) {
        bool ok = off <= 1 && (only15 || dh < 0.2f + 0.03f * walked);
        bad += !ok;
        printf(
            "%-8s %3d ticks, %4.1f units:  step within %.4f, %d off;  drift %.3f units, %.3f turns, %d clips;  30 Hz within %.3f%s  %s\n",
            name, n, walked, ds, off, dp, dy, wrong, dh,
            only15 ? " (not compared)" : "", ok ? "ok" : "FAIL");
        if (!ok) printf("         first off at tick %d\n", first);
      }
      if (more) sscanf(l, "scenario %31s", name);
      npl = n = off = wrong = 0;
      ds = dp = dy = dh = walked = 0;
      first = -1;
      any = true;
      only15 = false;
      continue;
    }
    float a[8];
    int tick, clip;
    if (l[0] == '#') continue;
    /* against a steep wall the original alternates between sliding and stopping
     */
    if (!strncmp(l, "only15", 6)) {
      only15 = true;
      continue;
    }
    if (sscanf(l, "plane %f %f %f %f", a, a + 1, a + 2, a + 3) == 4) {
      pl[npl].n = V3(a[0], a[1], a[2]);
      pl[npl++].d = a[3];
      continue;
    }
    if (sscanf(l, "start %f %f %f", a, a + 1, a + 2) == 3) {
      m = m_id();
      m.t = V3(a[0], a[1], a[2]);
      g = m;
      tank_init(&t, &m);
      tank_init(&h, &g);
      s = t;
      q1 = m;
      last = m.t;
      continue;
    }
    if (sscanf(l, "%d %7s %f %f %f %f %f %f %f %d", &tick, k, a, a + 1, a + 2,
               a + 3, a + 4, a + 5, a + 6, &clip) != 10)
      continue;
    TankInput in = {0};
    in.up = strchr(k, 'U');
    in.down = strchr(k, 'D');
    in.left = strchr(k, 'L');
    in.right = !strcmp(k, "R");
    in.run = in.up && strchr(k, 'R');
    TankAnim an = tank_tick(&t, &m, &KIT, &in, 1, ray, NULL);
    for (int i = 0; i < 2; i++) tank_tick(&h, &g, &KIT, &in, 0.5f, ray, NULL);
    TankAnim as = tank_tick(&s, &q1, &KIT, &in, 1, ray, NULL);
    static const int id[] = {[TA_STAND] = 1,
                             [TA_WALK] = 2,
                             [TA_RUN] = 3,
                             [TA_TURN] = 4,
                             [TA_REVERSE] = 0};
    float e = len(sub(m.t, V3(a[0], a[1], a[2]))), y = fabsf(t.yaw + a[3]),
          q = len(sub(g.t, V3(a[0], a[1], a[2])));
    if (e > dp) dp = e;
    v3 at = V3(a[0], a[1], a[2]);
    walked += len(sub(at, last));
    last = at;
    if (y > dy) dy = y;
    if (q > dh) dh = q;
    if ((e > 0.03f || y > 0.003f) && first < 0) first = tick;
    if (id[an] != clip) {
      wrong++;
      if (argc > 2)
        printf("   tick %d %s: clip %d, original %d\n", tick, k, id[an], clip);
    }
    if (argc > 2 && !strcmp(argv[2], name))
      printf(
          "%d %s  %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f\n",
          tick, k, m.t.x, m.t.y, m.t.z, t.yaw, a[0], a[1], a[2], -a[3], g.t.x,
          g.t.y, g.t.z, h.yaw);
    float es = len(sub(q1.t, V3(a[0], a[1], a[2])));
    bool o = es > 0.004f || fabsf(s.yaw + a[3]) > 0.001f || id[as] != clip;
    off += o;
    if (!o && es > ds) ds = es;
    if (o && argc > 2)
      printf(
          "   %s tick %d %s: step off by %.4f units, %.4f turns, clip %d for %d\n",
          name, tick, k, es, s.yaw + a[3], id[as], clip);
    s.yaw = -a[3];
    s.vel = V3(a[4], a[5], a[6]);
    q1 = m_rotz(s.yaw);
    q1.t = V3(a[0], a[1], a[2]); /* on from the original's state */
    n++;
  }
  return bad != 0;
}
