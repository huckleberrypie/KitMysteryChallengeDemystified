/* The automated player. It plays from a list of steps (tests/play, see the
   README there) with nothing but a controller: it walks to people, things and
   doors, presses A, and works the menus with the D-pad. So a step can only
   succeed if somebody with a controller could do it too. If a step cannot be
   done, the program says which one and why, and stops. */
#include "play.h"
#include "ui.h"
#include "gui.h"
#include "mods.h"
#include <SDL3/SDL.h>
#include <stdarg.h>

/* ---- the steps ---- */

typedef struct {
  char file[32], word[16], what[512];
  int line;
} Step;
typedef struct {
  char from[24], trap[32], to[24];
} Door;
static Step *steps;
static int nstep, now;
static Door doors[128];
static int ndoor;
static bool over, failed;
static int
    last_line; /* of the conversations that were there when the step began */
/* the state of the current step */
static struct {
  int t, quiet, wait, n;
  bool begun, acted, pressed;
  char area[48], first[256], seen[1024];
  int presses, dir, tabs;
} at;
/* the way that Kit is going */
static struct {
  bool on;
  int ticks, stuck, tries;
  v3 last, best;
} walk;
static struct {
  int taps, doors, choices;
  float walked;
  double from;
  char case_[32];
  int notes, backs;
} sum;

static char *trim(char *s) {
  while (*s == ' ' || *s == '\t') s++;
  char *e = s + strlen(s);
  while (e > s && strchr(" \t\r\n", e[-1])) *--e = 0;
  return s;
}
static void read_doors(const char *path) {
  char *d = SDL_LoadFile(path, NULL), *save = NULL;
  if (!d)
    wf_fatal("%s could not be read. It says where each door leads.", path);
  for (char *l = SDL_strtok_r(d, "\n", &save); l;
       l = SDL_strtok_r(NULL, "\n", &save)) {
    Door o;
    char *h = strchr(l, '#');
    if (h) *h = 0;
    if (ndoor < COUNT(doors) &&
        SDL_sscanf(l, "%23s %31s %23s", o.from, o.trap, o.to) == 3)
      doors[ndoor++] = o;
  }
  SDL_free(d);
}
void play_load(const char *path) {
  char *d = SDL_LoadFile(path, NULL);
  if (!d) wf_fatal("%s could not be read.", path);
  const char *f = path;
  for (const char *p = path; *p; p++)
    if (*p == '/' || *p == '\\') f = p + 1;
  if (!ndoor) {
    char b[1024];
    snprintf(b, sizeof b, "%.*sdoors.txt", (int)(f - path), path);
    read_doors(b);
  }
  int line = 0, depth = 0;
  for (char *l = d, *n; l; l = n) {
    n = strchr(l, '\n');
    if (n) *n++ = 0;
    line++;
    char *s = trim(l);
    if (!*s || *s == '#') continue;
    steps = SDL_realloc(steps, sizeof *steps * (size_t)(nstep + 1));
    Step *p = &steps[nstep++];
    memset(p, 0, sizeof *p);
    p->line = line;
    snprintf(p->file, sizeof p->file, "%s", f);
    size_t w = strcspn(s, " \t");
    snprintf(p->word, sizeof p->word, "%.*s", (int)w, s);
    if (strlen(s) >= sizeof p->what)
      wf_fatal("%s:%d: this line is too long.", path, line);
    snprintf(p->what, sizeof p->what, "%s", trim(s + w));
    if (!strcmp(p->word, "until") || !strcmp(p->word, "if")) depth++;
    if (!strcmp(p->word, "end") && --depth < 0) break;
  }
  SDL_free(d);
  if (depth)
    wf_fatal("%s: \"until\" or \"if\" and \"end\" do not match.", path);
}
bool play_on(void) { return nstep > 0; }
bool play_over(void) { return over; }
bool play_failed(void) { return failed; }
bool play_walking(void) {
  return nstep && !over && screen_in_game() && !G.paused;
}

static void fail(const char *fmt, ...) {
  char b[1600];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  const Step *s = &steps[now];
  Actor *p = actor_find("Player");
  wf_log("FAIL: %s:%d: %s %s", s->file, s->line, s->word, s->what);
  wf_log("      %s", b);
  if (screen_in_game())
    wf_log("      Kit is in %s at %.2f %.2f %.2f, %s", G.area, p ? p->m.t.x : 0,
           p ? p->m.t.y : 0, p ? p->m.t.z : 0,
           t_cb.active ? "a script is running" : "the player has control");
  else
    wf_log("      the screen is %s", screen_name());
  if (dialog_log_count())
    wf_log("      last words: %s", dialog_log_line(dialog_log_count() - 1));
  failed = over = true;
}
static void note(const char *fmt, ...) {
  char b[600];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  wf_log("note: %s:%d: %s", steps[now].file, steps[now].line, b);
  sum.notes++;
}
static void done(void) {
  memset(&at, 0, sizeof at);
  walk.on = false;
  last_line = dialog_log_count();
  if (++now >= nstep) {
    now = nstep - 1;
    over = true;
  }
}

/* A condition in Lua. V is short for LuaVar, and movie, hud and opt are there
 * as in the screen files. */
bool play_true(const char *expr) {
  char c[560];
  snprintf(c, sizeof c, "local V = LuaVar return %s", expr);
  if (luaL_loadstring(L0, c)) {
    wf_log("%s", lua_tostring(L0, -1));
    lua_pop(L0, 1);
    return false;
  }
  gui_push_host(L0);
  lua_setfenv(L0, -2);
  bool ok = !lua_pcall(L0, 0, 1, 0);
  if (!ok) wf_log("%s", lua_tostring(L0, -1));
  ok = ok && lua_toboolean(L0, -1);
  lua_pop(L0, 1);
  return ok;
}

/* ---- the way to a place ---- */

/* The floor, the walls and the people of the area as they are now, in world
   coordinates and sorted into squares. The rays are the same as those of the
   game's controller (phys.c): it feels for the floor from 0.3 above it and for
   walls at that height. */
