/* The area runtime. The order of the steps follows FUN_02078b64 (load),
   FUN_02079c3c (update) and FUN_02079620 (exit); see docs/engine-review.md for
   the addresses of the details. */
#include "game.h"
#include "ui.h"
#include "gui.h"
#include "sound.h"
#include <SDL3/SDL.h>

Game G;
Input In;

/* ---- actors ---- */

Actor *actor_find(const char *n) {
  for (int i = 0; i < G.nactor; i++)
    if (!strcmp(G.actors[i]->name, n)) return G.actors[i];
  return NULL;
}
int actor_anim(const Actor *a, const char *n) {
  for (int i = 0; i < a->nanim; i++)
    if (!strcmp(a->anims[i].name, n)) return i;
  return -1;
}
float area_heading(const m34 *m) {
  return atan2f(-m->y.x, m->y.y) / (float)(2 * M_PI);
}

static float actor_field(const char *k, float def) {
  lua_getglobal(L0, "Actor");
  float v = def;
  if (lua_istable(L0, -1)) {
    lua_getfield(L0, -1, k);
    if (lua_isnumber(L0, -1)) v = (float)lua_tonumber(L0, -1);
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
  return v;
}
static void actor_free(Actor *a) {
  for (int i = 0; i < a->nanim; i++) scene_free(&a->anims[i].scene);
  free(a);
}

static float breadth(Scene *s) {
  v3 lo, hi;
  scene_eval(s, 0);
  scene_bounds(s, &lo, &hi);
  for (int r = 0; r < s->model->nrender; r++) {
    int id = s->model->render[r];
    const Node *sh = &s->model->nodes[s->model->nodes[id].shape];
    if (sh->type != 0x74 || !(s->vis[id] & NF_DRAW)) continue;
    v3 *p = malloc(sizeof *p * 2 * (size_t)(sh->nskin + 1));
    scene_skin(s, sh, p, p + sh->nskin);
    for (int i = 0; i < sh->nvert; i++) {
      const v3 v = p[sh->point[i]];
      lo.x = fminf(lo.x, v.x);
      lo.y = fminf(lo.y, v.y);
      hi.x = fmaxf(hi.x, v.x);
      hi.y = fmaxf(hi.y, v.y);
    }
    free(p);
  }
  return hi.x < lo.x ? 0 : (hi.x - lo.x + hi.y - lo.y) / 2;
}
/* The box around a person or an animal: a shape whose name begins with "?". The
   one in the first clip counts, whatever is shown, as in the original. Kit's
   own models have none. Returns how far it reaches to the side. */
static float hull(const Scene *s) {
  float far_ = 0;
  for (int r = 0; r < s->model->nrender; r++) {
    int id = s->model->render[r];
    const Node *sh = &s->model->nodes[s->model->nodes[id].shape];
    if (!(s->vis[id] & NF_PICK) || !sh->nvert || sh->type == 0x74) continue;
    for (int c = 0; c < 8; c++) {
      v3 p = m_pt(&s->world[id],
                  V3(c & 1 ? sh->hi.x : sh->lo.x, c & 2 ? sh->hi.y : sh->lo.y,
                     c & 4 ? sh->hi.z : sh->lo.z));
      far_ = fmaxf(far_, hypotf(p.x, p.y));
    }
  }
  return far_;
}
/* only: the one clip that is needed, or NULL for all */
static Actor *actor_make(const char *type, const char *name, const m34 *m,
                         const char *only) {
  lua_newtable(L0);
  lua_setglobal(L0, "Actor");
  lua_newtable(L0);
  lua_setglobal(L0, "Actor_Anim");
  lua_newtable(L0);
  lua_setglobal(L0, "Actor_Anim_Names");
  char p[160], dir[96];
  snprintf(p, sizeof p, "Actors\\%s.lua", type);
  snprintf(dir, sizeof dir, "actors/%s", type);
  if (!script_dofile(L0, p, true)) return NULL;
  Actor *a = calloc(1, sizeof *a);
  snprintf(a->name, sizeof a->name, "%s", name);
  snprintf(a->type, sizeof a->type, "%s", type);
  lua_getglobal(L0, "Actor_Anim_Names");
  lua_getglobal(L0, "Actor_Anim");
  for (int i = 1; a->nanim < MAX_ANIM; i++) {
    lua_rawgeti(L0, -2, i);
    const char *an = lua_tostring(L0, -1);
    if (!an) {
      lua_pop(L0, 1);
      break;
    }
    if (only && strcmp(an, only)) {
      lua_pop(L0, 1);
      continue;
    }
    Anim *k = &a->anims[a->nanim];
    snprintf(k->name, sizeof k->name, "%s", an);
    lua_pushfstring(L0, "%s_File", an);
    lua_gettable(L0, -3);
    const char *f = lua_tostring(L0, -1);
    k->model = f ? dss_load(dir, f) : NULL;
    if (k->model) {
      scene_init(&k->scene, k->model);
      k->len = dss_length(k->model);
      a->nanim++;
    }
    lua_pop(L0, 2);
  }
  lua_pop(L0, 2);
  if (!a->nanim) {
    wf_log("warning: actor %s has no usable clips", type);
    free(a);
    return NULL;
  }
  a->rotate = actor_field("Rotate_Speed", 63 / 4096.f);
  a->walk = actor_field("Walk_Acceleration", 245 / 4096.f);
  a->run = actor_field("Run_Acceleration", 491 / 4096.f);
  a->reverse = actor_field("Reverse_Acceleration", -245 / 4096.f);
  a->slowdown = actor_field("Slowdown", 2867 / 4096.f);
  a->height = clampf(
      actor_field("Height", strcmp(type, "JulieHurricane") ? 1.3f : 2.1f), 0.2f,
      6);
  a->m = a->prev = *m;
  a->cur = 0;
  a->start = G.time - (a->anims[0].len > 0 ? SDL_randf() * a->anims[0].len : 0);
  a->old = -1;
  Scene *s = &a->anims[0].scene;
  for (int r = 0; r < s->model->nrender; r++)
    if (s->model->nodes[s->model->render[r]].name[0] != '?')
      scene_mark(s, s->model->render[r], 0, NF_PICK);
  tank_init(&a->tank, &a->m);
  a->breadth = breadth(s);
  a->hull = hull(s);
  return a;
}
Actor *actor_add(const char *type, const char *name, const m34 *m) {
  if (G.nactor == MAX_ACTOR) {
    wf_log("warning: too many actors");
    return NULL;
  }
  if (actor_find(name)) wf_log("warning: actor \"%s\" is added twice", name);
  Actor *a = actor_make(type, name, m, NULL);
  if (a) G.actors[G.nactor++] = a;
  return a;
}
void actor_remove(const char *n) {
  for (int i = 0; i < G.nactor; i++)
    if (!strcmp(G.actors[i]->name, n)) {
      actor_free(G.actors[i]);
      memmove(&G.actors[i], &G.actors[i + 1],
              sizeof *G.actors * (size_t)(--G.nactor - i));
      area_targets();
      return;
    }
}
void actor_play(Actor *a, int anim, bool once) {
  if (anim < 0 || anim >= a->nanim || (anim == a->cur && !once && !a->once))
    return;
  a->old = a->cur;
  a->old_start = a->start;
  a->old_once = a->once;
  a->fade_from = G.time;
  a->cur = anim;
  a->start = G.time;
  a->once = once;
}
void actor_face(Actor *a, v3 p) {
  v3 d = V3(p.x - a->m.t.x, p.y - a->m.t.y, 0);
  if (dot(d, d) < 1e-6f) return;
  /* The script turns the actor at once. The view shows the turn over a few
   * ticks. */
  float before = area_heading(&a->m) + a->turn_vis;
  d = norm(d);
  a->m.y = d;
  a->m.z = V3(0, 0, 1);
  a->m.x = cross(a->m.y, a->m.z);
  a->prev.x = a->m.x;
  a->prev.y = a->m.y;
  a->prev.z = a->m.z;
  a->turn_vis = a->turn_vis_prev = wrap_half(before - area_heading(&a->m));
}
static void actor_place(Actor *a, const m34 *m) {
  a->m = a->prev = *m;
  a->turn_vis = a->turn_vis_prev = 0;
}
static double clip_time(const Actor *a, int clip, double start, bool once,
                        double now) {
  double t = now - start;
  if (t < 0) t = 0;
  if (once) {
    double end = a->anims[clip].len - 1.0 / 30;
    if (t > end) t = end > 0 ? end : 0;
  }
  return t;
}

int area_node(const char *n) { return G.model ? dss_find(G.model, n) : 0; }

/* A trap or region is the box of its render node; the test uses the actor's
 * position. */
static bool in_box(const m34 *inv, v3 lo, v3 hi, v3 p) {
  v3 q = m_pt(inv, p);
  return q.x >= lo.x && q.x <= hi.x && q.y >= lo.y && q.y <= hi.y &&
         q.z >= lo.z && q.z <= hi.z;
}
/* The original box is centred on the node in X and Y and stands on its origin:
 * [-hx,hx] x [-hy,hy] x [0,2hz]. */
static void node_box(const Node *sh, v3 *lo, v3 *hi) {
  v3 h = mul(sub(sh->hi, sh->lo), 0.5f);
  *lo = V3(-h.x, -h.y, 0);
  *hi = V3(h.x, h.y, 2 * h.z);
}
bool actor_in_node(const Actor *a, const char *node, bool *found) {
  int id = area_node(node);
  *found = id && G.model->nodes[id].type == 0x12 &&
           G.model->nodes[G.model->nodes[id].shape].nvert;
  if (!*found) return false;
  m34 w, inv;
  v3 lo, hi;
  scene_node_world(&G.scene, id, &w);
  inv = m_inv(&w);
  node_box(&G.model->nodes[G.model->nodes[id].shape], &lo, &hi);
  return in_box(&inv, lo, hi, a->m.t);
}

/* ---- cutscene commands: one queue per actor, the queues run side by side ----
 */

static bool cut_step(Actor *a, Cut *c) { /* true when finished */
  switch (c->type) {
    case CUT_MOVE:
      if (!c->begun) {
        c->ticks = (int)((len(sub(c->target, a->m.t)) * 30 /
                              (c->speed > 0 ? c->speed : 1) +
                          1) /
                         TICK_R);
        c->begun = true;
        if (c->speed < 20 && c->ticks > 10 &&
            !strcmp(a->anims[a->cur].name, "Stand") &&
            (actor_anim(a, "Walk") >= 0 || actor_anim(a, "Run") >= 0))
          wf_log(
              "warning: %s glides in %s: a script moves the figure while it stands still",
              a->name, G.area);
      }
      if (c->ticks <= 1) {
        a->m.t = c->target;
        return true;
      }
      a->m.t = add(a->m.t, mul(sub(c->target, a->m.t), 1.f / (float)c->ticks));
      c->ticks--;
      return false;
    case CUT_FACE_NODE:
      actor_face(a, c->target);
      return true;
    case CUT_FACE_ACTOR: {
      Actor *b = actor_find(c->arg);
      if (b) actor_face(a, b->m.t);
      return true;
    }
    case CUT_LOOP:
      actor_play(a, actor_anim(a, c->arg), false);
      return true;
    case CUT_START:
      actor_play(a, actor_anim(a, c->arg), true);
      return true;
    case CUT_PLAY:
      if (!c->begun) {
        actor_play(a, actor_anim(a, c->arg), true);
        c->begun = true;
        return false;
      }
      return G.time - a->start >= a->anims[a->cur].len;
    case CUT_PAUSE:
      return --c->ticks <= 0;
    case CUT_SETNODE: {
      m34 m;
      int id = area_node(c->arg);
      if (id) {
        scene_node_world(&G.scene, id, &m);
        actor_place(a, &m);
      }
      return true;
    }
  }
  return true;
}
static bool instant(const Cut *c) {
  return c->type == CUT_FACE_NODE || c->type == CUT_FACE_ACTOR ||
         c->type == CUT_LOOP || c->type == CUT_START || c->type == CUT_SETNODE;
}
static void cut_pop(Actor *a) {
  memmove(a->cuts, a->cuts + 1, sizeof *a->cuts * (size_t)--a->ncut);
}
static void cut_actor(Actor *a, bool only_instant) {
  while (a->ncut && !(only_instant && !instant(&a->cuts[0])) &&
         cut_step(a, &a->cuts[0]))
    cut_pop(a);
}
void cut_push(Actor *a, Cut c) {
  if (a->ncut == MAX_CUT) {
    wf_log("warning: cutscene queue of %s is full", a->name);
    return;
  }
  a->cuts[a->ncut++] = c;
  if (!G.batching) cut_actor(a, true);
}
bool cut_busy(void) {
  for (int i = 0; i < G.nactor; i++)
    if (G.actors[i]->ncut) return true;
  return false;
}

static bool ray_area(void *ud, v3 o, v3 d, float max, float *t, v3 *n) {
  Hit h;
  (void)ud;
  if (G.god_noclip || !scene_ray(&G.scene, o, d, max, &h)) return false;
  *t = h.t;
  if (n) *n = h.n;
  return true;
}
static bool ray_actor(const Actor *a, v3 o, v3 d, float max, Hit *h) {
  if (a->hull <= 0 ||
      hypotf(a->m.t.x - o.x, a->m.t.y - o.y) > max * hypotf(d.x, d.y) + a->hull)
    return false;
  const m34 inv = m_inv(&a->m);
  if (!scene_ray(&a->anims[0].scene, m_pt(&inv, o), m_dir(&inv, d), max, h))
    return false;
  h->n = m_dir(&a->m, h->n);
  return true;
}
/* What stops Kit: the place and the people in it. The camera asks for the place
   only. A ray that begins inside a box does not meet it, so Kit can always walk
   out if a script has put somebody where she stands. */
static bool ray_kit(void *kit, v3 o, v3 d, float max, float *t, v3 *n) {
  bool any = ray_area(NULL, o, d, max, t, n);
  Hit h;
  if (any) max = *t;
  for (int i = 0; i < G.nactor && !G.god_noclip; i++)
    if (G.actors[i] != kit && ray_actor(G.actors[i], o, d, max, &h)) {
      any = true;
      max = *t = h.t;
      if (n) *n = h.n;
    }
  return any;
}

/* ---- steering ---- */

/* Classic controls are the original's: left and right turn Kit, up and down
   walk. Otherwise the keys or the stick point at a place on the screen, and Kit
   turns there and walks. "Up" is where the camera looks. But while a direction
   is held, a camera that jumps, or swings round because it has no room, must
   not change Kit's way: shift makes up for it until the player lets go or
   points elsewhere. For the same reason she goes straight on after a door or a
   scene, or the held key could send her back. */
/* tick: when she was steered last; held: ticks since a direction was pressed */
static struct {
  float push, way, shift;
  bool shifted;
  int tick, held;
} steer;

static float view_yaw(void) {
  v3 f = mul(G.cam.m.z, -1);
  if (f.x * f.x + f.y * f.y < 0.04f)
    f = G.cam.m.y; /* a camera that looks straight down */
  return atan2f(-f.x, f.y) / (float)(2 * M_PI);
}
/* Mouselook: the mouse has the view. It also gets Kit's eyes a modern steering,
   for the controller as well: forward is where she looks. The closer look works
   like that with every kind of controls. */
static bool own_view(void) {
  return opt.controls == MODERN_BUTTONS || G.cam.close;
}
static bool mouselook(void) { return own_view() && !In.pad; }
static bool eye_steering(void) { return own_view() && G.cam.first_person; }
static bool in_charge(void) { return G.phase == PH_RUN && !t_cb.active; }
static bool steering(void) {
  return opt.controls != CLASSIC && steer.push > 0 && G.tick - steer.tick <= 5;
}
static void steer_keep(float moved) {
  if (steering()) {
    steer.shift = wrap_half(steer.shift - moved);
    steer.shifted = true;
  }
}

static TankAnim steer_tick(Actor *p, const TankParams *tp) {
  bool stick = In.ax != 0 || In.ay != 0;
  TankInput in = {.run = In.run && !G.cam.close};
  float turn = 0;
  float x = stick ? In.ax : (float)In.right - (float)In.left,
        y = stick ? In.ay : (float)In.up - (float)In.down;
  float way = atan2f(-x, y) / (float)(2 * M_PI);
  int gap = G.tick - steer.tick;
  if (gap > 5) {
    steer.shifted = steer.held > gap;
    steer.way = way;
    steer.shift = wrap_half(area_heading(&p->m) - view_yaw() - way);
  }
  steer.push = fminf(1, sqrtf(x * x + y * y)) * (G.cam.close ? 0.5f : 1);
  steer.tick = G.tick;
  if (steer.push > 0) {
    if (steer.shifted && fabsf(wrap_half(way - steer.way)) > 0.07f)
      steer.shifted = false;
    if (!steer.shifted) {
      steer.way = way;
      steer.shift = 0;
    }
    float d = wrap_half(view_yaw() + steer.shift + way - area_heading(&p->m));
    turn = eye_steering()
               ? d
               : clampf(d * (1 - powf(0.2f, TICK_R)), -0.12f * TICK_R,
                        0.12f * TICK_R); /* through her eyes nobody sees her
                                            turn, and strafing starts at once */
    in.ay =
        steer.push *
        fmaxf(
            0,
            cosf((d - turn) *
                 (float)(2 * M_PI))); /* she turns round first and walks then */
    tank_turn(&p->tank, &p->m, turn);
  } else {
    steer.shifted = false;
    /* her body follows her eyes */
    if (eye_steering()) {
      turn = clampf(wrap_half(view_yaw() - area_heading(&p->m)) *
                        (1 - powf(0.2f, TICK_R)),
                    -0.12f * TICK_R, 0.12f * TICK_R);
      tank_turn(&p->tank, &p->m, turn);
    }
  }
  TankAnim k = tank_tick(&p->tank, &p->m, tp, &in, TICK_R, ray_kit, p);
  return k == TA_REVERSE                         ? TA_WALK
         : k == TA_STAND && fabsf(turn) > 0.005f ? TA_TURN
                                                 : k;
}

/* For the automated player: moves the stick so that Kit goes in this direction
 * (in turns), whatever the controls are set to. */
void area_steer(float heading, float push) {
  Actor *p = actor_find("Player");
  if (!p) return;
  if (opt.controls == CLASSIC) {
    float d = wrap_half(heading - area_heading(&p->m));
    In.ax = clampf(-d * 12, -1, 1);
    In.ay = fabsf(d) < 0.03f ? push : 0;
    return;
  }
  float way =
      wrap_half(heading - view_yaw() - (steer.shifted ? steer.shift : 0)) *
      (float)(2 * M_PI);
  In.ax = -sinf(way) * push;
  In.ay = cosf(way) * push;
}

/* ---- ceilings ---- */

/* The rays of the game meet only what stops Kit or can be tapped, and that is
   seldom a ceiling. To ask the whole scene in every tick would be too much for
   a small console. So the surfaces that face down are picked out when a place
   is loaded, and each is kept in a form in which "is it above this point, and
   how high" takes four multiplications. Outdoors there are hardly any. */
/* a corner; what makes u and v of a point; how z changes with them */
typedef struct {
  float x, y, z, ux, uy, vx, vy, du, dv;
  int node;
} Roof;
/* the last answer still holds if Kit stands still */
static struct {
  Roof *t;
  int n;
  v3 at;
  float room;
} roof;
typedef struct {
  v3 p;
  int tri;
} Corner;
static int by_corner(const void *a, const void *b) {
  const Corner *x = a, *y = b;
  return x->p.x != y->p.x   ? (x->p.x < y->p.x ? -1 : 1)
         : x->p.y != y->p.y ? (x->p.y < y->p.y ? -1 : 1)
                            : (x->p.z > y->p.z) - (x->p.z < y->p.z);
}
static int group_of(int *up, int i) {
  while (up[i] != i) i = up[i] = up[up[i]];
  return i;
}

static void ceilings_free(void) {
  free(roof.t);
  roof.t = NULL;
  roof.n = 0;
  roof.at = V3(1e9f, 0, 0);
}
static void ceilings_make(void) {
  const Scene *s = &G.scene;
  const Model *m = s->model;
  Corner *c = NULL;
  int *node = NULL, n = 0, cap = 0;
  ceilings_free();
  for (int r = 0; r < m->nrender; r++) {
    int id = m->render[r];
    const Node *nd = &m->nodes[id], *sh = &m->nodes[nd->shape];
    if (!(s->vis[id] & NF_DRAW) || !sh->nvert || sh->type == 0x74) continue;
    const m34 *w = &s->world[id];
    const v3 xy = cross(w->x, w->y);
    const float side =
        dot(xy, w->z) < 0 ? -1.f : 1.f; /* a mirrored matrix flips the front */
    const v3 up = mul(V3(cross(w->y, w->z).z, cross(w->z, w->x).z, xy.z),
                      side); /* with this, a triangle's normal in the model says
                                already whether it faces up in the place */
    for (int g = 0; g < sh->ngroup; g++) {
      const Group *gr = &sh->groups[g];
      bool asked = false;
      for (int i = gr->first; i + 2 < gr->first + gr->count; i += 3) {
        v3 a = sh->verts[i].p, b = sh->verts[i + 1].p, d = sh->verts[i + 2].p;
        if (dot(up, cross(sub(b, a), sub(d, a))) >= 0) continue;
        a = m_pt(w, a);
        b = m_pt(w, b);
        d = m_pt(w, d);
        const v3 k = cross(sub(b, a), sub(d, a));
        if (k.z * side > -0.35f * len(k) || fabsf(k.z) < 1e-6f) continue;
        if (!asked && !gfx_solid(m, dss_material(m, nd->mat, gr->mat, s->time)))
          break; /* leaves and rays of light */
        asked = true;
        if (n == cap) {
          cap = cap ? cap * 2 : 256;
          c = realloc(c, sizeof *c * 3 * (size_t)cap);
          node = realloc(node, sizeof *node * (size_t)cap);
        }
        c[n * 3] = (Corner){a, n};
        c[n * 3 + 1] = (Corner){b, n};
        c[n * 3 + 2] = (Corner){d, n};
        node[n++] = id;
      }
    }
  }
  if (!n) return;
  /* What hangs together counts as one piece, and a piece is a ceiling if it is
   * at least this large both ways. Lamps, beams and shelves are not. */
  const float large = 1.3f;
  Corner *q = malloc(sizeof *q * 3 * (size_t)n);
  int *up = malloc(sizeof *up * (size_t)n);
  v3 *lo = malloc(sizeof *lo * 2 * (size_t)n), *hi = lo + n;
  memcpy(q, c, sizeof *q * 3 * (size_t)n);
  qsort(q, 3 * (size_t)n, sizeof *q, by_corner);
  for (int i = 0; i < n; i++) {
    up[i] = i;
    lo[i] = V3(1e9f, 1e9f, 0);
    hi[i] = V3(-1e9f, -1e9f, 0);
  }
  for (int i = 1; i < 3 * n; i++)
    if (!by_corner(&q[i - 1], &q[i]))
      up[group_of(up, q[i].tri)] = group_of(up, q[i - 1].tri);
  for (int i = 0; i < 3 * n; i++) {
    int k = group_of(up, c[i].tri);
    v3 p = c[i].p;
    lo[k].x = fminf(lo[k].x, p.x);
    lo[k].y = fminf(lo[k].y, p.y);
    hi[k].x = fmaxf(hi[k].x, p.x);
    hi[k].y = fmaxf(hi[k].y, p.y);
  }
  roof.t = malloc(sizeof *roof.t * (size_t)n);
  for (int i = 0; i < n; i++) {
    int k = group_of(up, i);
    if (hi[k].x - lo[k].x < large || hi[k].y - lo[k].y < large) continue;
    v3 a = c[i * 3].p, e = sub(c[i * 3 + 1].p, a), f = sub(c[i * 3 + 2].p, a);
    float d = 1 / (e.x * f.y - e.y * f.x);
    roof.t[roof.n++] = (Roof){a.x,      a.y,     a.z, f.y * d, -f.x * d,
                              -e.y * d, e.x * d, e.z, f.z,     node[i]};
  }
  if (roof.n)
    roof.t = realloc(roof.t, sizeof *roof.t * (size_t)roof.n);
  else
    ceilings_free();
  free(c);
  free(node);
  free(q);
  free(up);
  free(lo);
}
/* From there up to the nearest ceiling, or a large number */
static float ceiling_room(v3 p) {
  if (p.x == roof.at.x && p.y == roof.at.y && p.z == roof.at.z)
    return roof.room;
  float best = 1e6f;
  const float e = 1e-3f;
  for (const Roof *t = roof.t, *end = t + roof.n; t < end; t++) {
    const float x = p.x - t->x, y = p.y - t->y, u = x * t->ux + y * t->uy,
                v = x * t->vx + y * t->vy;
    if (u < -e || v < -e || u + v > 1 + e) continue;
    const float z = t->z + u * t->du + v * t->dv - p.z;
    if (z >= 0 && z < best && G.scene.vis[t->node] & NF_DRAW) best = z;
  }
  roof.at = p;
  roof.room = best;
  return best;
}

/* ---- camera, after FUN_02082824 ---- */

void cam_attach(const char *node) {
  int id = area_node(node);
  if (!id) {
    wf_log("warning: CameraAttachToNode3D: no node \"%s\"", node);
    return;
  }
  float before = view_yaw();
  G.cam.attached = true;
  G.cam.node = id;
  G.cam.cut = true;
  scene_node_world(&G.scene, id, &G.cam.m);
  steer_keep(view_yaw() - before);
}
static Actor *cam_actor;
void cam_follow(const char *actor) {
  Actor *a = actor_find(actor);
  if (!a) {
    wf_log("warning: CameraFollowActor3D: no actor \"%s\"", actor);
    return;
  }
  cam_actor = a;
  G.cam.attached = false;
  G.cam.cut = true;
  G.cam.yaw = area_heading(&a->m);
  G.cam.pitch = 0;
  G.cam.dist = G.cam.room = 5;
  G.cam.side_off = V3(0, 0, 0);
  G.cam.orbit = G.cam.orbit_pitch = G.cam.rest = 0;
}
/* Keep the near plane out of walls: if only one side is blocked, push the eye
 * away from it. */
static v3 cam_push(v3 eye, v3 right, v3 back) {
  float px = G.proj[0] > 0 ? G.proj[0] : 1.3f,
        zn = G.view.znear > 0 ? G.view.znear : 0.1f, depth = zn + 0.1f,
        half = depth / px;
  v3 push = {0, 0, 0};
  int hits = 0;
  for (int s = -1; s <= 1; s += 2) {
    v3 q = add(mul(back, -depth), mul(right, half * (float)s)), n;
    float l = len(q), h;
    q = mul(q, 1 / l);
    if (ray_area(NULL, eye, q, l, &h, &n)) {
      hits++;
      push = mul(n, -dot(n, mul(q, l - h)));
    }
  }
  return hits == 1 ? push : V3(0, 0, 0);
}
/* Without classic controls the view belongs to the player. The camera only
   drifts behind Kit while she walks: not at all if she comes towards it, most
   if she walks sideways. If a wall leaves it no room, it swings behind her. In
   the scenes of the scripts it follows as in the original. */
/* Zoomed in, the stick turns the view more slowly, and most slowly if it is
 * only pushed a little */
static float cam_stick(float v, float usual) {
  return G.cam.close ? v * fabsf(v) * 0.02f / area_zoom() : v * usual;
}
static void cam_free(FollowCam *c, float d, bool player, float r) {
  c->yaw += c->orbit + cam_stick(In.look_x, 0.02f) * r + In.turn;
  c->orbit = 0;
  if (In.turn != 0)
    steer.shift = fabsf(steer.shift) > 0.01f
                      ? steer.shift * 0.7f
                      : 0; /* the mouse says where to go, whatever the camera
                              did before */
  bool look = In.look_x != 0 || In.look_y != 0 || In.turn != 0 || In.tilt != 0;
  if (look)
    c->rest = 1.5f * ORIG_HZ;
  else if (c->rest > 0)
    c->rest -= r;
  if (t_cb.active || G.phase != PH_RUN)
    c->settle = true;
  else if (look || steer.held)
    c->settle = false;
  if (c->rest > 0) return;
  if (c->settle || !player) {
    d = clampf(d, -0.05f * r, 0.05f * r);
    c->yaw += d;
    steer_keep(d);
    return;
  }
  if (!steering() || mouselook() || c->first_person) return;
  v3 v = cam_actor->tank.vel;
  v.z = 0;
  c->yaw += sinf(d * (float)(2 * M_PI)) * 0.0375f *
            len(v); /* a curve of 4.2 units if she keeps walking sideways */
  float swing =
      clampf(d, -0.05f, 0.05f) * clampf((1.8f - c->room) / 1.2f, 0, 1) * r;
  c->yaw += swing;
  steer_keep(swing);
}
v3 area_eyes(const Actor *a) {
  return add(a->m.t, V3(0, 0, 0.25f + a->height));
}
/* Where the view points if the camera looks at Kit: down is positive, in turns
 */
static float cam_slope(float orbit) {
  float o = orbit * (float)(2 * M_PI);
  return atan2f(0.4f + 5 * sinf(o), 5 * cosf(o)) / (float)(2 * M_PI);
}
/* The camera of mouselook. back: from what it looks at to the eye. Through
   Kit's eyes the camera is drawn in along the view, and out again. drop: how
   much lower than on the line of view the eye is, in turns, because of a
   ceiling or a beam. feel: a wall may be nearer than dist. */
static m34 cam_mouse(const FollowCam *c, v3 kit, float yaw, float orbit,
                     float pitch, float dist, float drop, v3 side, bool feel) {
  m34 rz = m_rotz(yaw);
  float e = (c->first_person ? pitch : cam_slope(orbit)) * (float)(2 * M_PI),
        p = c->first_person ? 0 : pitch * (float)(2 * M_PI), t;
  v3 dir = m_dir(&rz, V3(0, -cosf(e), sinf(e))),
     right = norm(cross(V3(0, 0, 1), dir)), up = cross(dir, right),
     back = add(mul(dir, cosf(p)), mul(up, sinf(p)));
  e -= drop * (float)(2 * M_PI);
  v3 way = m_dir(&rz, V3(0, -cosf(e), sinf(e)));
  if (feel && ray_area(NULL, kit, way, dist, &t, NULL))
    dist = fminf(dist, fmaxf(t - 0.1f, 0.1f));
  return (m34){right, cross(back, right), back, add(mad(kit, way, dist), side)};
}
/* What is behind Kit, all asked for at once in each tick. reach: how far the
   eye can go this way. goal: how far it should go. That is less when a wall
   beside it would soon be in the way, so that the camera comes closer while the
   view turns towards the wall, and is not thrown forward when it gets there. A
   post is too narrow for that, and Kit does not fade because of it. drop: the
   smallest one that gives clearly more room. Kit stays in the picture up to
   0.04. shut: from where the eye is now, something wide hides her, such as a
   cupboard. A wall does not, because it is not drawn from behind. */
typedef struct {
  float reach, goal, drop;
  bool shut;
} Sight;
static Sight cam_sight(const FollowCam *c, v3 kit, v3 way, float full,
                       bool dip) {
  static const float side[] = {0.03f, 0.07f, 0.12f};
  const float spare = 25, fade = 1.6f;
  v3 d[12] = {way};
  float t[12];
  int n = 1; /* side: in turns */
  for (int i = 0; i < 6; i++) {
    m34 z = m_rotz(i & 1 ? side[i / 2] : -side[i / 2]);
    d[n++] = m_dir(&z, way);
  }
  if (dip) {
    const float e = cam_slope(c->orbit_pitch) + 0.01f, low = cam_slope(0);
    m34 rz = m_rotz(c->yaw + c->orbit);
    for (int i = 0; i < 5 && (!i || e - 0.01f * (float)i >= low); i++) {
      float s = (e - 0.01f * (float)i) * (float)(2 * M_PI);
      d[n++] = m_dir(&rz, V3(0, -cosf(s), sinf(s)));
    }
  }
  for (int i = 0; i < n; i++) t[i] = i < 7 ? full : 5;
  if (!G.god_noclip) scene_rays(&G.scene, kit, d, t, n);
  for (int i = 0; i < 7; i++)
    if (t[i] < full) t[i] = fmaxf(t[i] - 0.1f, 0.1f);
  Sight s = {.reach = t[0], .goal = t[0]};
  for (int i = 1; i < 5; i++)
    s.goal = fminf(
        s.goal, fmaxf(fade, fmaxf(t[i], t[i + 2]) + spare * side[(i - 1) / 2]));
  for (int i = 8, at = 7; i < n; i++)
    if (t[i] > t[at] + 0.4f) {
      at = i;
      s.drop = 0.01f * (float)(i - 7);
    }
  const float now = c->dist;
  float x;
  s.shut =
      now > t[0] && !c->cut && fminf(t[1], t[2]) < now &&
      ray_area(NULL, mad(kit, way, now), mul(way, -1), now - t[0], &x, NULL);
  return s;
}
/* Moves the camera in and out without a jerk: in quickly, and more quickly if
   something is already between it and Kit; out after a moment and gently. Close
   to Kit, where she fades, it does not linger. Only if she is hidden, it steps
   in front of what hides her: gliding past would fill the picture with it. */
static void cam_zoom(FollowCam *c, Sight s, float r) {
  const float lag = 1, d = fminf(c->dist, s.reach + (s.shut ? 0 : lag)),
              dt = r / ORIG_HZ;
  if (d < c->dist) c->dist = c->dist_prev = d;
  c->wait = fmaxf(0, c->wait - dt);
  if (c->cut) {
    c->dist = s.goal;
    c->speed = c->wait = 0;
  } else if (d > s.goal) {
    c->dist =
        fmaxf(s.goal,
              d - fmaxf(fmaxf((d - s.goal) * 0.5f, 0.04f),
                        d > s.reach ? fmaxf((d - s.reach) * 1.2f, 0.16f) : 0) *
                      r);
    c->speed = 0;
    c->wait = gui_wait();
  } else if (s.shut) {
    c->speed = 0;
    c->wait = gui_wait();
  } else if (c->wait <= 0 || d < 1.6f) {
    c->speed = d < 1.6f ? fminf(fmaxf(gui_out(), 4.5f), c->speed + 20 * dt)
                        : fminf(gui_out(), c->speed + 7 * dt);
    c->dist = fminf(
        s.goal, d + fminf(c->speed * dt, ((s.goal - d) * 0.5f + 0.008f) * r));
  }
}
static const float ORBIT_UP = -0.05f, ORBIT_DOWN = 0.16f, EYES = 0.17f;
/* How high the camera may rise at the full distance without going through the
 * ceiling */
static float cam_top(v3 kit) {
  const float gap = gui_ceiling();
  if (gap < 0 || !roof.n) return ORBIT_DOWN;
  const float h = (ceiling_room(kit) - gap - 0.4f) / 5;
  return h >= 1 ? ORBIT_DOWN
                : clampf(asinf(fmaxf(h, 0)) / (float)(2 * M_PI), 0, ORBIT_DOWN);
}
static float zoom_at(float z) {
  return 1 + (gui_zoom() - 1) * z * z * (3 - 2 * z);
}
float area_zoom(void) { return zoom_at(G.cam.zoom); }
/* Between two ticks the mouse moves on. Its part is shown at once, and only
 * what the camera did by itself is spread over the tick. */
static m34 cam_live(float alpha, float turn, float tilt) {
  const FollowCam *c = &G.cam;
  float k = 1 - alpha;
  bool e = c->first_person;
  if (!mouselook() || !in_charge() || G.paused) turn = tilt = 0;
  v3 kit = add(mix(cam_actor->prev.t, cam_actor->m.t, alpha),
               V3(0, 0, 0.25f + cam_actor->height));
  return cam_mouse(
      c, kit, c->yaw + c->orbit - c->yaw_lag * k + turn,
      clampf(c->orbit_pitch - c->orbit_lag * k + (e ? 0 : tilt), ORBIT_UP,
             c->top),
      clampf(c->pitch - c->pitch_lag * k + (e ? tilt : 0), -0.25f, 0.24f),
      mixf(c->dist_prev, c->dist, alpha), mixf(c->drop_prev, c->drop, alpha),
      mix(c->side_prev, c->side_off, alpha), e);
}
static void cam_tick(float r) {
  FollowCam *c = &G.cam;
  c->prev = c->m;
  float before = view_yaw();
  c->live = false;
  if (c->attached) {
    c->zoom = c->zoom_prev = 0;
    c->drawn = false;
    scene_node_world(&G.scene, c->node, &c->m);
    if (c->cut) c->prev = c->m;
    c->cut = false;
    return;
  }
  Actor *a = cam_actor;
  bool ok = false;
  for (int i = 0; i < G.nactor; i++) ok |= G.actors[i] == a;
  if (!ok) {
    cam_actor = a = G.nactor ? G.actors[0] : NULL;
    if (!a) return;
  }
  if (!mouselook() || !in_charge()) In.turn = In.tilt = 0;
  float yaw0 = c->yaw + c->orbit, pitch0 = c->pitch, orbit0 = c->orbit_pitch;
  c->dist_prev = c->dist;
  c->side_prev = c->side_off;
  c->drop_prev = c->drop;
  c->zoom_prev = c->zoom;
  c->zoom = clampf(c->zoom + (c->close ? 0.34f : -0.34f) * r, 0, 1);
  const float top =
      c->first_person
          ? ORBIT_DOWN
          : cam_top(area_eyes(
                a)); /* through her eyes she can look where she likes */
  if ((own_view() || c->drawn) &&
      c->first_person != c->eyes) { /* the view goes on in the same direction */
    if (c->first_person)
      c->pitch += cam_slope(c->orbit_pitch);
    else {
      float o = c->pitch;
      for (int i = 0; i < 3; i++)
        o = clampf(o - (cam_slope(o) - c->pitch), ORBIT_UP, top);
      c->orbit_pitch = o;
      c->pitch -= cam_slope(o);
      c->back_out = true;
    }
    pitch0 = c->pitch;
    orbit0 = c->orbit_pitch;
  }
  c->eyes = c->first_person;
  c->drawn =
      c->close || (c->drawn && c->back_out && !c->first_person && !c->cut);
  bool own = eye_steering() || (opt.controls != CLASSIC && !c->first_person);
  float d = wrap_half(area_heading(&a->m) - c->yaw);
  if (own)
    cam_free(c, d, !strcmp(a->name, "Player"), r);
  else
    c->yaw += clampf(d, -0.05f * r, 0.05f * r);
  if (c->first_person)
    c->pitch = clampf(c->pitch + cam_stick(In.look_y, 0.01f) * r + In.tilt,
                      -EYES, EYES);
  else
    c->pitch += clampf(-c->pitch, -0.05f * r, 0.05f * r);
  /* Looking around is an addition. With classic controls it relaxes as soon as
   * Kit moves. */
  if (!own) c->orbit += In.look_x * 0.02f * r;
  c->top =
      c->cut
          ? top
          : fmaxf(top, c->orbit_pitch - clampf((c->orbit_pitch - top) * 0.5f,
                                               0.002f, 0.02f) *
                                            r); /* where the ceiling gets lower,
                                                   the camera glides down */
  if (!eye_steering())
    c->orbit_pitch = clampf(c->orbit_pitch + In.look_y * 0.01f * r + In.tilt,
                            ORBIT_UP, c->top);
  c->top = fmaxf(c->top, orbit0);
  if (!own && (G.walk_ticks > 2 || c->first_person)) {
    float k = powf(0.75f, r);
    c->orbit = wrap_half(c->orbit) * k;
    c->orbit_pitch *= k;
  }
  if (own_view() || c->drawn) {
    v3 kit = area_eyes(a), none = {0, 0, 0};
    const float full = 5;
    const bool dip = opt.controls == MODERN_BUTTONS && !c->first_person;
    Sight s = {0};
    for (int i = 0; i < (c->cut && dip ? 2 : 1);
         i++) { /* the way to the eye, after a cut also with the drop that is
                   found first */
      m34 far_ = cam_mouse(c, kit, c->yaw + c->orbit, c->orbit_pitch, c->pitch,
                           full, c->drop, none, c->first_person);
      v3 way = sub(far_.t, kit);
      if (c->first_person)
        s.reach = len(way);
      else
        s = cam_sight(c, kit, norm(way), full, dip);
      c->drop =
          c->cut ? s.drop
                 : c->drop +
                       clampf((s.drop - c->drop) * 0.24f, -0.006f, 0.006f) * r;
    }
    if (c->first_person)
      c->dist =
          fminf(s.reach, c->cut ? 0.1f : fmaxf(0.1f, c->dist * 0.5f - 0.05f));
    else if (c->back_out && !c->cut && c->dist < s.goal - 0.05f)
      c->dist =
          fminf(s.goal, c->dist + fmaxf(0.1f, (s.goal - c->dist) * 0.35f));
    else {
      c->back_out = false;
      cam_zoom(c, s, r);
    }
    c->room =
        c->cut || c->first_person ? s.reach : fminf(s.reach, c->room + 0.15f);
    m34 at = cam_mouse(c, kit, c->yaw + c->orbit, c->orbit_pitch, c->pitch,
                       c->dist, c->drop, none, false);
    v3 push = cam_push(at.t, at.x, at.z);
    c->side_off = c->cut ? push : mix(c->side_off, push, 1 - powf(0.75f, r));
    at.t = add(at.t, c->side_off);
    c->m = at;
    c->yaw_lag = c->yaw + c->orbit - yaw0 - In.turn;
    c->pitch_lag = c->pitch - pitch0 - (c->first_person ? In.tilt : 0);
    c->orbit_lag = c->orbit_pitch - orbit0 - (c->first_person ? 0 : In.tilt);
    if (c->cut) {
      c->prev = c->m;
      c->yaw_lag = c->pitch_lag = c->orbit_lag = 0;
      c->dist_prev = c->dist;
      c->drop_prev = c->drop;
      c->side_prev = c->side_off;
      steer_keep(view_yaw() - before);
    }
    c->cut = false;
    c->live = true;
    return;
  }
  m34 rz = m_rotz(c->yaw + c->orbit);
  float op = c->orbit_pitch * (float)(2 * M_PI);
  v3 target = add(a->m.t, V3(0, 0, 0.25f + a->height)),
     eye = add(a->m.t, V3(0, 0, 0.65f + a->height));
  eye = add(eye, m_dir(&rz, V3(0, -5 * cosf(op), 5 * sinf(op))));
  v3 dir = sub(eye, target);
  float full = len(dir), t;
  dir = norm(dir);
  if (own && !c->first_person) {
    const Sight s = cam_sight(c, target, dir, full, false);
    cam_zoom(c, s, r);
    c->room = c->cut ? s.reach : fminf(s.reach, c->room + 0.1f * r);
  } else { /* the original's: as far as the wall at once, and back at the same
              speed everywhere */
    float want = c->first_person ? fmaxf(c->dist - 0.3f * r, 0.1f)
                                 : fminf(c->dist + 0.1f * r, full);
    if (ray_area(NULL, target, dir, 5, &t, NULL)) {
      if (t > 0.1f) t -= 0.1f;
      want = fminf(want, t);
    }
    if (c->cut && !c->first_person)
      want = ray_area(NULL, target, dir, 5, &t, NULL)
                 ? fminf(full, fmaxf(t - 0.1f, 0.1f))
                 : full;
    c->dist = c->room = want;
  }
  eye = mad(target, dir, c->dist);
  v3 back = c->first_person ? mul(m_dir(&rz, V3(0, 1, 0)), -1) : dir,
     right = norm(cross(V3(0, 0, 1), back)), up = cross(back, right);
  if (c->pitch != 0) {
    float p = c->pitch * (float)(2 * M_PI);
    v3 b = add(mul(back, cosf(p)), mul(up, sinf(p)));
    up = cross(b, right);
    back = b;
  }
  v3 push = cam_push(eye, right, back);
  float k = 1 - powf(0.75f, r);
  c->side_off = c->cut ? push : mix(c->side_off, push, k);
  eye = add(eye, c->side_off);
  c->m = (m34){right, up, back, eye};
  if (c->cut) {
    c->prev = c->m;
    steer_keep(view_yaw() - before);
  }
  c->cut = false;
}

/* ---- taps ---- */

static bool prefix(const char *s, const char *p) {
  return !strncmp(s, p, strlen(p));
}
static bool is_item(const char *n) {
  return prefix(n[0] == '^' ? n + 1 : n, "Item_");
}

typedef struct {
  const char *name;
  int node, actor;
  float t;
  v3 p;
} TapHit;
static bool tap_test(v3 o, v3 d, float max, TapHit *h) {
  Hit x;
  bool any = false;
  h->t = max;
  h->actor = -1;
  if (scene_ray(&G.scene, o, d, max, &x)) {
    any = true;
    h->t = x.t;
    h->node = x.node;
    h->name = G.model->nodes[x.node].name;
    h->p = x.p;
  }
  for (int i = 0; i < G.nactor; i++) {
    const Actor *a = G.actors[i];
    if (!strcmp(a->name, "Player")) continue;
    if (ray_actor(a, o, d, h->t, &x)) {
      any = true;
      h->t = x.t;
      h->actor = i;
      h->node = 0;
      h->name = a->name;
      h->p = mad(o, d, x.t);
    }
  }
  return any;
}
void area_pick(float mx, float my, int w, int h, v3 *o, v3 *d) {
  const Cam *c = &G.view;
  float x = 2 * mx / (float)w - 1, y = 1 - 2 * my / (float)h;
  *o = c->eye;
  *d = norm(sub(add(mul(c->right, x / c->px), mul(c->up, y / c->py)), c->back));
}

static char pick_name[80]; /* an item whose AllowPickup function is running */
static void give_item(const char *node) {
  char n[80];
  snprintf(n, sizeof n, "%s", node[0] == '^' ? node + 1 : node);
  char *t = strchr(n, '~');
  if (t) *t = 0;
  lv_set_num(n, lv_num(n) + 1);
  toast_item(n, 1);
  int id = area_node(node);
  scene_mark(&G.scene, id, 0, NF_DRAW | NF_PICK);
}
static bool cb_open; /* a tap or trap callback was started and its end has not
                        been handled */
static void begin_callback(void) {
  Actor *p = actor_find("Player");
  if (p) {
    actor_play(p, 0, false);
    p->tank.anim = -1;
  }
}
static bool run_callback(const char *table, const char *fn) {
  if (!script_has(table, fn)) return false;
  begin_callback();
  cb_open = true;
  script_start(table, fn, NULL);
  return true;
}
static bool tap_name(const char *name) {
  char fn[128];
  if (t_cb.active || G.phase != PH_RUN) return false;
  if (is_item(name)) {
    snprintf(fn, sizeof fn, "%s_AllowPickup", name);
    snprintf(pick_name, sizeof pick_name, "%s", name);
    if (run_callback("Area", fn)) return true; /* continues in area_tick */
    give_item(name);
    pick_name[0] = 0;
  }
  snprintf(fn, sizeof fn, "%s_OnTap", name);
  return run_callback("Area", fn) || is_item(name);
}
bool area_tap_name(const char *n) { return tap_name(n); }
bool area_tap(v3 o, v3 d) {
  TapHit h;
  return tap_test(o, d, 10, &h) && tap_name(h.name);
}

static void pretty(const char *n, char *o, size_t cap) {
  size_t k = 0;
  while (*n && strchr("?^-*", *n)) n++;
  if (prefix(n, "Extra_")) n += 6;
  if (prefix(n, "Item_")) n += 5;
  for (const char *p = n; *p && k + 2 < cap; p++) {
    if (*p == '~') break;
    if (*p >= '0' && *p <= '9') continue;
    if (*p == '_') {
      if (k && o[k - 1] != ' ') o[k++] = ' ';
      continue;
    }
    if (k && *p >= 'A' && *p <= 'Z' && p[-1] >= 'a' && p[-1] <= 'z')
      o[k++] = ' ';
    o[k++] = *p;
  }
  while (k && o[k - 1] == ' ') k--;
  o[k] = 0;
}
static bool target_pos(Target *t) {
  if (t->actor >= 0) {
    t->pos = add(G.actors[t->actor]->m.t, V3(0, 0, 1.1f));
    return true;
  }
  const Node *sh = &G.model->nodes[G.model->nodes[t->node].shape];
  if (!(G.scene.vis[t->node] & NF_PICK)) return false;
  t->pos = m_pt(&G.scene.world[t->node], mul(add(sh->lo, sh->hi), 0.5f));
  return true;
}
/* Everything that reacts to a tap: the scripts' Area["<name>_OnTap"] functions
 * and the items. */
void area_targets(void) {
  G.ntarget = 0;
  G.hover = -1;
  if (!G.model) return;
  for (int pass = 0; pass < 2; pass++)
    for (int r = 0;
         r < (pass ? G.nactor : G.model->nrender) && G.ntarget < MAX_TARGET;
         r++) {
      int id = pass ? 0 : G.model->render[r];
      const char *n = pass ? G.actors[r]->name : G.model->nodes[id].name;
      char fn[128];
      if (pass ? !strcmp(n, "Player") : G.model->nodes[id].type != 0x12)
        continue;
      snprintf(fn, sizeof fn, "%s_OnTap", n);
      if (!script_has("Area", fn) && !(!pass && is_item(n))) continue;
      Target *t = &G.targets[G.ntarget];
      memset(t, 0, sizeof *t);
      t->node = id;
      t->actor = pass ? r : -1;
      snprintf(t->handler, sizeof t->handler, "%s", n);
      if (!target_pos(t)) continue;
      const char *called = gui_name(n);
      if (called)
        snprintf(t->label, sizeof t->label, "%s", called);
      else
        pretty(n, t->label, sizeof t->label);
      G.ntarget++;
    }
}
bool area_fire_target(int i) {
  return i >= 0 && i < G.ntarget && tap_name(G.targets[i].handler);
}

/* What Kit would use if she stood there and looked that way: the nearest thing
 * in front of her, or -1 */
int area_front(v3 at, v3 fwd) {
  int k = -1;
  float best = 1e9f;
  for (int i = 0; i < G.ntarget; i++) {
    v3 v = sub(G.targets[i].pos, at);
    v.z = 0;
    float l = len(v), f = dot(v, fwd);
    if (l > 2.6f || f < 0.35f * l) continue;
    float score = l - f * 0.5f;
    if (score < best) {
      best = score;
      k = i;
    }
  }
  return k;
}
/* What a ray meets first: the number of a target, or -1. t: how far away it is
 */
static int sight(v3 o, v3 d, float max, float *t) {
  TapHit h;
  if (tap_test(o, d, max, &h))
    for (int i = 0; i < G.ntarget; i++)
      if (h.actor >= 0
              ? G.targets[i].actor == h.actor
              : G.targets[i].actor < 0 && G.targets[i].node == h.node) {
        *t = h.t;
        return i;
      }
  return -1;
}
/* A point of the target that can be seen from there: its middle, or else the
 * middle of one of its triangles */
bool area_seen(int target, v3 eye, float max, v3 *at) {
  const Target *g = &G.targets[target];
  float t;
  v3 d = sub(g->pos, eye);
  if (len(d) < max + 0.5f && sight(eye, norm(d), max, &t) == target) {
    *at = mad(eye, norm(d), t);
    return true;
  }
  if (g->actor >= 0) return false;
  const Node *sh = &G.model->nodes[G.model->nodes[g->node].shape];
  const m34 *w = &G.scene.world[g->node];
  int step = 3 * (sh->nvert / 3 / 24 + 1);
  for (int i = 0; i + 2 < sh->nvert; i += step) {
    v3 p = m_pt(
        w, mul(add(add(sh->verts[i].p, sh->verts[i + 1].p), sh->verts[i + 2].p),
               1.f / 3));
    d = sub(p, eye);
    if (len(d) < max && sight(eye, norm(d), max, &t) == target) {
      *at = p;
      return true;
    }
  }
  return false;
}
/* The closer look: what is in the middle of the view, however far away it is
 * and whatever is nearer to Kit. If nothing is, what is almost there. */
static int look_target(void) {
  float t;
  int k = sight(G.cam.m.t, mul(G.cam.m.z, -1), 10, &t);
  if (k >= 0) return k;
  float best = 0.16f;
  v3 p;
  const m34 *c = &G.cam.m;
  float py = (G.proj[5] > 0 ? G.proj[5] : 1.7f) *
             area_zoom(); /* 0.16 of half the height of the picture */
  for (int i = 0; i < G.ntarget; i++) {
    v3 d = sub(G.targets[i].pos, c->t);
    float z = -dot(d, c->z),
          off = z > 0.05f ? hypotf(dot(d, c->x), dot(d, c->y)) * py / z : 9;
    if (off < best && sight(c->t, norm(d), 10, &t) == i) {
      best = off;
      k = i;
    }
  }
  return k;
}
static void hover_update(void) {
  G.hover = -1;
  if (t_cb.active || G.phase != PH_RUN || G.paused) return;
  for (int i = 0; i < G.ntarget; i++) target_pos(&G.targets[i]);
  if (In.pad || own_view())
    G.hover_mouse = false;
  else if (In.mouse_moved)
    G.hover_mouse = true;
  if (G.cam.close) {
    G.hover_pointed = false;
    G.hover = look_target();
    return;
  }
  bool aim = !G.cam.attached && (mouselook() || eye_steering());
  float far_ = 0; /* what is in the middle of the view, from Kit on */
  if (G.hover_mouse || aim) {
    v3 o, d;
    TapHit h;
    float from = 0;
    if (aim) {
      from = fmaxf(0, G.cam.dist - 0.3f);
      d = mul(G.view.back, -1);
      o = mad(G.view.eye, d, from);
    } else
      area_pick(In.mx, In.my, ui_w, ui_h, &o, &d);
    if (tap_test(o, d, 10 - from, &h))
      for (int i = 0; i < G.ntarget; i++)
        if (h.actor >= 0
                ? G.targets[i].actor == h.actor
                : G.targets[i].actor < 0 && G.targets[i].node == h.node) {
          G.hover = i;
          far_ = h.t;
        }
  }
  G.hover_pointed = G.hover >= 0 && G.hover_mouse;
  if (G.hover >= 0 && (!aim || G.cam.first_person || far_ < 2.6f)) return;
  /* Nothing there: offer what Kit is standing in front of. If the camera is
   * behind her, that also comes before something far away. */
  Actor *p = actor_find("Player");
  int k = p ? area_front(p->m.t, p->m.y) : -1;
  if (k >= 0) G.hover = k;
}

/* ---- traps ---- */

static void traps_make(void) {
  G.ntrap = 0;
  G.trap_last = -1;
  for (int r = 0; r < G.model->nrender; r++) {
    int id = G.model->render[r];
    const Node *n = &G.model->nodes[id], *sh = &G.model->nodes[n->shape];
    if (!prefix(n->name, "Trap_")) continue;
    scene_mark(&G.scene, id, 0, NF_DRAW | NF_PICK);
    const char *key = n->name + 5;
    char k[96];
    lua_getglobal(L0, "Traps");
    if (!lua_istable(L0, -1)) {
      lua_pop(L0, 1);
      continue;
    }
    snprintf(k, sizeof k, "%s_Appear", key);
    lua_getfield(L0, -1, k);
    bool on = lua_toboolean(L0, -1) &&
              !(lua_isnumber(L0, -1) && lua_tonumber(L0, -1) == 0);
    lua_pop(L0, 1);
    snprintf(k, sizeof k, "%s_Type", key);
    lua_getfield(L0, -1, k);
    const char *ty = lua_tostring(L0, -1);
    bool code = ty && !strcmp(ty, "Code");
    lua_pop(L0, 1);
    snprintf(k, sizeof k, "%s_Usage", key);
    lua_getfield(L0, -1, k);
    const char *us = lua_tostring(L0, -1);
    int u = -1;
    static const char *names[] = {"Continuous", "NonContinuous", "Once",
                                  "Activate", "ActivateOnce"};
    for (int i = 0; i < 5; i++)
      if (us && !strcmp(us, names[i])) u = i;
    lua_pop(L0, 2);
    if (!on || !code || u < 0 || !sh->nvert) continue;
    if (G.ntrap == MAX_TRAP) {
      wf_log("warning: %s has more than %d traps", G.area, MAX_TRAP);
      break;
    }
    Trap *t = &G.traps[G.ntrap++];
    memset(t, 0, sizeof *t);
    snprintf(t->key, sizeof t->key, "%s", key);
    t->node = id;
    t->usage = u;
    t->last = -9;
    scene_node_world(&G.scene, id, &t->m);
    t->inv = m_inv(&t->m);
    node_box(sh, &t->lo, &t->hi);
  }
}
static int trap_running = -1;
static int trap_run_gen;
static bool in_button_trap(void) {
  Actor *p = actor_find("Player");
  if (!p) return false;
  for (int i = 0; i < G.ntrap; i++)
    if (G.traps[i].usage >= USE_ACTIVATE &&
        in_box(&G.traps[i].inv, G.traps[i].lo, G.traps[i].hi, p->m.t))
      return true;
  return false;
}
static void traps_tick(void) {
  Actor *p = actor_find("Player");
  if (!p) return;
  for (int i = G.ntrap - 1; i >= 0; i--) {
    Trap *t = &G.traps[i];
    if (!in_box(&t->inv, t->lo, t->hi, p->m.t)) continue;
    bool fire = true;
    /* on entering only */
    if (t->usage == USE_NONCONTINUOUS) {
      fire = G.tick - t->last > 1;
      t->last = G.tick;
    }
    if (t->usage == USE_ACTIVATE || t->usage == USE_ACTIVATEONCE)
      fire = In.interact;
    if (!fire) continue;
    char fn[96];
    snprintf(fn, sizeof fn, "%s_OnUse", t->key);
    G.trap_last = i;
    G.trap_count++;
    snprintf(G.trap_key, sizeof G.trap_key, "%s", t->key);
    trap_running = i;
    trap_run_gen = G.trap_gen;
    if (!run_callback("Traps", fn))
      wf_log("warning: trap %s has no OnUse function", t->key);
    return;
  }
}
bool area_idle(void) {
  return G.phase == PH_RUN && !t_cb.active && !cb_open && !G.go &&
         !G.exit_flash;
}
void area_abort(void) {
  script_kill(&t_cb);
  cb_open = false;
  trap_running = -1;
  pick_name[0] = 0;
  G.batching = false;
  dialog_clear();
  for (int i = 0; i < G.nactor; i++) G.actors[i]->ncut = 0;
  if (G.loaded && G.phase != PH_FADEOUT && G.phase != PH_EXIT) G.phase = PH_RUN;
}
static void trap_done(
    void) { /* one-shot traps go away unless the callback replaced the set */
  if (trap_running < 0) return;
  int i = trap_running;
  trap_running = -1;
  if (trap_run_gen != G.trap_gen || i >= G.ntrap) return;
  Trap *t = &G.traps[i];
  t->last = G.tick; /* the clock stood still for it while its script ran */
  if (t->usage == USE_ONCE || t->usage == USE_ACTIVATEONCE)
    memmove(t, t + 1, sizeof *t * (size_t)(--G.ntrap - i));
}

/* ---- birds, dogs and horns ---- */

/* The scripts of a place outdoors fill the table AmbientSounds. One of these
   sounds, any of them, is played again and again; Area.AmbientIntervalMin and
   AmbientIntervalMax say how long the pauses are. The original takes whole
   seconds out of them, so 1.5 means 1. */
/* luck of its own, so that it does not change anything else */
static struct {
  int n;
  double min, range, wait;
  Uint64 luck;
} ambient;
static void ambient_start(void) {
  lua_getglobal(L0, "AmbientSounds");
  ambient.n = lua_istable(L0, -1) ? (int)lua_objlen(L0, -1) : 0;
  lua_pop(L0, 1);
  ambient.min =
      fmax(0, floor(SDL_atof(lua_global_str("Area", "AmbientIntervalMin"))));
  ambient.range =
      fmax(0, floor(SDL_atof(lua_global_str("Area", "AmbientIntervalMax"))) -
                  ambient.min);
  ambient.wait = 0;
  if (!ambient.luck) ambient.luck = SDL_GetTicksNS() | 1;
}
static void ambient_tick(void) {
  if (!ambient.n || (ambient.wait -= TICK_DT) > 0) return;
  lua_getglobal(L0, "AmbientSounds");
  if (lua_istable(L0, -1)) {
    lua_rawgeti(L0, -1, 1 + SDL_rand_r(&ambient.luck, ambient.n));
    if (lua_isnumber(L0, -1)) sound_cue((int)lua_tonumber(L0, -1));
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
  ambient.wait =
      fmax(TICK_DT, ambient.min + ambient.range * SDL_randf_r(&ambient.luck));
}

/* ---- load and unload ---- */

void area_leave(void) {
  for (int i = 0; i < G.nactor; i++) actor_free(G.actors[i]);
  G.nactor = G.ntrap = G.ntarget = 0;
  G.trap_gen++;
  G.hover = -1;
  trap_running = -1;
  pick_name[0] = 0;
  G.batching = false;
  /* the menus go on showing this place */
  if (G.loaded) {
    backdrop_capture();
    sound_leave();
  }
  G.loaded = false;
  cb_open = false;
  G.model = NULL;
  cam_actor = NULL;
  ambient.n = 0;
  ceilings_free();
}
static const char *first_entry(const Model *m) {
  static const char *pre[] = {"Entry01", "Entry", "Spawn_Kit", "Spawn"};
  for (int k = 0; k < COUNT(pre); k++)
    for (int i = 1; i <= m->n; i++)
      if (m->nodes[i].type >= 0x11 && m->nodes[i].type <= 0x14 &&
          prefix(m->nodes[i].name, pre[k]))
        return m->nodes[i].name;
  return NULL;
}
static bool not_saved(void) {
  return lv_num("ExitFlash") != 0 &&
         !strcmp(lv_str("StateNext"), "FailedWrite");
}
static bool load_area(void) {
  char b[256];
  bool back = !strcmp(G.next_entry, "Return");
  area_leave();
  /* now nobody uses the files any more, so all are read again */
  if (G.fresh) {
    G.fresh = false;
    backdrop_drop();
    gfx_forget();
  }
  if (strcmp(G.next_area, "Last") && strcmp(G.next_area, "Return"))
    snprintf(G.area, sizeof G.area, "%s", G.next_area);
  if (strcmp(G.next_entry, "Last") && !back)
    snprintf(G.entry, sizeof G.entry, "%s", G.next_entry);
  lua_newtable(L0);
  lua_setglobal(L0, "Area");
  lua_newtable(L0);
  lua_setglobal(L0, "Traps");
  lua_newtable(L0);
  lua_setglobal(L0, "Dialogs");
  lua_newtable(L0);
  lua_setglobal(L0, "AmbientSounds");
  snprintf(b, sizeof b, "areas/%s", G.area);
  char f[64];
  snprintf(f, sizeof f, "%s.dss", G.area);
  G.model = dss_load(b, f);
  if (!G.model) return false;
  /* The start node has to exist before the location is saved, or a wrong
   * --entry would end up in the save file. */
  if (!dss_find(G.model, G.entry)) {
    const char *e = first_entry(G.model);
    if (G.entry[0])
      wf_log("warning: %s has no node \"%s\", using \"%s\"", G.area, G.entry,
             e ? e : "the origin");
    snprintf(G.entry, sizeof G.entry, "%s", e ? e : "");
    back = false;
  }
  snprintf(b, sizeof b, "LocationSave(\"%s\", \"%s\")", G.area, G.entry);
  script_eval(b);
  if (lv_num("SkipAreaSave") == 0)
    script_eval("SlotSaveInsideFlash(LuaVar.SlotGame)");
  else
    lv_set_num("SkipAreaSave", 0);
  if (not_saved()) return true;
  scene_init(&G.scene, G.model);
  G.loaded = true;
  scene_eval(&G.scene, G.time);
  dialog_clear();
  script_area(G.area);
  script_start("Area", "PreLoad", NULL);
  if (t_cb.active) wf_log("warning: PreLoad of %s waits", G.area);
  G.clear = (Col){(float)lv_num("AreaClearRed3D") / 31.f,
                  (float)lv_num("AreaClearGreen3D") / 31.f,
                  (float)lv_num("AreaClearBlue3D") / 31.f, 1};
  script_area_texts(G.area);
  int cam = dss_find(G.model, "Camera_Default");
  static const float def[16] = {1.7f, 0, 0,       0,  0, 2.27f, 0,     0,
                                0,    0, -1.002f, -1, 0, 0,     -0.2f, 0};
  memcpy(
      G.proj,
      cam && G.model->nodes[cam].type == 0xA0 ? G.model->nodes[cam].proj : def,
      sizeof G.proj);
  memset(&G.cam, 0, sizeof G.cam);
  G.cam.dist = 5;
  G.cam.m = m_id();
  m34 at = m_id();
  int en = area_node(G.entry);
  if (en) scene_node_world(&G.scene, en, &at);
  if (back && G.have_saved) at = G.saved_player;
  const char *pl = lv_str("PlayerActor");
  if (!actor_add(pl[0] ? pl : "Kit", "Player", &at)) return false;
  cam_follow("Player");
  traps_make();
  ambient_start();
  for (int i = 1; i <= G.model->n; i++)
    if (G.model->nodes[i].type == 0x12 && G.model->nodes[i].name[0] == '-')
      scene_mark(&G.scene, i, 0, NF_PICK);
  scene_eval(&G.scene, G.time);
  area_targets();
  ceilings_make();
  gui_ready(G.area);
  wf_log("area %s, entry %s: %d nodes, %d traps, %d tap targets", G.area,
         G.entry, G.model->n, G.ntrap, G.ntarget);
  return true;
}

void area_enter(void) {
  snprintf(G.next_area, sizeof G.next_area, "%s", lv_str("AreaNext"));
  snprintf(G.next_entry, sizeof G.next_entry, "%s", lv_str("EntryNext"));
  G.phase = PH_LOAD;
  G.fade = 1;
  G.exit_flash = false;
  G.go = false;
  G.paused = false;
}
/* F5: the same place again with its files as they are now. Kit stays where she
 * is, unless a script is just running. */
void area_again(void) {
  if (G.phase == PH_OFF) return;
  G.fresh = true;
  if (G.phase == PH_RUN && !t_cb.active)
    area_go(G.area, "Return");
  else {
    char a[48], e[48];
    snprintf(a, sizeof a, "%s", G.area);
    snprintf(e, sizeof e, "%s", G.entry);
    screen_goto(a, e, NULL);
  }
}
void area_go(const char *area, const char *entry) {
  if (!area[0] || !entry[0]) return;
  snprintf(G.next_area, sizeof G.next_area, "%s", area);
  snprintf(G.next_entry, sizeof G.next_entry, "%s", entry);
  G.go = true;
}

/* ---- update ---- */

static void actors_tick(void) {
  for (int i = 0; i < G.nactor; i++) {
    Actor *a = G.actors[i];
    a->prev = a->m;
    a->turn_vis_prev = a->turn_vis;
    a->turn_vis *= 0.62f;
    if (fabsf(a->turn_vis) < 0.002f) a->turn_vis = 0;
  }
  for (int i = 0; i < G.nactor && !G.batching; i++)
    cut_actor(G.actors[i], false);
  for (int guard = 0; guard < 64 && !cut_busy() &&
                      (t_cb.active ? t_cb.wait == W_CUT : t_main.wait == W_CUT);
       guard++)
    script_wake(W_CUT);
}
static void player_tick(void) {
  Actor *p = actor_find("Player");
  if (!p) return;
  /* a fresh controller after every callback */
  if (p->tank.anim < 0) {
    tank_init(&p->tank, &p->m);
    p->turn_vis = p->turn_vis_prev = 0;
  }
  TankInput in = {In.up, In.down, In.left, In.right, In.run, In.ax, In.ay};
  TankParams tp = {p->rotate, p->walk, p->run, p->reverse, p->slowdown};
  TankAnim k =
      !eye_steering() && (opt.controls == CLASSIC || G.cam.first_person)
          ? tank_tick(&p->tank, &p->m, &tp, &in, TICK_R, ray_kit, p)
          : steer_tick(p, &tp);
  static const char *names[] = {"Stand", "Walk", "Run", "Reverse", "Turn"};
  static const u8 fall[] = {TA_STAND, TA_STAND, TA_WALK, TA_WALK, TA_STAND};
  G.walk_ticks = k == TA_STAND ? 0 : G.walk_ticks + 1;
  int an = actor_anim(p, names[k]);
  while (an < 0 && k != TA_STAND) {
    k = fall[k];
    an = actor_anim(p, names[k]);
  }
  p->tank.anim = an < 0 ? 0 : an;
  actor_play(p, p->tank.anim, false);
}

static bool
    tidy; /* the scripts of the last place are still in the memory of Lua. They
             go little by little, or it would take another moment of black. */
void area_tick(void) {
  if (tidy && lua_gc(L0, LUA_GCSTEP, 64)) tidy = false;
  if (G.phase == PH_OFF) return;
  if (G.phase == PH_LOAD) {
    G.go = false;
    lv_set_num("ExitFlash", 0);
    const int was = prof(P_LOADING);
    const bool there = load_area();
    prof(was);
    if (!there) {
      wf_log("warning: area %s could not be loaded", G.next_area);
      screen_lost(G.area);
      area_leave();
      lv_set_str("StateNext", "MainMenu");
      G.phase = PH_OFF;
      script_wake(W_SCREEN);
      return;
    }
    /* main.lua shows Failure now. Nothing of the area has run yet, and the same
     * way in is used again afterwards. */
    if (not_saved()) {
      area_leave();
      lv_set_str("AreaNext", G.next_area);
      lv_set_str("EntryNext", G.next_entry);
      G.phase = PH_OFF;
      script_wake(W_SCREEN);
      return;
    }
    script_start("Area", "OnLoad", NULL);
    G.phase = PH_ONLOAD;
    G.fade_target = 1;
  }
  if (G.paused) return;
  G.tick++;
  G.time += TICK_DT;
  steer.held =
      In.up || In.down || In.left || In.right || In.ax != 0 || In.ay != 0
          ? steer.held + 1
          : 0;
  if (G.fade != G.fade_target) {
    G.fade += clampf(G.fade_target - G.fade, -G.fade_step, G.fade_step);
    if (G.fade == G.fade_target) script_wake(W_FADE);
  }
  Wait w = t_cb.wait;
  script_tick();
  actors_tick();
  if (G.phase >= PH_FADEIN) ambient_tick();
  if (t_cb.active && w == W_KEY && (In.advance || In.click)) script_wake(W_KEY);
  scene_eval(&G.scene, G.time);
  if (cb_open && !t_cb.active) { /* a callback ended */
    cb_open = false;
    trap_done();
    area_targets();
    if (pick_name[0]) {
      char n[80];
      snprintf(n, sizeof n, "%s", pick_name);
      pick_name[0] = 0;
      if (t_cb.result) give_item(n); /* AllowPickup said yes */
      char fn[128];
      snprintf(fn, sizeof fn, "%s_OnTap", n);
      if (G.phase == PH_RUN) run_callback("Area", fn);
    }
  }
  switch (G.phase) {
    case PH_ONLOAD:
      /* A script that waits in OnLoad has to be visible. */
      if (t_cb.active && t_cb.wait == W_DIALOG) {
        G.fade_target = 0;
        G.fade_step = 1 / (5 / TICK_R);
      }
      if (!t_cb.active) {
        char b[96];
        snprintf(b, sizeof b, "AreaInit(\"%s\")", G.area);
        script_eval(b);
        area_targets();
        G.phase = PH_FADEIN;
        G.fade_target = 0;
        G.fade_step = 1 / (5 / TICK_R);
        G.cam.cut = true;
        /* Now everybody is here. What only the last place needed can go; Kit
         * and people who are in both places have stayed loaded. */
        backdrop_drop();
        gfx_sweep();
        tidy = true;
      }
      break;
    case PH_FADEIN:
      if (G.fade == 0) {
        script_start("Area", "PostLoad", NULL);
        G.phase = PH_POSTLOAD;
      }
      break; /* no begin_callback(): nobody steers Kit yet, and a clip from
                OnLoad or PostLoad has to stay */
    case PH_POSTLOAD:
      if (!t_cb.active) {
        lv_set_num("ConfrontationEnding", 0);
        lv_set_num("QuestionEnding", 0);
        area_targets();
        G.phase = PH_RUN;
        Actor *p = actor_find("Player");
        if (p) p->tank.anim = -1;
      }
      break;
    case PH_RUN:
      if (!t_cb.active && !G.go && !G.exit_flash) {
        player_tick();
        if (In.click && G.hover_mouse) {
          v3 o, d;
          area_pick(In.mx, In.my, ui_w, ui_h, &o, &d);
          area_tap(o, d);
        } else if (G.cam.close && G.hover >= 0 &&
                   /* also where the button belongs to a trap */
                   (In.interact ||
                    (In.click && opt.controls != MODERN_BUTTONS))) {
          In.interact = false;
          area_fire_target(G.hover);
        } else if (In.interact && !in_button_trap())
          area_fire_target(G.hover);
        if (!t_cb.active) traps_tick();
      }
      break;
    case PH_FADEOUT:
      if (G.fade < 1) break;
      G.phase = PH_EXIT;
      script_start("Area", "OnExit", NULL);
      break;
    case PH_EXIT:
      if (t_cb.active) break;
      {
        char b[96];
        snprintf(b, sizeof b, "AreaDeinit(\"%s\")", G.area);
        script_eval(b);
      }
      lv_set_num("ConfrontationStarting", 0);
      {
        Actor *p = actor_find("Player");
        if (p) {
          G.saved_player = p->m;
          G.have_saved = true;
        }
      }
      if (G.exit_flash) {
        G.phase = PH_OFF;
        G.exit_flash = false;
        area_leave();
        script_wake(W_SCREEN);
        return;
      }
      G.phase = PH_LOAD;
      return;
    default:
      break;
  }
  if (G.phase == PH_RUN && !t_cb.active) {
    if (lv_num("ExitFlash") != 0) G.exit_flash = true;
    if (G.exit_flash || G.go) {
      G.phase = PH_FADEOUT;
      G.fade_target = 1;
      G.fade_step = 1 / (5 / TICK_R);
      begin_callback();
    }
  }
  cam_tick(TICK_R);
  hover_update();
}

/* ---- drawing ---- */

typedef struct {
  v3 *pos, *nrm;
  int cap;
} PoseBuf;
static PoseBuf pose_buf[MAX_ACTOR * 2][2];

/* First the bones, then the mesh on them, which is by far the larger part of
 * the work */
static void pose(Actor *a, int clip, double t, const m34 *am) {
  const int was = prof(P_ANIMATION);
  Scene *s = &a->anims[clip].scene;
  m34 r = *am;
  r.t = V3(0, 0, 0);
  r = m_inv(&r);
  s->cam_right = m_dir(&r, G.view.right);
  s->cam_up = m_dir(&r, G.view.up);
  s->cam_back = m_dir(&r, G.view.back);
  scene_eval(s, t);
  prof(was);
}
/* The points of a skin, if the processor has to work them out */
static void skin_points(const Scene *s, SkinPose *p, PoseBuf *b) {
  if (p->pos) return;
  const Node *sh = &s->model->nodes[s->model->nodes[p->node].shape];
  if (sh->nskin > b->cap) {
    b->cap = sh->nskin;
    b->pos = realloc(b->pos, sizeof(v3) * (size_t)b->cap);
    b->nrm = realloc(b->nrm, sizeof(v3) * (size_t)b->cap);
  }
  scene_skin(s, sh, b->pos, b->nrm);
  p->pos = b->pos;
  p->nrm = b->nrm;
}
static int skins(Actor *a, int clip, SkinPose *out, PoseBuf (*buf)[2],
                 int side) {
  const int was = prof(P_ANIMATION);
  const Scene *s = &a->anims[clip].scene;
  const Model *m = s->model;
  int n = 0;
  for (int i = 0; i < m->nrender && n < 2; i++) {
    const Node *sh = &m->nodes[m->nodes[m->render[i]].shape];
    if (sh->type != 0x74 || !(s->vis[m->render[i]] & NF_DRAW)) continue;
    out[n] = (SkinPose){.node = m->render[i]};
    if (G.trace || !gfx_moves(m, sh)) skin_points(s, &out[n], &buf[n][side]);
    n++;
  }
  prof(was);
  return n;
}
/* ---- shadows ---- */

/* The part of a polygon with u or v (along) not below 0 or not above 1 (upper)
 */
static int cut_off(const Vert *in, int n, Vert *out, bool along, bool upper) {
  int k = 0;
  for (int i = 0; i < n; i++) {
    const Vert *a = &in[i], *b = &in[(i + 1) % n];
    float x = along ? a->v : a->u, y = along ? b->v : b->u;
    if (upper) {
      x = 1 - x;
      y = 1 - y;
    }
    if (x >= 0) out[k++] = *a;
    if ((x >= 0) != (y >= 0)) {
      float t = x / (x - y);
      Vert *o = &out[k++];
      *o = *a;
      o->p = mix(a->p, b->p, t);
      o->u = mixf(a->u, b->u, t);
      o->v = mixf(a->v, b->v, t);
    }
  }
  return k;
}
/* two boxes */
static bool apart(v3 lo, v3 hi, v3 lo2, v3 hi2) {
  return lo2.x > hi.x || lo2.y > hi.y || lo2.z > hi.z || hi2.x < lo.x ||
         hi2.y < lo.y || hi2.z < lo.z;
}
/* Whether three points lie on the outer side of one face of a box */
static bool outside(v3 lo, v3 hi, v3 a, v3 b, v3 c) {
  return (a.x < lo.x && b.x < lo.x && c.x < lo.x) ||
         (a.y < lo.y && b.y < lo.y && c.y < lo.y) ||
         (a.z < lo.z && b.z < lo.z && c.z < lo.z) ||
         (a.x > hi.x && b.x > hi.x && c.x > hi.x) ||
         (a.y > hi.y && b.y > hi.y && c.y > hi.y) ||
         (a.z > hi.z && b.z > hi.z && c.z > hi.z);
}
/* The meshes that shadows can fall on, with their boxes in the world: found
 * once for each frame, and not again for every character */
typedef struct {
  v3 lo, hi;
  int node;
} Floor;
static Floor *floors;
static int nfloor,
    *under; /* under: the nodes below the character in question */
static void find_floors(void) {
  static int cap;
  const Scene *s = &G.scene;
  const Model *m = s->model;
  nfloor = 0;
  if (m->nrender > cap) {
    cap = m->nrender;
    floors = realloc(floors, sizeof *floors * (size_t)cap);
    under = realloc(under, sizeof *under * (size_t)cap);
  }
  for (int k = 0; k < m->nrender; k++) {
    const int id = m->render[k];
    const Node *sh = &m->nodes[m->nodes[id].shape];
    if (!(s->vis[id] & NF_DRAW) || !sh->nvert || sh->type == 0x74) continue;
    const m34 *o = &s->world[id];
    const v3 c = m_pt(o, mul(add(sh->lo, sh->hi), 0.5f)),
             h = mul(sub(sh->hi, sh->lo), 0.5f);
    const v3 r = V3(
        fabsf(o->x.x) * h.x + fabsf(o->y.x) * h.y + fabsf(o->z.x) * h.z + 0.01f,
        fabsf(o->x.y) * h.x + fabsf(o->y.y) * h.y + fabsf(o->z.y) * h.z + 0.01f,
        fabsf(o->x.z) * h.x + fabsf(o->y.z) * h.y + fabsf(o->z.z) * h.z +
            0.01f);
    floors[nfloor++] = (Floor){sub(c, r), add(c, r), id};
  }
}
/* Most characters stand still, so a shadow is kept until its character or a
   floor below it moves. It is made anew each second all the same, because the
   picture of a floor can change, and nothing falls on a translucent one. */
enum { SPOT_FLOORS = 8, SPOT_FRAMES = 60 };
typedef struct {
  const Model *m;
  v3 at;
  float size, strong;
  int n, cap, left, nfloor;
  Vert *v;
  struct {
    int node;
    m34 w;
  } floor[SPOT_FLOORS];
} Spot;
static bool spot_fits(Spot *p, const Scene *s, v3 at, float size, float strong,
                      int nunder) {
  const v3 d = sub(at, p->at);
  if (p->m != s->model || --p->left <= 0 || p->nfloor != nunder ||
      p->size != size || p->strong != strong || dot(d, d) > 1e-8f)
    return false;
  for (int i = 0; i < nunder; i++)
    if (p->floor[i].node != under[i] ||
        memcmp(&p->floor[i].w, &s->world[under[i]], sizeof(m34)))
      return false;
  return true;
}
static void spot_keep(Spot *p, const Scene *s, v3 at, float size, float strong,
                      int nunder, const Vert *v, int n) {
  p->m = nunder > SPOT_FLOORS ? NULL : s->model;
  if (!p->m) return;
  p->at = at;
  p->size = size;
  p->strong = strong;
  p->left = SPOT_FRAMES;
  p->nfloor = nunder;
  for (int i = 0; i < nunder; i++) {
    p->floor[i].node = under[i];
    p->floor[i].w = s->world[under[i]];
  }
  if (n > p->cap) {
    p->cap = n;
    p->v = realloc(p->v, sizeof *v * (size_t)n);
  }
  p->n = n;
  if (n) memcpy(p->v, v, sizeof *v * (size_t)n);
}
/* A soft spot under a character: one picture, laid onto the floor as it is
   drawn. The triangles around the feet are cut to a square, so the spot follows
   steps and slopes and ends where the floor ends. It gets weaker towards what
   lies deeper. */
static void draw_shadow(int i_actor, v3 at, float alpha) {
  static Spot spots[MAX_ACTOR];
  Spot *kept = &spots[i_actor];
  const Actor *a = G.actors[i_actor];
  const Shadow *w = gui_shadow();
  const Scene *s = &G.scene;
  const Model *m = s->model;
  if (!w || a->breadth <= 0) return;
  enum { MAX = 1536 };
  static Vert out[MAX];
  int n = 0;
  float size = a->breadth * w->size, r = size / 2;
  const float above = 0.25f, below = 0.5f, lift = 0.005f;
  const float rise =
      7.6f * r; /* how far the steepest floor that is taken below, 0.35, goes up
                   or down from one corner of the square to the other */
  const Tex spot = ui_image(w->src);
  m34 feet = m_id();
  feet.t = at;
  if (!gfx_in_view(&feet, V3(-r, -r, -below - rise),
                   V3(r, r, above + lift + rise)))
    return;
  const v3 from = V3(at.x - r, at.y - r, at.z - below),
           to = V3(at.x + r, at.y + r, at.z + above);
  int nunder = 0;
  for (int k = 0; k < nfloor; k++)
    if (!apart(from, to, floors[k].lo, floors[k].hi))
      under[nunder++] = floors[k].node;
  if (spot_fits(kept, s, at, size, w->strength * alpha, nunder)) {
    if (kept->n) gfx_decal(spot, kept->v, kept->n);
    return;
  }
  for (int k = 0; k < nunder; k++) {
    const int id = under[k];
    const Node *nd = &m->nodes[id], *sh = &m->nodes[nd->shape];
    /* The space around the feet as a box in the space of the mesh: cheaper than
     * moving every triangle into the world */
    const m34 *o = &s->world[id], b = m_inv(o);
    const float z = (above + below) / 2;
    v3 c = m_pt(&b, V3(at.x, at.y, at.z + above - z));
    v3 h = V3(r * (fabsf(b.x.x) + fabsf(b.y.x)) + z * fabsf(b.z.x),
              r * (fabsf(b.x.y) + fabsf(b.y.y)) + z * fabsf(b.z.y),
              r * (fabsf(b.x.z) + fabsf(b.y.z)) + z * fabsf(b.z.z)),
       lo = sub(c, h), hi = add(c, h);
    if (apart(lo, hi, sh->lo, sh->hi)) continue;
    float side = dot(cross(o->x, o->y), o->z) < 0
                     ? -1.f
                     : 1.f; /* a mirrored matrix flips the front */
    for (int g = 0; g < sh->ngroup; g++) {
      const Group *gr = &sh->groups[g];
      if (!gr->count ||
          gfx_see_through(m, dss_material(m, nd->mat, gr->mat, s->time)))
        continue;
      for (int i = gr->first; i + 2 < gr->first + gr->count; i += 3) {
        const Bounds *bx = &sh->boxes[gr->at + (i - gr->first) / BOX_CORNERS];
        if ((i - gr->first) % BOX_CORNERS == 0 &&
            apart(lo, hi, bx->lo, bx->hi)) {
          i += BOX_CORNERS - 3;
          continue;
        }
        const Vert *t = &sh->verts[i];
        if (outside(lo, hi, t[0].p, t[1].p, t[2].p)) continue;
        Vert p[2][10];
        int q = 3;
        v3 x[3];
        for (int j = 0; j < 3; j++) x[j] = m_pt(o, t[j].p);
        v3 up = cross(sub(x[1], x[0]), sub(x[2], x[0]));
        if (up.z * side < 0.35f * len(up)) continue; /* walls and ceilings */
        for (int j = 0; j < 3; j++)
          p[0][j] = (Vert){.p = x[j],
                           .u = (x[j].x - at.x) / size + 0.5f,
                           .v = 0.5f - (x[j].y - at.y) / size,
                           .c = {255, 255, 255}};
        for (int e = 0; e < 4 && q; e++)
          q = cut_off(p[e & 1], q, p[~e & 1], e > 1, e & 1);
        float low = 1e9f, high = -1e9f;
        for (int j = 0; j < q; j++) {
          low = fminf(low, p[0][j].p.z - at.z);
          high = fmaxf(high, p[0][j].p.z - at.z);
        }
        if (q < 3 || low > above || high < -below) continue;
        for (int j = 0; j < q; j++) {
          Vert *v = &p[0][j];
          v->c[3] = (u8)(255 * w->strength * alpha *
                         clampf((v->p.z - at.z + below) / 0.35f, 0, 1));
          v->p.z += lift;
        }
        for (int j = 2; j < q && n + 3 <= MAX; j++) {
          out[n++] = p[0][0];
          out[n++] = p[0][j - 1];
          out[n++] = p[0][j];
        }
      }
    }
  }
  spot_keep(kept, s, at, size, w->strength * alpha, nunder, out, n);
  if (n) gfx_decal(spot, out, n);
}

#define FADE_TIME 0.16
static void draw_actor(int i, float alpha) {
  Actor *a = G.actors[i];
  SkinPose p[2], q[2];
  double rt = G.render_time;
  m34 m = m_lerp_rigid(&a->prev, &a->m, G.alpha),
      rz = m_rotz(mixf(a->turn_vis_prev, a->turn_vis, G.alpha));
  m = m_mul(&m, &rz);
  draw_shadow(i, m.t, alpha);
  const Model *mn = a->anims[a->cur].model,
              *mo = a->old >= 0 ? a->anims[a->old].model : mn;
  const double f = (rt - a->fade_from) / FADE_TIME;
  const bool fades = f >= 0 && f < 1 && mo != mn;
  pose(a, a->cur, clip_time(a, a->cur, a->start, a->once, rt), &m);
  if (fades)
    pose(a, a->old, clip_time(a, a->old, a->old_start, a->old_once, rt), &m);
  /* The mesh is left out if it is outside the view. Not the bones: taps and
   * collisions ask for them. */
  v3 lo = V3(1e9f, 1e9f, 1e9f), hi = V3(-1e9f, -1e9f, -1e9f);
  scene_skin_box(&a->anims[a->cur].scene, &lo, &hi);
  if (fades) scene_skin_box(&a->anims[a->old].scene, &lo, &hi);
  const int n = G.trace || gfx_in_view(&m, lo, hi)
                    ? skins(a, a->cur, p, &pose_buf[i * 2], 0)
                    : 0;
  if (n && fades) { /* every clip is its own model with the same mesh, so poses
                       can be blended: bone by bone if both hang the points on
                       them in the same way, and otherwise point by point */
    const int k = skins(a, a->old, q, &pose_buf[i * 2], 1);
    const float s = (float)(f * f * (3 - 2 * f));
    const Scene *now = &a->anims[a->cur].scene, *was = &a->anims[a->old].scene;
    static m34 bones[2][SKIN_BONES];
    for (int j = 0; j < n && j < k; j++) {
      const Node *x = &mn->nodes[mn->nodes[p[j].node].shape],
                 *y = &mo->nodes[mo->nodes[q[j].node].shape];
      if (!dss_same_skin(x, y)) continue;
      if (!p[j].pos && !q[j].pos && dss_same_points(x, y)) {
        for (int b = 0; b < x->nbone; b++) {
          const m34 *o = &was->world[y->bones[b].bone],
                    *w = &now->world[x->bones[b].bone];
          bones[j][b] = (m34){mix(o->x, w->x, s), mix(o->y, w->y, s),
                              mix(o->z, w->z, s), mix(o->t, w->t, s)};
        }
        p[j].bones = bones[j];
        continue;
      }
      skin_points(now, &p[j], &pose_buf[i * 2 + j][0]);
      skin_points(was, &q[j], &pose_buf[i * 2 + j][1]);
      for (int v = 0; v < x->nskin; v++) {
        p[j].pos[v] = mix(q[j].pos[v], p[j].pos[v], s);
        p[j].nrm[v] = norm(mix(q[j].nrm[v], p[j].nrm[v], s));
      }
    }
  }
  if (G.trace && a == cam_actor && n) {
    v3 v = p[0].pos[mn->nodes[mn->nodes[p[0].node].shape].corner[G.trace]],
       c = G.view.eye;
    printf("frame %.5f %d  %.5f %.5f %.5f  %.5f %.5f %.5f  %.5f %.5f %.5f %s\n",
           rt, G.tick, m.t.x, m.t.y, m.t.z, c.x, c.y, c.z, v.x, v.y, v.z,
           a->anims[a->cur].name);
  }
  gfx_scene(&a->anims[a->cur].scene, &m, p, n, NULL, alpha);
}

/* ---- people in the menus ---- */

/* A character who stands in no place, for the element <actor>. She is loaded
 * when she is first shown, and goes in the first frame without her. */
static struct {
  Actor *a;
  char type[48], clip[24];
  double t;
  bool used, missing;
} figs[4];
bool figure_draw(const char *type, const char *clip, float turn, float x0,
                 float y0, float x1, float y1) {
  int k = -1;
  for (int i = 0; i < COUNT(figs); i++)
    if (figs[i].type[0] && !strcmp(figs[i].type, type) &&
        !strcmp(figs[i].clip, clip))
      k = i;
    else if (!figs[i].type[0] && k < 0)
      k = i;
  if (k < 0 || x1 - x0 < 2 || y1 - y0 < 2) return false;
  m34 id = m_id();
  if (!figs[k].type[0]) {
    snprintf(figs[k].type, sizeof figs[k].type, "%s", type);
    snprintf(figs[k].clip, sizeof figs[k].clip, "%s", clip);
    figs[k].t = 0;
    figs[k].a = actor_make(type, type, &id, clip);
    figs[k].missing = !figs[k].a;
  }
  figs[k].used = true;
  if (figs[k].missing) return false;
  /* The feet stand at the lower edge with a little room for the shadow, and
   * there is some air above the head. The camera is far away, so that nothing
   * looks bent. */
  Actor *a = figs[k].a;
  const Cam view = G.view;
  Cam cam;
  const float high = a->height * 1.32f, far = 7, tilt = 0.09f,
              aspect = (x1 - x0) / (y1 - y0), py = 2 * far / high;
  const v3 look = V3(0, 0, high * 0.42f);
  m34 c;
  c.z = norm(V3(0, 1, tilt));
  c.x = norm(cross(V3(0, 0, 1), c.z));
  c.y = cross(c.z, c.x);
  c.t = add(look, mul(c.z, far));
  const float proj[16] = {[0] = py / aspect, [5] = py, [10] = -1, [11] = -1};
  gfx_view_begin(x0, y0, x1, y1);
  gfx_camera(&cam, &c, proj, aspect, 0);
  gfx_set_camera(&cam);
  G.view = cam;
  const Shadow *w = gui_shadow();
  if (w) { /* on a floor that nobody sees */
    const float r = a->breadth * w->size / 2;
    Vert v[6];
    static const s8 at[6][2] = {{-1, -1}, {1, -1}, {1, 1},
                                {-1, -1}, {1, 1},  {-1, 1}};
    for (int i = 0; i < 6; i++)
      v[i] = (Vert){.p = V3((float)at[i][0] * r, (float)at[i][1] * r, 0),
                    .u = (float)at[i][0] * 0.5f + 0.5f,
                    .v = 0.5f - (float)at[i][1] * 0.5f,
                    .c = {255, 255, 255, (u8)(255 * w->strength)}};
    gfx_decal(ui_image(w->src), v, 6);
  }
  static PoseBuf buf[COUNT(figs)][2][2];
  SkinPose p[2];
  const m34 m = m_rotz(turn);
  pose(a, 0, figs[k].t, &m);
  const int np = skins(a, 0, p, buf[k], 0);
  gfx_scene(&a->anims[0].scene, &m, p, np, NULL, 1);
  gfx_flush3d();
  gfx_view_end();
  G.view = view;
  return true;
}
void figures_sweep(float dt) { /* once after each frame */
  bool gone = false;
  for (int i = 0; i < COUNT(figs); i++) {
    if (figs[i].used) {
      figs[i].used = false;
      figs[i].t += dt;
    } else if (figs[i].type[0]) {
      if (figs[i].a) {
        actor_free(figs[i].a);
        gone = true;
      }
      memset(&figs[i], 0, sizeof figs[i]);
    }
  }
  if (gone) gfx_sweep();
}

void area_render(int w, int h, float alpha, float turn, float tilt) {
  gfx_begin(w, h, G.loaded ? G.clear : (Col){0, 0, 0, 1});
  if (!G.loaded) return;
  G.alpha = alpha;
  G.render_time = G.time - TICK_DT * (1 - alpha);
  m34 id = m_id(), cm = G.cam.live && !G.cam.attached && cam_actor
                            ? cam_live(alpha, turn, tilt)
                            : m_lerp_rigid(&G.cam.prev, &G.cam.m, alpha);
  float pr[16], zoom = zoom_at(mixf(G.cam.zoom_prev, G.cam.zoom, alpha));
  memcpy(pr, G.proj, sizeof pr);
  if (zoom > 1) {
    pr[0] = (pr[0] > 0 ? pr[0] : 1.3f) * zoom;
    pr[5] = (pr[5] > 0 ? pr[5] : 1.7f) * zoom;
  }
  gfx_camera(&G.view, &cm, pr, (float)w / (float)h,
             G.cam.attached ? 0 : gui_near());
  gfx_set_camera(
      &G.view); /* the cameras of the scripts stay as they were placed */
  G.scene.cam_right = G.view.right;
  G.scene.cam_up = G.view.up;
  G.scene.cam_back = G.view.back;
  scene_eval(&G.scene, G.render_time);
  static Col *over;
  static int cap;
  if (G.model->n + 1 > cap) {
    cap = G.model->n + 1;
    over = realloc(over, sizeof *over * (size_t)cap);
  }
  memset(over, 0, sizeof *over * (size_t)(G.model->n + 1));
  /* Items pulse as in the original: a 2 s triangle wave up to half strength,
   * with two alternating colours. */
  double t = G.render_time;
  float tri = 1 - fabsf((float)(fmod(t, 2.0) - 1));
  bool second = fmod(t, 4.0) >= 2;
  for (int r = 0; r < G.model->nrender; r++) {
    int n = G.model->render[r];
    if (is_item(G.model->nodes[n].name))
      over[n] = second ? (Col){1, 1, 0.8f, tri * 0.5f}
                       : (Col){1, 0.8f, 0.25f, tri * 0.5f};
  }
  if (G.hover >= 0 && G.hover < G.ntarget && G.targets[G.hover].actor < 0 &&
      opt.highlight) {
    Col *o = &over[G.targets[G.hover].node];
    if (o->a < 0.22f) *o = (Col){1, 0.9f, 0.6f, 0.22f};
  }
  gfx_scene(&G.scene, &id, NULL, 0, over, 1);
  find_floors();
  for (int i = 0; i < G.nactor; i++) { /* the followed actor fades when a wall
                                          pushes the camera up to it */
    float a =
        G.actors[i] == cam_actor && !G.cam.attached
            ? clampf((len(sub(G.view.eye,
                              add(G.actors[i]->m.t,
                                  V3(0, 0, G.actors[i]->height + 0.25f)))) -
                      0.9f) /
                         0.7f,
                     0, 1)
            : 1;
    if (a > 0) draw_actor(i, a);
  }
  gfx_flush3d();
  if (G.show_traps) area_debug_draw();
}
void area_debug_draw(void) {
  for (int i = 0; i < G.ntrap; i++)
    gfx_wire_box(
        &G.traps[i].m, G.traps[i].lo, G.traps[i].hi,
        i == G.trap_last ? (Col){1, 0.3f, 0.2f, 1} : (Col){0.3f, 1, 0.4f, 1});
  for (int i = 0; i < G.ntarget; i++)
    if (G.targets[i].actor < 0) {
      const Node *sh = &G.model->nodes[G.model->nodes[G.targets[i].node].shape];
      gfx_wire_box(&G.scene.world[G.targets[i].node], sh->lo, sh->hi,
                   i == G.hover ? (Col){1, 1, 1, 1} : (Col){1, 0.8f, 0.3f, 1});
    }
}
