/* The player's tank controller, ported from FUN_0207c5a8 and FUN_0207ccc4
   (arm9.bin). r is the length of a tick relative to the original 15 Hz tick; r
   = 1 gives the original numbers. */
#include "game.h"

static const float C_SLIDE = -0.95f, C_BLEND = 0.2f, C_PUSH = -1.00024f,
                   C_GRAV = -0.16333f, C_LIFT = 0.2998f, C_SLOPE = 0.45f,
                   C_BEND = 0.6f, C_BEND_MIN = 0.1f, C_REACH = 2.0f,
                   C_REACH_MIN = 2.1f, C_SNAP = 0.00977f, C_STOP = 0.00098f;
static const float RADIUS[3] = {0.1f, 0.21f, 0.1f},
                   OFFSET[3] = {-0.13f, 0, 0.13f};

void tank_init(Tank *t, const m34 *m) {
  memset(t, 0, sizeof *t);
  t->base = *m;
  t->base.t = V3(0, 0, 0);
  t->base.x = norm(t->base.x);
  t->base.y = norm(t->base.y);
  t->base.z = norm(t->base.z);
}
static m34 facing(const Tank *t, float yaw) {
  m34 r = m_rotz(yaw);
  return m_mul(&t->base, &r);
}

/* Slopes and walls multiply the speed by p once per original tick: v' = p (k v
   + a). This is the factor for a tick of length r that leads to the same speed:
   the solution of the recurrence for a fraction of a step. */
static float loss(const Tank *t, float p, float r) {
  float pk = p * t->k, s = r * (1 - powf(t->k, r)) / (1 - t->k),
        sp = r * (1 - powf(pk, r)) / (1 - pk);
  return t->share * powf(p, r) + (1 - t->share) * p * sp / s;
}
static void collide(Tank *t, const m34 *old, float yaw0, float r, int iter,
                    RayFn ray, void *ud) {
  float g;
  v3 n;
  v3 vel = t->vel;
  v3 o = add(old->t, V3(vel.x, vel.y, C_LIFT));
  t->grounded = false;
  if (ray(ud, o, V3(0, 0, -1), fmaxf(C_REACH - vel.z, C_REACH_MIN), &g, &n)) {
    float d = g - C_LIFT;
    if (d < -vel.z) { /* the ground is within this tick's fall; otherwise the
                         fall goes on */
      t->grounded = true;
      if (fabsf(d) > C_SNAP)
        vel.z = fabsf(n.z) < C_SLOPE ? 0 : -d;
      else
        vel.z = 0;
      float h = sqrtf(vel.x * vel.x + vel.y * vel.y), l = len(vel);
      vel = l > 1e-9f && h > 0 ? mul(vel, loss(t, h / l, r))
                               : V3(0, 0, 0); /* a slope costs speed */
    }
  } else if (!ray(ud, o, V3(0, 0, -1), 1000, &g, &n))
    vel.z = 0; /* an addition: do not fall out of the area */
  t->vel = vel;
  m34 m1 = facing(t, t->yaw);
  m1.t = add(old->t, vel);
  for (int i = 0; i < 3; i++) {
    v3 p0 = m_pt(old, V3(OFFSET[i], 0, 0)), p1 = m_pt(&m1, V3(OFFSET[i], 0, 0)),
       d = sub(p1, p0);
    float l = len(d), h;
    if (l < 1e-6f) continue;
    d = mul(d, 1 / l);
    if (!ray(ud, add(p0, V3(0, 0, C_LIFT)), d, l + RADIUS[i], &h, &n)) continue;
    if (iter < 1) {
      t->vel = V3(0, 0, 0);
      t->yaw = yaw0;
      return;
    }
    n.z = 0;
    n = norm(n);
    if (dot(n, norm(t->vel)) >= C_SLIDE) {
      float before = len(t->vel);
      t->vel = mad(t->vel, n, C_PUSH * dot(n, t->vel));
      float after = len(t->vel);
      if (after > 1e-6f)
        t->vel = mul(t->vel, loss(t, after / before, r) * before /
                                 after); /* and so does sliding along a wall */
      collide(t, old, yaw0, r, iter - 1, ray, ud);
    } else {
      t->vel = V3(0, 0, 0);
      t->yaw = yaw0;
    }
    return;
  }
}