typedef struct {
  v3 a, b, c;
} Tri;
static Tri *tris;
static int ntri, captri, *bin, *binned, bw, bh, capbin;
static v3 blo;
static int bx(float x) { return clampi((int)floorf(x - blo.x), 0, bw - 1); }
static int by(float y) { return clampi((int)floorf(y - blo.y), 0, bh - 1); }
static void mesh_add(const Scene *s, const m34 *at, v3 *hi) {
  const Model *m = s->model;
  for (int r = 0; r < m->nrender; r++) {
    int id = m->render[r];
    const Node *sh = &m->nodes[m->nodes[id].shape];
    if (!(s->vis[id] & NF_PICK) || !sh->nvert || sh->type == 0x74) continue;
    const m34 w = m_mul(at, &s->world[id]);
    bool flip = dot(cross(w.x, w.y), w.z) <
                0; /* scene_ray judges the front in the node's own space */
    for (int i = 0; i + 2 < sh->nvert; i += 3) {
      if (ntri == captri) {
        captri = captri ? captri * 2 : 4096;
        tris = SDL_realloc(tris, sizeof *tris * (size_t)captri);
      }
      v3 a = m_pt(&w, sh->verts[i].p), b = m_pt(&w, sh->verts[i + 1].p),
         c = m_pt(&w, sh->verts[i + 2].p);
      tris[ntri++] = flip ? (Tri){a, c, b} : (Tri){a, b, c};
      blo.x = fminf(blo.x, fminf(a.x, fminf(b.x, c.x)));
      blo.y = fminf(blo.y, fminf(a.y, fminf(b.y, c.y)));
      hi->x = fmaxf(hi->x, fmaxf(a.x, fmaxf(b.x, c.x)));
      hi->y = fmaxf(hi->y, fmaxf(a.y, fmaxf(b.y, c.y)));
    }
  }
}
static void mesh_make(void) {
  const m34 id = m_id();
  v3 hi = V3(-1e9f, -1e9f, 0);
  blo = V3(1e9f, 1e9f, 0);
  ntri = 0;
  mesh_add(&G.scene, &id, &hi);
  for (int i = 0; i < G.nactor; i++)
    if (G.actors[i]->hull > 0 && strcmp(G.actors[i]->name, "Player"))
      mesh_add(&G.actors[i]->anims[0].scene, &G.actors[i]->m, &hi);
  if (!ntri) {
    bw = bh = 0;
    return;
  }
  bw = clampi((int)(hi.x - blo.x) + 1, 1, 2000);
  bh = clampi((int)(hi.y - blo.y) + 1, 1, 2000);
  SDL_free(bin);
  bin = SDL_calloc((size_t)(bw * bh) + 1, sizeof *bin);
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < ntri; i++) {
      const Tri *t = &tris[i];
      int x0 = bx(fminf(t->a.x, fminf(t->b.x, t->c.x)) - 0.01f),
          x1 = bx(fmaxf(t->a.x, fmaxf(t->b.x, t->c.x)) + 0.01f),
          y0 = by(fminf(t->a.y, fminf(t->b.y, t->c.y)) - 0.01f),
          y1 = by(fmaxf(t->a.y, fmaxf(t->b.y, t->c.y)) + 0.01f);
      for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
          if (pass)
            binned[--bin[y * bw + x]] = i;
          else
            bin[y * bw + x]++;
    }
    if (!pass) {
      int n = 0;
      for (int i = 0; i < bw * bh; i++) bin[i] = n += bin[i];
      bin[bw * bh] = n;
      if (n > capbin) {
        capbin = n;
        binned = SDL_realloc(binned, sizeof *binned * (size_t)n);
      }
    }
  }
}
static bool ray(v3 o, v3 d, float max, float *t, v3 *nrm) {
  bool any = false;
  if (!ntri) return false;
  int x0 = bx(fminf(o.x, o.x + d.x * max)),
      x1 = bx(fmaxf(o.x, o.x + d.x * max)),
      y0 = by(fminf(o.y, o.y + d.y * max)),
      y1 = by(fmaxf(o.y, o.y + d.y * max));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++)
      for (int k = bin[y * bw + x]; k < bin[y * bw + x + 1]; k++) {
        const Tri *q = &tris[binned[k]];
        v3 e1 = sub(q->b, q->a), e2 = sub(q->c, q->a), n = cross(e1, e2);
        float dn = dot(n, d);
        if (dn >= 0) continue;
        v3 ao = sub(o, q->a);
        float h = -dot(n, ao) / dn;
        if (h < 0 || h > max) continue;
        v3 p = mad(ao, d, h);
        float nn = dot(n, n), u = dot(cross(p, e2), n) / nn,
              v = dot(cross(e1, p), n) / nn;
        if (u < -1e-3f || v < -1e-3f || u + v > 1.001f) continue;
        max = h;
        *nrm = n;
        any = true;
      }
  if (any) {
    *t = max;
    *nrm = norm(*nrm);
  }
  return any;
}
/* One short step on the floor. side: how much room is needed to the left and
 * right. */
static bool stride(v3 *p, float x, float y, float side) {
  v3 d = V3(x - p->x, y - p->y, 0), n;
  float l = len(d), t;
  if (l < 1e-5f) return true;
  d = mul(d, 1 / l);
  v3 s = V3(-d.y, d.x, 0);
  for (int i = -1; i <= 1; i++)
    if (ray(add(mad(*p, s, side * (float)i), V3(0, 0, 0.3f)), d,
            l + (i ? 0.1f : 0.22f), &t, &n))
      return false;
  if (!ray(V3(x, y, p->z + 0.29f), V3(0, 0, -1), 1.8f, &t, &n) || n.z < 0.45f)
    return false;
  *p = V3(x, y, p->z + 0.29f - t);
  return true;
}
static bool straight(v3 *p, float x, float y, float side) {
  v3 a = *p;
  int n = (int)ceilf(hypotf(x - a.x, y - a.y) / 0.13f);
  for (int i = 1; i <= n; i++) {
    float k = (float)i / (float)n;
    if (!stride(p, mixf(a.x, x, k), mixf(a.y, y, k), side)) return false;
  }
  return true;
}

enum { CELLS = 1 << 18, HASH = 1 << 16 };
static float CELL = 0.25f; /* the squares */
typedef struct {
  v3 p;
  int x, y, from, next;
  float g, f;
  bool shut, tight;
} Cell;
static Cell *cells;
static int ncell, hash[HASH], heap[CELLS], nheap;
static v3 path[2048];
static int npath, ipath;
static v3 shun[8];
static int nshun; /* places where Kit got stuck */
static void push(int i) {
  if (nheap == CELLS) return;
  int k = nheap++;
  while (k && cells[heap[(k - 1) / 2]].f > cells[i].f) {
    heap[k] = heap[(k - 1) / 2];
    k = (k - 1) / 2;
  }
  heap[k] = i;
}
static int pop(void) {
  int r = heap[0], l = heap[--nheap], k = 0;
  for (int c; (c = 2 * k + 1) < nheap; k = c) {
    if (c + 1 < nheap && cells[heap[c + 1]].f < cells[heap[c]].f) c++;
    if (cells[heap[c]].f >= cells[l].f) break;
    heap[k] = heap[c];
  }
  heap[k] = l;
  return r;
}
static bool in_trap(const Trap *t, v3 p, float more) {
  v3 q = m_pt(&t->inv, p);
  return q.x >= t->lo.x - more && q.x <= t->hi.x + more &&
         q.y >= t->lo.y - more && q.y <= t->hi.y + more &&
         q.z >= t->lo.z - 0.1f && q.z <= t->hi.z;
}
static const Door *door_of(const char *trap) {
  for (int i = 0; i < ndoor; i++)
    if (!strcmp(doors[i].from, G.area) && !strcmp(doors[i].trap, trap))
      return &doors[i];
  return NULL;
}

/* What the way is for: a trap to step on, a thing or person to use from where
 * nothing else is nearer, or a node to stand in. */
/* look: it is enough to see the target */
typedef struct {
  int trap, target;
  char node[64];
  bool look;
} Goal;
static Goal goal;
static bool in_node(const char *name, v3 p) {
  Actor a = {0};
  bool found;
  a.m.t = p;
  return actor_in_node(&a, name, &found);
}
static float arm = 2.3f; /* a little less than the 2.6 of the game */
/* A direction in which Kit can use the target from there: straight at it, or
 * past it if something else is nearer */
static bool facing(v3 p, v3 *way) {
  v3 d = sub(G.targets[goal.target].pos, p);
  d.z = 0;
  if (len(d) > arm) return false;
  bool any = false;
  d = norm(d);
  for (int i = 0; i < 7; i++) {
    float a = (float)((i + 1) / 2) * (i & 1 ? 0.05f : -0.05f);
    m34 r = m_rotz(a), r0 = m_rotz(a - 0.015f), r1 = m_rotz(a + 0.015f);
    v3 f = m_dir(&r, d);
    if (area_front(p, f) != goal.target) continue;
    bool wide = area_front(p, m_dir(&r0, d)) == goal.target &&
                area_front(p, m_dir(&r1, d)) == goal.target;
    if (wide || !any) *way = f; /* rather not at the very edge */
    any = true;
    if (wide) break;
  }
  return any;
}
static bool
    sure; /* look for a place where it works from a little beside it, too */
static bool steady(v3 p) {
  v3 f;
  if (!facing(p, &f)) return false;
  for (int i = 0; sure && i < 4; i++)
    if (!facing(add(p, V3(i == 0   ? 0.12f
                          : i == 1 ? -0.12f
                                   : 0,
                          i == 2   ? 0.12f
                          : i == 3 ? -0.12f
                                   : 0,
                          0)),
                &f))
      return false;
  return true;
}
/* Whether the closer look gets at a target from there, up to max units away.
 * at: the point to aim for */
static bool in_view(int target, v3 p, float max, v3 *at) {
  Actor k = *actor_find("Player");
  k.m.t = p;
  v3 e = area_eyes(&k);
  if (!area_seen(target, e, max, at)) return false;
  v3 d = sub(*at, e);
  return fabsf(d.z) < 0.8f * len(d); /* she cannot look straight up or down */
}
static bool there(v3 p) {
  if (goal.target == -2) return false;
  if (goal.look) {
    v3 q;
    return in_view(goal.target, p, 9, &q);
  }
  if (goal.trap >= 0) return in_trap(&G.traps[goal.trap], p, 0.05f);
  if (goal.node[0] && !in_node(goal.node, p)) return false;
  if (goal.target < 0) return true;
  return steady(p);
}
static float guess(v3 p) {
  v3 q = goal.trap >= 0     ? G.traps[goal.trap].m.t
         : goal.target >= 0 ? G.targets[goal.target].pos
                            : p;
  return fmaxf(0, hypotf(q.x - p.x, q.y - p.y) - (goal.look          ? 9
                                                  : goal.target >= 0 ? 2.2f
                                                                     : 1));
}
static float
    keep_off[MAX_TRAP]; /* from the traps; below 0: Kit stands in it already */