/* An addition for camera-relative steering: turns at once and takes the speed
   along. Because it happens before the tick, contact with a wall does not undo
   it. */
void tank_turn(Tank *t, m34 *m, float turn) {
  m34 b = m_rotz(turn);
  v3 v = m_dir(&b, V3(t->vel.x, t->vel.y, 0)), at = m->t;
  t->vel.x = v.x;
  t->vel.y = v.y;
  t->yaw += turn;
  *m = facing(t, t->yaw);
  m->t = at;
}

TankAnim tank_tick(Tank *t, m34 *m, const TankParams *p, const TankInput *in,
                   float r, RayFn ray, void *ud) {
  /* v' = k v + a per original tick. Over a tick of length r: k^r, and an
   * acceleration with the same top speed. */
  float k = powf(p->k, r), scale = r * (1 - k) / (1 - p->k), a = 0;
  if (in->up)
    a = in->run ? p->run : p->walk;
  else if (in->down)
    a = p->reverse;
  float yaw0 = t->yaw;
  m34 old = *m;
  v3 fwd = m->y;
  if (in->ay != 0)
    a = in->ay > 0 ? (in->run ? p->run : p->walk) * in->ay
                   : -p->reverse * in->ay;
  float kept = k * sqrtf(t->vel.x * t->vel.x + t->vel.y * t->vel.y),
        gain = fabsf(a) * scale;
  t->k = p->k;
  t->share = kept + gain > 0 ? kept / (kept + gain) : 1;
  t->vel.x = t->vel.x * k + fwd.x * a * scale;
  t->vel.y = t->vel.y * k + fwd.y * a * scale;
  float turn = 0;
  if (in->left) turn += p->rotate;
  if (in->right) turn -= p->rotate;
  if (in->ax != 0) turn = -in->ax * p->rotate;
  turn *= r;
  float h = sqrtf(t->vel.x * t->vel.x + t->vel.y * t->vel.y), s = h;
  if (h < C_BEND_MIN * r) s = 0;
  if (s > C_BEND * r) s = C_BEND * r;
  float rem = h - s;
  if (dot(t->vel, fwd) <= 0) s = -s;
  t->yaw += s < 0 ? -turn : turn;
  if (h > 1e-9f) { /* the heading bends the velocity, more at speed */
    m34 b = m_rotz(2 * turn * (s / r));
    v3 f = m_dir(&b, fwd), u = V3(t->vel.x / h, t->vel.y / h, 0);
    t->vel.x = f.x * s + u.x * rem;
    t->vel.y = f.y * s + u.y * rem;
  }
  collide(t, &old, yaw0, r, 1, ray, ud);
  v3 pos = add(old.t, t->vel);
  m34 f = facing(t, t->yaw);
  f.t = pos;
  *m = f;
  v3 vel = sub(pos, old.t);
  float sp2 = dot(vel, vel);
  float st = a != 0 ? scale : r; /* the first step from standing must clear the
                                    threshold at any tick rate */
  if (sp2 < C_STOP * st * st) vel = V3(0, 0, 0);
  vel.z += C_GRAV * r * r;
  t->vel = vel;
  float vy = vel.x * f.y.x + vel.y * f.y.y, kk = 1 - p->k;
  float thr = mixf(p->walk / kk, p->run / kk, C_BLEND) * r;
  thr *= thr;
  if (vy < -1e-6f) return TA_REVERSE;
  if (sp2 >= r * r / 4096) return sp2 < thr ? TA_WALK : TA_RUN;
  return t->yaw != yaw0 ? TA_TURN : TA_STAND;
}