static bool barred(v3 p) { /* a door that leads somewhere else, or a place where
                              Kit has been stuck */
  for (int i = 0; i < G.ntrap; i++)
    if (keep_off[i] >= 0 && in_trap(&G.traps[i], p, keep_off[i])) return true;
  for (int i = 0; i < nshun; i++)
    if (hypotf(p.x - shun[i].x, p.y - shun[i].y) < 0.3f) return true;
  return false;
}
static bool crosses(v3 a, v3 b) {
  int n = (int)(len(sub(b, a)) / 0.1f) + 1;
  for (int i = 1; i <= n; i++)
    if (barred(mix(a, b, (float)i / (float)n))) return true;
  return false;
}
static int cell_at(int x, int y, v3 p, bool *fresh) {
  unsigned h = ((unsigned)x * 73856093u ^ (unsigned)y * 19349663u) % HASH;
  *fresh = false;
  for (int i = hash[h]; i >= 0; i = cells[i].next)
    if (cells[i].x == x && cells[i].y == y && fabsf(cells[i].p.z - p.z) < 0.5f)
      return i;
  if (ncell == CELLS) return -1;
  bool near_ = false;
  float t;
  v3 n;
  for (int i = 0; i < 8 && !near_; i++)
    near_ = ray(add(p, V3(0, 0, 0.3f)),
                V3(cosf((float)i * 0.7854f), sinf((float)i * 0.7854f), 0),
                0.42f, &t, &n);
  cells[ncell] = (Cell){.p = p,
                        .x = x,
                        .y = y,
                        .from = -1,
                        .next = hash[h],
                        .g = 1e9f,
                        .tight = near_};
  hash[h] = ncell;
  *fresh = true;
  return ncell++;
}
static float search(v3 from) {
  if (!cells) cells = SDL_malloc(sizeof *cells * CELLS);
  ncell = nheap = npath = ipath = 0;
  memset(hash, 255, sizeof hash);
  bool fresh;
  int end = -1, x0 = (int)roundf(from.x / CELL),
      y0 = (int)roundf(from.y / CELL);
  if (there(from)) {
    path[npath++] = from;
    return 0;
  }
  for (int i = 0; i < G.ntrap; i++)
    keep_off[i] = i == goal.trap || !door_of(G.traps[i].key) ||
                          in_trap(&G.traps[i], from, 0)
                      ? -1
                  : in_trap(&G.traps[i], from, 0.3f) ? 0
                                                     : 0.2f;
  for (int y = y0 - 1; y <= y0 + 1; y++)
    for (int x = x0 - 1; x <= x0 + 1; x++) {
      v3 p = from;
      if (!straight(&p, (float)x * CELL, (float)y * CELL, 0.05f)) continue;
      int c = cell_at(x, y, p, &fresh);
      cells[c].g = hypotf(p.x - from.x, p.y - from.y);
      cells[c].f = cells[c].g + guess(p);
      push(c);
    }
  while (nheap) {
    int i = pop();
    Cell *c = &cells[i];
    if (c->shut) continue;
    c->shut = true;
    if (there(c->p)) {
      end = i;
      break;
    }
    for (int k = 0; k < 8; k++) {
      static const int DX[] = {1, -1, 0, 0, 1, 1, -1, -1},
                       DY[] = {0, 0, 1, -1, 1, -1, 1, -1};
      int x = c->x + DX[k], y = c->y + DY[k];
      v3 p = c->p;
      if (!straight(&p, (float)x * CELL, (float)y * CELL, 0.13f) || barred(p))
        continue;
      int j = cell_at(x, y, p, &fresh);
      if (j < 0) continue;
      float g =
          c->g + (k < 4 ? CELL : CELL * 1.41421f) * (cells[j].tight ? 1.6f : 1);
      if (cells[j].shut || g >= cells[j].g) continue;
      cells[j].g = g;
      cells[j].f = g + guess(p);
      cells[j].from = i;
      push(j);
    }
  }
  if (end < 0) return -1;
  int n = 0;
  for (int i = end; i >= 0; i = cells[i].from) n++;
  n = n > COUNT(path) ? COUNT(path) : n;
  npath = n;
  for (int i = end; i >= 0 && n > 0; i = cells[i].from) path[--n] = cells[i].p;
  return cells[end].g;
}

/* Finds the shortest way, with a liking for the middle of the room. Returns its
   length, or -1. If there is none, it looks again with smaller steps: beside a
   person there is sometimes a place to stand that lies between the squares. */
static float find(v3 from) {
  float l = -1;
  for (CELL = 0.25f; l < 0 && CELL > 0.1f; CELL /= 2) {
    sure = goal.target >= 0;
    l = search(from);
    if (l < 0 && sure) {
      sure = false;
      l = search(from);
    }
    if (l >= 0) return l;
  }
  CELL = 0.25f;
  return l;
}

/* For --auto "reach": counts what can be used here with a controller, from in
 * front of it or with the closer look. Returns how many things cannot. */
int play_reach(void) {
  Actor *k = actor_find("Player");
  int n[3] = {0};
  if (!k || !G.ntarget) return 0;
  static u8 how[MAX_TARGET];
  memset(how, 0, sizeof how);
  mesh_make();
  nshun = 0;
  sure = false;
  arm = 2.6f;
  CELL = 0.25f;
  goal = (Goal){.trap = -1, .target = -2};
  search(k->m.t); /* everywhere */
  for (int i = 0; i < ncell; i++)
    if (cells[i].shut)
      for (goal.target = 0; goal.target < G.ntarget; goal.target++) {
        v3 f;
        if (!how[goal.target] && facing(cells[i].p, &f))
          for (int t = 0; t < G.ntarget; t++)
            if (!strcmp(G.targets[t].handler, G.targets[goal.target].handler))
              how[t] = 1;
      }
  for (int t = 0; t < G.ntarget; t++) {
    int places = 0, tried = 0;
    v3 at;
    for (int i = 0; !how[t] && i < ncell; i += 1 + ncell / 400)
      if (cells[i].shut) {
        tried++;
        places += in_view(t, cells[i].p, 9, &at);
      }
    if (places) how[t] = 2;
    n[how[t]]++;
    if (how[t] != 1)
      wf_log("reach: %s mystery %s: %s %s, it can be seen from %d of %d places",
             G.area, lv_str("Number_Mystery"), G.targets[t].handler,
             places ? "needs the closer look" : "is out of reach", places,
             tried);
  }
  wf_log(
      "reach: %s mystery %s: %d of %d, %d of them with the closer look, %d places",
      G.area, lv_str("Number_Mystery"), n[1] + n[2], G.ntarget, n[2], ncell);
  arm = 2.3f;
  return n[0];
}
/* ---- walking ---- */

static void head(v3 p, v3 to, float push) {
  v3 d = sub(to, p);
  area_steer(atan2f(-d.x, d.y) / (float)(2 * M_PI), push);
  if (opt.controls != CLASSIC) return;
  static v3 last;
  static float yaw;
  static int jam, back;
  Actor *k = actor_find("Player");
  float y =
      area_heading(&k->m); /* with these controls she sometimes cannot turn at a
                              wall, as in the original: step back */
  jam = fabsf(y - yaw) < 1e-4f && hypotf(p.x - last.x, p.y - last.y) < 1e-3f &&
                fabsf(In.ax) + In.ay > 0.05f
            ? jam + 1
            : 0;
  yaw = y;
  last = p;
  if (jam > 5) {
    jam = 0;
    back = 8;
    sum.backs++;
  }
  if (back > 0) {
    back--;
    In.ax = 0;
    In.ay = -1;
    In.run = false;
  }
}
/* One tick on the way. 1: arrived, 0: on the way, -1: there is no way */
static int walk_on(void) {
  Actor *k = actor_find("Player");
  if (!k) return -1;
  v3 p = k->m.t;
  float moved = hypotf(p.x - walk.last.x, p.y - walk.last.y);
  if (walk.on && moved >= 1)
    walk.on = false; /* a script has put her somewhere else */
  if (!walk.on) {
    nshun = 0;
    memset(&walk, 0, sizeof walk);
    walk.on = true;
    walk.last = walk.best = p;
    mesh_make();
    if (find(p) < 0) return -1;
  } else
    sum.walked += moved;
  walk.last = p;
  if (++walk.ticks > 30 * 120) return -2;
  while (ipath < npath - 1 &&
         hypotf(path[ipath].x - p.x, path[ipath].y - p.y) < 0.35f)
    ipath++;
  float rest = hypotf(path[npath - 1].x - p.x, path[npath - 1].y - p.y);
  if (ipath >= npath - 1 &&
      (rest < 0.05f ||
       (rest < (goal.target < 0 && goal.trap < 0 && !goal.node[0] ? 0.16f
                                                                  : 0.5f) &&
        there(p))))
    return 1;
  if (hypotf(p.x - walk.best.x, p.y - walk.best.y) > 0.25f) {
    walk.best = p;
    walk.stuck = 0;
  } else if (++walk.stuck > 45) { /* a wall that the plan did not see, or
                                     somebody who has come along since */
    if (++walk.tries > COUNT(shun)) return -2;
    mesh_make();
    v3 d = norm(sub(path[ipath], p));
    shun[nshun++ % COUNT(shun)] = mad(p, d, 0.35f);
    if (nshun > COUNT(shun)) nshun = COUNT(shun);
    walk.stuck = 0;
    if (find(p) < 0) {
      nshun = 0;
      if (find(p) < 0) return -1;
    }
    return 0;
  }
  if (walk.ticks % 4 == 1) /* cut the corners */
    for (int i = ipath + 1, k = ipath; i < npath && i <= k + 16; i++) {
      v3 q = p;
      if (!straight(&q, path[i].x, path[i].y, 0.2f) || crosses(p, path[i]))
        break;
      ipath = i;
    }
  In.run = (float)(npath - ipath) * CELL > 2 || rest > 2;
  head(p, path[ipath], rest < 0.6f && !In.run ? 0.5f : 1);
  return 0;
}
static void walk_stop(void) { walk.on = false; }

/* ---- the words ---- */

static bool quiet(void) {
  return screen_in_game() && !G.paused && area_idle() && !dialog_active();
}
static bool is(const char *w) { return !strcmp(steps[now].word, w); }
/* A conversation or a scene goes on: press A as somebody does who has read the
 * line. False if it is Kit's turn. */
static bool listen(void) {
  if (quiet()) {
    at.quiet++;
    return at.quiet < 3;
  }
  at.quiet = 0;
  if (screen_in_game() && !G.paused &&
      (dialog_active() || (t_cb.active && t_cb.wait == W_KEY)) &&
      (G.tick & 3) == 0)
    pad_press("a");
  return true;
}
static void names(char *b, size_t cap) {
  size_t n = 0;
  b[0] = 0;
  for (int i = 0; i < G.ntarget && n + 60 < cap; i++)
    if (G.targets[i].handler[0] != '?')
      n += (size_t)snprintf(b + n, cap - n, "%s%s", n ? ", " : "",
                            G.targets[i].handler);
}
static const char *spoken(void) {
  return dialog_log_count() > last_line
             ? dialog_log_line(dialog_log_count() - 1)
             : "nothing";
}

/* go AREA [by TRAP]: through as many doors as it takes */
static bool next_door(
    const char *to, char *hop,
    size_t cap) { /* the area behind the first door of the shortest way */
  char seen[64][24];
  int from[64], n = 1, i;
  snprintf(seen[0], 24, "%s", G.area);
  for (i = 0; i < n; i++) {
    if (!strcmp(seen[i], to)) {
      while (from[i]) i = from[i];
      snprintf(hop, cap, "%s", seen[i]);
      return true;
    }
    for (int d = 0; d < ndoor && n < 64; d++)
      if (!strcmp(doors[d].from, seen[i])) {
        bool known = false;
        for (int k = 0; k < n; k++) known |= !strcmp(seen[k], doors[d].to);
        if (!known) {
          snprintf(seen[n], 24, "%s", doors[d].to);
          from[n++] = i;
        }
      }
  }
  return false;
}
static void do_go(void) {
  char to[64], by[64] = "";
  SDL_sscanf(steps[now].what, "%63s by %63s", to, by);
  if (listen()) return;
  if (!at.begun || strcmp(at.area, G.area)) {
    if (!strcmp(G.area, to) && (at.begun || !by[0])) {
      done();
      return;
    }
    char hop[24];
    if (!next_door(to, hop, sizeof hop)) {
      fail("No way from %s to %s in doors.txt.", G.area, to);
      return;
    }
    at.begun = true;
    at.acted = false;
    at.t = 1;
    snprintf(at.area, sizeof at.area, "%s", G.area);
    walk_stop();
    snprintf(at.first, sizeof at.first, "%s", hop);
    float best = 1e9f;
    int door = -1;
    bool any = false;
    v3 p = actor_find("Player")->m.t;
    mesh_make();
    nshun = 0;
    for (int i = 0; i < G.ntrap; i++) {
      const Door *d = door_of(G.traps[i].key);
      if (!d || strcmp(d->to, hop) || (by[0] && strcmp(by, d->trap))) continue;
      any = true;
      goal = (Goal){.trap = i, .target = -1};
      float l = find(p);
      if (l >= 0 && l < best) {
        best = l;
        door = i;
      }
    }
    if (door < 0) {
      fail(any ? "Kit cannot walk to the door to %s."
               : "There is no open door to %s here.",
           hop);
      return;
    }
    snprintf(at.seen, sizeof at.seen, "%s", G.traps[door].key);
    at.n = G.trap_count;
  }
  if (G.trap_count != at.n) {
    if (!strcmp(G.trap_key, at.seen)) {
      fail("The door to %s does not open. Kit hears: %s", at.first, spoken());
      return;
    }
    at.n = G.trap_count;
    at.acted = false;
    walk_stop(); /* something else has happened on the way */
  }
  goal = (Goal){.trap = -1, .target = -1};
  for (int i = 0; i < G.ntrap; i++)
    if (!strcmp(G.traps[i].key, at.seen)) goal.trap = i;
  if (goal.trap < 0) {
    fail("The door to %s is gone.", at.first);
    return;
  }
  if (!at.acted) {
    int r = walk_on();
    if (r < 0) {
      fail(r == -1 ? "Kit cannot walk to the door to %s any more."
                   : "Kit gets stuck on the way to the door to %s.",
           at.first);
      return;
    }
    if (!r) return;
    at.acted = true;
    at.wait = 0;
    sum.doors++;
  }
  Actor *k = actor_find("Player");
  v3 c = m_pt(&G.traps[goal.trap].m, V3(0, 0, 0));
  if (G.traps[goal.trap].usage >= USE_ACTIVATE) pad_press("a");
  if (++at.wait > 60) {
    fail("Kit stands in front of the door to %s, but it does nothing.",
         at.first);
    return;
  }
  head(k->m.t, c, 1);
}

/* look: holds the left trigger and moves the right stick until the dot is on
 * the target. True as soon as it is. */
static bool aim(int t) {
  In.closer = true;
  const FollowCam *c = &G.cam;
  v3 q;
  if (!c->close || c->dist > 0.15f || c->zoom < 1) return false;
  if (G.hover == t) return true;
  if (!in_view(t, actor_find("Player")->m.t, 10, &q)) return false;
  v3 d = norm(sub(q, c->m.t)), f = mul(c->m.z, -1);
  const float turn = 1 / (float)(2 * M_PI);
  float side = wrap_half((atan2f(-d.x, d.y) - atan2f(-f.x, f.y)) * turn),
        down = (asinf(clampf(f.z, -1, 1)) - asinf(clampf(d.z, -1, 1))) * turn,
        k = area_zoom() / (0.02f * TICK_R);
  In.look_x = copysignf(fminf(1, sqrtf(fabsf(side) * k)), side);
  In.look_y = copysignf(fminf(1, sqrtf(fabsf(down) * k)), down);
  return false;
}
/* tap NAME [in NODE], look NAME [in NODE], stand in NODE */
static int target_named(const char *n) {
  for (int i = 0; i < G.ntarget; i++)
    if (!strcmp(G.targets[i].handler, n)) return i;
  return -1;
}
static void do_tap(void) {
  char name[80] = "", in[64] = "";
  bool stand = is("stand"), look = is("look");
  SDL_sscanf(steps[now].what, stand ? "in %63s" : "%79s in %63s",
             stand ? in : name, in);
  if (at.pressed) { /* what the tap has started */
    if (look && !strstr(G.last_callback, name)) {
      fail("Kit looks at %s, but A does nothing.", name);
      return;
    }
    /* a question, the evidence or a card: the next step deals with it */
    if (!screen_in_game()) {
      done();
      return;
    }
    if (listen()) return;
    done();
    return;
  }
  if (listen()) return;
  int t = stand ? -1 : target_named(name);
  if (!stand && t < 0) {
    char b[900];
    names(b, sizeof b);
    fail("There is no %s in %s that Kit can use. There are: %s", name, G.area,
         b);
    return;
  }
  if (in[0] && !area_node(in)) {
    fail("%s has no node %s.", G.area, in);
    return;
  }
  goal = (Goal){.trap = -1, .target = t, .look = look};
  snprintf(goal.node, sizeof goal.node, "%s", in);
  Actor *k = actor_find("Player");
  if (!at.acted) {
    int r = walk_on();
    if (r < 0) {
      fail(r == -1 ? look ? "There is no place where Kit could see %s%s%s."
                          : "Kit cannot walk to where she could use %s%s%s."
                   : "Kit gets stuck on the way to %s%s%s.",
           stand ? in : name, !stand && in[0] ? " within " : "",
           stand ? "" : in);
      return;
    }
    if (r == 1) {
      at.acted = true;
      walk_stop();
    }
    return;
  }
  if (stand) {
    done();
    return;
  }
  if (look) {
    if (aim(t)) {
      pad_press("a");
      sum.taps++;
      at.pressed = true;
      at.quiet = 0;
    } else if (++at.wait > 150)
      fail("The closer look does not get at %s, but at %s.", name,
           G.hover >= 0 ? G.targets[G.hover].handler : "nothing");
    return;
  }
  if (G.hover == t && (!in[0] || in_node(in, k->m.t))) {
    pad_press("a");
    sum.taps++;
    at.pressed = true;
    at.quiet = 0;
    return;
  }
  if (++at.wait > 90) {
    fail("Kit stands in front of %s, but the button A is for %s.", name,
         G.hover >= 0 ? G.targets[G.hover].handler : "nothing");
    return;
  }
  /* pushed away from the spot */
  if (at.wait % 30 == 0) {
    at.acted = false;
    walk_stop();
    return;
  }
  v3 f;
  if (!facing(k->m.t, &f)) {
    at.acted = false;
    walk_stop();
    return;
  }
  head(k->m.t, add(k->m.t, f), 0.06f); /* turn round on the spot */
}

/* choose TEXT: moves through the items of a screen until the one with this text
 * has the focus, then A */
static int choose(
    const char *want) { /* 1: pressed, 0: still looking, -1: it is not there */
  if (at.wait > 0) {
    at.wait--;
    return 0;
  }
  char b[256];
  int i = screen_selected(b, sizeof b);
  if (i >= 0) { /* one text of the item has to be equal */
    for (char *l = b, *n; l; l = n) {
      n = strchr(l, '\n');
      if (n) *n++ = 0;
      if (!SDL_strcasecmp(l, want)) {
        pad_press("a");
        sum.choices++;
        at.wait = 4;
        return 1;
      }
    }
    size_t s = strlen(at.seen);
    if (!strstr(at.seen, b))
      snprintf(at.seen + s, sizeof at.seen - s, "%s%s", s ? ", " : "", b);
  }
  static const char *const way[] = {"dpdown", "dpright", "rightshoulder"};
  at.wait = 1;
  if (at.presses == 0) {
    at.n = i;
    snprintf(at.first, sizeof at.first, "%s", b);
  } else if (at.dir == 1 && i == at.n && strcmp(b, at.first)) {
    /* the D-pad has turned the page */
    at.presses = at.dir = 0;
    return ++at.tabs > 5 ? -1 : 0;
  } else if (i == at.n || at.presses > 40) {
    at.presses = 0;
    if (++at.dir == 2 && ++at.tabs > 5) return -1;
    pad_press(way[at.dir]);
    if (at.dir == 2) {
      at.dir = 0;
      at.wait = 2;
    } else
      at.presses = 1;
    return 0;
  }
  at.presses++;
  pad_press(way[at.dir]);
  return 0;
}
static void again(void) {
  at.presses = at.dir = at.tabs = 0;
  at.seen[0] = 0;
}
static void do_choose(void) {
  if (screen_in_game() && !G.paused) {
    listen();
    if (at.quiet > 60) fail("No screen has opened.");
    return;
  }
  int r = choose(steps[now].what);
  if (r == 1) {
    at.begun = true;
    done();
    at.wait = 4;
  } else if (r < 0)
    fail("The screen %s has no \"%s\". There are: %s", screen_name(),
         steps[now].what, at.seen);
}
/* answer TEXT: a question of the scripts, either from a list or typed */
static void do_answer(void) {
  if (SDL_strncasecmp(screen_name(), "Question", 8)) {
    if (at.begun) {
      done();
      return;
    }
    if (screen_in_game()) {
      listen();
      if (at.quiet > 60) fail("Nobody has asked anything.");
    }
    return;
  }
  const char *text = steps[now].what;
  if (at.wait > 0) {
    at.wait--;
    return;
  }
  if (at.begun) {
    if (++at.n > 60) fail("The answer is not accepted.");
    return;
  }
  if (at.t < 6) return; /* the keyboard is ready in the next picture */
  if (screen_typing() && !at.acted) {
    static char t[128];
    snprintf(t, sizeof t, "%s", text);
    SDL_Event e = {.text = {.type = SDL_EVENT_TEXT_INPUT, .text = t}};
    SDL_PushEvent(&e);
    at.acted = true;
    at.wait = 3;
    return;
  }
  int r = choose(at.acted ? "Answer" : text);
  if (r == 1)
    at.begun = true;
  else if (r < 0)
    fail("There is no answer \"%s\". There are: %s", text, at.seen);
}
/* prove A | B | C: the evidence screen of a confrontation */
static void do_prove(void) {
  static int k;
  if (!at.begun) {
    at.begun = true;
    k = 0;
  }
  if (SDL_strncasecmp(screen_name(), "EvidenceInventory", 17)) {
    if (at.pressed) {
      done();
      return;
    }
    if (screen_in_game()) {
      listen();
      if (at.quiet > 60) fail("Kit is not asked for evidence.");
    }
    return;
  }
  if (at.pressed) {
    if (at.wait-- <= 0)
      fail(
          "The evidence is not accepted: another number of pieces has to be chosen.");
    return;
  }
  char b[512], *part = b;
  snprintf(b, sizeof b, "%s", steps[now].what);
  for (int i = 0; i < k && part; i++) {
    part = strchr(part, '|');
    if (part) part++;
  }
  if (part) {
    char *e = strchr(part, '|');
    if (e) *e = 0;
    part = trim(part);
  }
  const char *want = part ? part : "Present the evidence";
  int r = choose(want);
  if (r < 0) {
    fail("\"%s\" is not in the list. There are: %s", want, at.seen);
    return;
  }
  if (r == 1) {
    again();
    k++;
    if (!part) {
      at.pressed = true;
      at.wait = 60;
    }
  }
}

/* solve: switches solve mode on, or off again */
static void do_solve(void) {
  static bool was;
  if (listen()) return;
  if (at.begun) {
    if (play_true("tonumber(V.ConfrontationStarting) == 1") != was) {
      done();
      return;
    }
    if (++at.wait > 20) fail("The button for solve mode does nothing.");
    return;
  }
  was = play_true("tonumber(V.ConfrontationStarting) == 1");
  pad_press("leftstick");
  at.begun = true;
  at.quiet = 0;
}
/* start N: from any menu into case N, as a player gets there. N can be the id
 * of a package, too: its mystery is in the list behind the notebooks. */
static void do_start(void) {
  const ModCase *own = mods_case_find(steps[now].what);
  int n = SDL_atoi(steps[now].what);
  char s[96], b[64];
  snprintf(s, sizeof s, "%s%s%s", screen_name(), *screen_layer() ? " " : "",
           screen_layer());
  if (!own && (n < 1 || n > 6)) {
    fail(
        "There is no such mystery. It is a number from 1 to 6, or the id of a package given with --mod.");
    return;
  }
  if (screen_in_game()) {
    if (!at.begun) {
      fail("This word belongs to the menus.");
      return;
    }
    if (quiet() || dialog_active() || t_cb.active) {
      if (strcmp(sum.case_, steps[now].what)) {
        memset(&sum, 0, sizeof sum);
        sum.from = G.time;
        snprintf(sum.case_, sizeof sum.case_, "%s", steps[now].what);
        wf_log("play: case %s begins", sum.case_);
      }
      done();
    }
    return;
  }
  at.begun = true;
  if (strcmp(at.area, s)) {
    again();
    snprintf(at.area, sizeof at.area, "%s", s);
    at.wait = 6;
  }
  if (!SDL_strncasecmp(s, "Intro", 5)) {
    if (at.t % 8 == 0) pad_press("a");
    return;
  }
  if (own && !SDL_strncasecmp(s, "LoadGame", 8))
    return; /* it goes on by itself */
  if (!SDL_strncasecmp(s, "LoadGame",
                       8)) { /* the cases before this one count as solved, if
                                they have not been played */
    for (int i = 1; i < (n == 6 ? 6 : n > 1 ? 2 : 1); i++) {
      snprintf(b, sizeof b, "Flag_Mys%dSolved", i);
      if (!lv_true(b)) {
        lv_set_bool(b, true);
        lv_set_num("Number_CasesSolved", lv_num("Number_CasesSolved") + 1);
      }
    }
    snprintf(b, sizeof b, "MYSTERY %d", n);
  } else
    snprintf(b, sizeof b, "%s",
             !SDL_strncasecmp(s, "MainMenu", 8) ? "PLAY"
             : strstr(s, " user-mysteries")     ? own ? own->title : "BACK"
             : strstr(s, " user-mystery")       ? "CONTINUE"
             : !SDL_strncasecmp(s, "SlotMenu", 8)
                 ? own ? "USER MYSTERIES" : "NOTEBOOK 1"
             : !SDL_strncasecmp(s, "TitleScreen", 11) ? "BEGIN"
                                                      : "");
  if (!b[0]) {
    if (s[0]) fail("The screen %s does not lead to a case.", s);
    return;
  }
  int r = choose(b);
  if (r == 1)
    again();
  else if (r < 0)
    fail("The screen %s has no \"%s\". There are: %s", s, b, at.seen);
}
/* leave: out of the case with the pause menu, and out of the notebook. With
 * "start" after it, the notebook is read again. */
static void do_leave(void) {
  if (!screen_in_game()) {
    if (!SDL_strncasecmp(screen_name(), "SlotMenu", 8))
      done();
    else if (!SDL_strncasecmp(screen_name(), "LoadGame", 8) && at.t % 8 == 0)
      pad_press("b");
    return;
  }
  if (!G.paused) {
    if (at.begun) return;
    if (listen()) return;
    pad_press("start");
    at.wait = 3;
    at.quiet = 0;
    return;
  }
  int r = choose("LEAVE CASE");
  if (r == 1)
    at.begun = true;
  else if (r < 0)
    fail("The pause menu has no \"LEAVE CASE\". There are: %s", at.seen);
}
/* ends N: the ending of the case has to come now, and the case has to be closed
 * afterwards */
static void do_ends(void) {
  const char *n = steps[now].what, *s = screen_name();
  char b[64];
  if (screen_in_game()) {
    listen();
    if (quiet() && at.quiet > 90) fail("The case does not end.");
    return;
  }
  if (!SDL_strncasecmp(s, "MysteryEnding", 13)) {
    if (strcmp(s + 13, n)) fail("The wrong ending: %s", s);
    at.begun = true;
  } else if (!SDL_strncasecmp(
                 /* an ending without pages shows nothing */
                 s, !strcmp(n, "6") ? "ScoreSheet" : "AccomplishmentScreen",
                 10)) {
    const ModCase *own = mods_case_find(n);
    at.acted = true;
    if (own && !own->node->child) at.begun = true;
  } else if (!SDL_strncasecmp(s, "LoadGame", 8)) {
    if (!at.begun || !at.acted) {
      fail(at.begun ? "The ending came, but not the page after it."
                    : "The list of cases came without the ending.");
      return;
    }
    snprintf(b, sizeof b, "Flag_Mys%sSolved", n);
    if (!lv_true(b)) {
      fail("The case is not marked as solved.");
      return;
    }
    int t = (int)(G.time - sum.from);
    if (sum.backs)
      wf_log("play: Kit had to step back from a wall %d times", sum.backs);
    wf_log(
        "play: case %s solved: %d min %02d s, %d taps, %d doors, %d choices, %.0f units walked, %d notes",
        n, t / 60, t % 60, sum.taps, sum.doors, sum.choices, sum.walked,
        sum.notes);
    done();
    return;
  }
  if (at.t % 12 == 0) pad_press("a");
}
/* until CODE ... end: repeats the steps between them; if CODE ... end: leaves
 * them out or not */
static void do_block(void) {
  static int rounds, last;
  if (listen()) return;
  if (is("end")) {
    int d = 0;
    for (int i = now; i >= 0; i--) {
      d += !strcmp(steps[i].word, "end");
      d -= !strcmp(steps[i].word, "until") || !strcmp(steps[i].word, "if");
      if (!d) {
        if (!strcmp(steps[i].word, "until")) {
          memset(&at, 0, sizeof at);
          now = i;
        } else
          done();
        return;
      }
    }
  }
  if (last != now) {
    last = now;
    rounds = 0;
  }
  bool yes = play_true(steps[now].what);
  if (is("until") ? !yes : yes) {
    if (is("until") && ++rounds > 60) {
      fail("Still not after 60 rounds.");
      return;
    }
    int r = rounds, l = last;
    done();
    rounds = r;
    last = l;
    return;
  }
  last = -1;
  for (int d = 0, i = now; i < nstep; i++) {
    d += !strcmp(steps[i].word, "until") || !strcmp(steps[i].word, "if");
    d -= !strcmp(steps[i].word, "end");
    if (!d) {
      now = i;
      done();
      return;
    }
  }
}

const char *play_shot;
void play_tick(void) {
  if (over) return;
  /* a pause left by the last step */
  if (at.wait > 0 && !at.t) {
    at.wait--;
    return;
  }
  static int ran = -1;
  if (ran != now) {
    ran = now;
    wf_log("[%4d s] %s:%d: %s %s", (int)G.time, steps[now].file,
           steps[now].line, steps[now].word, steps[now].what);
  }
  at.t++;
  const char *w = steps[now].what;
  if (at.t > 30 * 60 * 6) {
    fail("Nothing happens any more%s%s.",
         t_cb.active ? "; the script waits for " : "",
         t_cb.active ? t_cb.what : "");
    return;
  }
  if (G.errors) {
    fail("A script has stopped with an error.");
    return;
  }
  /* A thing that Kit has bumped into can open a screen of its own only if a tap
   * does so; everything else is a surprise. */
  bool menu = is("choose") || is("answer") || is("prove") || is("start") ||
              is("ends") || is("leave") || is("back") || is("expect") ||
              is("shot") || is("do") || is("note") || is("wait") || is("press");
  if (!screen_in_game() && !menu &&
      !((is("tap") || is("look") || is("stand")) && at.pressed) &&
      screen_name()[0]) {
    if (++at.presses > 90)
      fail("The screen %s has opened, and no step deals with it.",
           screen_name());
    return;
  }
  if (is("go"))
    do_go();
  else if (is("tap") || is("look") || is("stand"))
    do_tap();
  else if (is("choose"))
    do_choose();
  else if (is("answer"))
    do_answer();
  else if (is("prove"))
    do_prove();
  else if (is("solve"))
    do_solve();
  else if (is("start"))
    do_start();
  else if (is("leave"))
    do_leave();
  else if (is("ends"))
    do_ends();
  else if (is("until") || is("if") || is("end"))
    do_block();
  else if (is("back")) {
    if (screen_in_game() && !G.paused) {
      if (at.begun)
        done();
      else
        fail("No screen is open.");
    } else if (!at.begun) {
      pad_press("b");
      at.begun = true;
    }
  } else if (is("press")) {
    if (screen_in_game() && !G.paused && listen()) return;
    pad_press(w);
    done();
    at.wait = 4;
  } else if (is("expect")) {
    if (screen_in_game() && listen()) return;
    if (play_true(w))
      done();
    else
      fail("This is not so.");
  } else if (is("do")) {
    /* for experiments: a step that no player can do */
    script_eval(w);
    done();
  } else if (is("wait")) {
    if (at.t >= SDL_atoi(w)) done();
  } else if (is("note")) {
    note("%s", w);
    done();
  } else if (is("shot")) {
    play_shot = w;
    done();
  } else
    fail("There is no such word.");
}
