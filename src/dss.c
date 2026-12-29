#include "dss.h"
#include "prof.h"
#include <SDL3/SDL.h>

typedef struct {
  const u8 *p, *end;
  Model *m;
  bool bad;
  u8 *mem;
  size_t used;
} Rd;

int dss_count;
size_t dss_bytes;
static void *take(Model *m, size_t n) {
  void *p = calloc(1, n);
  if (!p) wf_fatal("Out of memory while loading %s/%s.", m->dir, m->file);
  m->bytes += n;
  return p;
}
/* Small pieces share blocks of 8 KB, and larger ones get their own of the right
   size: every clip of every person is a model, so waste adds up. The blocks of
   a model are chained through their first pointer. */
enum { BLOCK = 8192 };
static void *grab(Rd *r, size_t n) {
  n = (n + 15) & ~(size_t)15;
  bool own = n > BLOCK / 4;
  if (own || !r->mem || r->used + n > BLOCK) {
    u8 *b = take(r->m, own ? n + 16 : BLOCK);
    *(u8 **)b = r->m->arena;
    r->m->arena = b;
    if (own) return b + 16;
    r->mem = b;
    r->used = 16;
  }
  void *p = r->mem + r->used;
  r->used += n;
  return p;
}
static void *grab_mesh(Rd *r, size_t n) {
  u8 *b = take(r->m, n + 16);
  *(u8 **)b = r->m->mesh;
  r->m->mesh = b;
  r->m->mesh_bytes += n + 16;
  return b + 16;
}
static bool need(Rd *r, size_t n) {
  if (r->bad || (size_t)(r->end - r->p) < n) {
    r->bad = true;
    return false;
  }
  return true;
}
static u8 r8(Rd *r) { return need(r, 1) ? *r->p++ : 0; }
static u16 r16(Rd *r) {
  if (!need(r, 2)) return 0;
  u16 v = (u16)(r->p[0] | r->p[1] << 8);
  r->p += 2;
  return v;
}
static u32 r32(Rd *r) {
  if (!need(r, 4)) return 0;
  u32 v = r->p[0] | r->p[1] << 8 | r->p[2] << 16 | (u32)r->p[3] << 24;
  r->p += 4;
  return v;
}
static float rfx(Rd *r) { return FX((s32)r32(r)); }
static v3 rv3(Rd *r) {
  v3 v;
  v.x = rfx(r);
  v.y = rfx(r);
  v.z = rfx(r);
  return v;
}
static m34 rm(Rd *r, bool *scaled) {
  m34 m;
  m.x = rv3(r);
  m.y = rv3(r);
  m.z = rv3(r);
  m.t = rv3(r);
  u32 f = r32(r);
  if (scaled) *scaled = !(f & 1);
  return m;
}
static const char *rname(Rd *r) {
  u8 n = r8(r);
  if (!need(r, n)) return "";
  char *s = grab(r, (size_t)n + 1);
  memcpy(s, r->p, n);
  r->p += n;
  return s;
}
static float s10(u32 w, int sh, float k) {
  return (float)((s32)(w << (22 - sh)) >> 22) * k;
}
static int rref(Rd *r);
static int *rrefs(Rd *r, int n) {
  if (n < 0 || !need(r, (size_t)n * 2)) return NULL;
  int *a = grab(r, (size_t)n * sizeof *a + 1);
  for (int i = 0; i < n; i++) a[i] = rref(r);
  return a;
}

static void static_mesh(Rd *r, Node *n) {
  int ng = r8(r);
  v3 sc = rv3(r), tr = rv3(r);
  int words = n->type == 0x70 ? 4 : n->type == 0x73 ? 2 : 3, cap = 0;
  n->ngroup = ng;
  n->groups = grab(r, sizeof(Group) * (size_t)ng + 1);
  const u8 *save = r->p;
  for (int g = 0; g < ng; g++) {
    r8(r);
    int c = r16(r);
    cap += c;
    if (!need(r, (size_t)(c * words * 4))) return;
    r->p += c * words * 4;
  }
  r->p = save;
  n->verts = grab(r, sizeof(Vert) * (size_t)cap + 1);
  n->lo = V3(1e9f, 1e9f, 1e9f);
  n->hi = V3(-1e9f, -1e9f, -1e9f);
  int nbox = 0;
  n->boxes = grab(r, sizeof(Bounds) * (size_t)(cap / BOX_CORNERS + ng) + 1);
  for (int g = 0; g < ng; g++) {
    Group *gr = &n->groups[g];
    gr->mat = r8(r);
    gr->count = r16(r);
    gr->first = n->nvert;
    gr->at = nbox;
    for (int i = 0; i < gr->count; i++) {
      Vert *v = &n->verts[n->nvert++];
      u32 p = r32(r), uv = 0, nr, col = 0xffff;
      if (n->type <= 0x71) uv = r32(r);
      nr = r32(r);
      if (n->type == 0x70 || n->type == 0x72) col = r32(r);
      v->p = V3(s10(p, 0, 1 / 64.f) * sc.x + tr.x,
                s10(p, 10, 1 / 64.f) * sc.y + tr.y,
                s10(p, 20, 1 / 64.f) * sc.z + tr.z);
      v->n = V3(s10(nr, 0, 1 / 512.f), s10(nr, 10, 1 / 512.f),
                s10(nr, 20, 1 / 512.f));
      v->u = (float)(s16)uv / 256.f;
      v->v = (float)(s16)(uv >> 16) / 256.f;
      for (int k = 0; k < 3; k++)
        v->c[k] = (u8)(((col >> (5 * k)) & 31) * 255 / 31);
      v->c[3] = 255;
      Bounds *b = &n->boxes[gr->at + i / BOX_CORNERS];
      if (i % BOX_CORNERS == 0) {
        nbox++;
        b->lo = b->hi = v->p;
      }
      b->lo = V3(minf(b->lo.x, v->p.x), minf(b->lo.y, v->p.y),
                 minf(b->lo.z, v->p.z));
      b->hi = V3(maxf(b->hi.x, v->p.x), maxf(b->hi.y, v->p.y),
                 maxf(b->hi.z, v->p.z));
    }
    for (int i = gr->at; i < nbox; i++) {
      const Bounds *b = &n->boxes[i];
      n->lo = V3(minf(n->lo.x, b->lo.x), minf(n->lo.y, b->lo.y),
                 minf(n->lo.z, b->lo.z));
      n->hi = V3(maxf(n->hi.x, b->hi.x), maxf(n->hi.y, b->hi.y),
                 maxf(n->hi.z, b->hi.z));
    }
  }
}

static void skin_mesh(Rd *r, Node *n) {
  rv3(r);
  v3 sc = rv3(r); /* the translation cancels out, see scene_skin */
  n->nbone = r8(r);
  n->bones = grab(r, sizeof(SkinBone) * (size_t)n->nbone + 1);
  int cap = 0, used = 0;
  SkinRec *recs = NULL;
  for (int b = 0; b < n->nbone; b++) {
    SkinBone *sb = &n->bones[b];
    sb->bone = rref(r);
    sb->count = r16(r);
    sb->first = used;
    if (!need(r, (size_t)sb->count * 20)) {
      free(recs);
      return;
    }
    if (used + sb->count > cap) {
      cap = (used + sb->count) * 2;
      recs = realloc(recs, sizeof *recs * (size_t)cap);
    }
    v3 lo = V3(1e9f, 1e9f, 1e9f), hi = V3(-1e9f, -1e9f, -1e9f);
    for (int i = 0; i < sb->count; i++) {
      SkinRec *k = &recs[used++];
      s32 ix = (s32)r32(r);
      k->vert = ix < 0 ? ~ix : ix;
      v3 p = rv3(r);
      float w = rfx(r);
      k->p = V3(p.x * sc.x, p.y * sc.y, p.z * sc.z);
      k->w = w * sc.x;
      if (k->w > 1e-4f) {
        const v3 q = mul(k->p, 1 / k->w);
        lo = V3(minf(lo.x, q.x), minf(lo.y, q.y), minf(lo.z, q.z));
        hi = V3(maxf(hi.x, q.x), maxf(hi.y, q.y), maxf(hi.z, q.z));
      }
    }
    if (lo.x <= hi.x) {
      sb->mid = mul(add(lo, hi), 0.5f);
      sb->half = mul(sub(hi, lo), 0.5f);
    } else
      sb->half.x = -1; /* holds nothing */
  }
  n->recs = grab_mesh(r, sizeof(SkinRec) * (size_t)used + 1);
  if (used) memcpy(n->recs, recs, sizeof(SkinRec) * (size_t)used);
  free(recs);
  n->nskin = r16(r);
  int nuv = r16(r);
  if (!need(r, (size_t)nuv * 4)) return;
  const u8 *uvs = r->p;
  r->p += nuv * 4;
  for (int i = 0; i < used; i++)
    if (n->recs[i].vert >= n->nskin) {
      r->bad = true;
      return;
    }
  const u8 *save;
  int total = 0, ng = r8(r);
  save = r->p;
  for (int g = 0; g < ng; g++) {
    r8(r);
    int c = r16(r);
    total += c * 3;
    if (!need(r, (size_t)c * 12)) return;
    r->p += c * 12;
  }
  r->p = save;
  if (total && !n->nskin) {
    r->bad = true;
    return;
  }
  enum { MOST = 65535 }; /* points of a group: more do not fit into an index */
  n->groups =
      grab_mesh(r, sizeof(Group) * (size_t)(ng + total / (MOST - 2)) + 1);
  n->corner = grab_mesh(r, sizeof(u16) * (size_t)total + 1);
  n->index = grab_mesh(r, sizeof(u16) * (size_t)total + 1);
  /* The points of a group are found through their skin vertex: "of" has the
   * last one with it, "before" the one before that. */
  static struct {
    Vert v;
    u16 skin;
    int before;
  } *made;
  static int cap_made;
  static int *of, cap_of;
  int np = 0;
  if (total > cap_made) {
    cap_made = total;
    made = realloc(made, sizeof *made * (size_t)total);
  }
  if (n->nskin > cap_of) {
    cap_of = n->nskin;
    of = realloc(of, sizeof *of * (size_t)cap_of);
  }
  for (int g = 0; g < ng; g++) {
    const int mat = r8(r), c = r16(r);
    Group *gr = NULL;
    for (int t = 0; t < c; t++) {
      int v[3], uv[3];
      if (!gr || gr->points > MOST - 3) {
        gr = &n->groups[n->ngroup++];
        *gr = (Group){.mat = mat, .first = n->ncorner, .at = np};
        memset(of, 255, sizeof *of * (size_t)n->nskin);
      }
      for (int k = 0; k < 3; k++) v[k] = r16(r);
      for (int k = 0; k < 3; k++) uv[k] = r16(r);
      for (int k = 0; k < 3; k++) {
        if (v[k] >= n->nskin || uv[k] >= nuv) {
          r->bad = true;
          return;
        }
        const u8 *q = uvs + uv[k] * 4;
        const float x = (float)(s16)(q[0] | q[1] << 8) / 256.f,
                    y = (float)(s16)(q[2] | q[3] << 8) / 256.f;
        int i = of[v[k]];
        while (i >= 0 && (made[i].v.u != x || made[i].v.v != y))
          i = made[i].before;
        if (i < 0) {
          i = np++;
          made[i].v = (Vert){.u = x, .v = y, .c = {255, 255, 255, 255}};
          made[i].skin = (u16)v[k];
          made[i].before = of[v[k]];
          of[v[k]] = i;
          gr->points++;
        }
        n->corner[n->ncorner] = (u16)v[k];
        n->index[n->ncorner++] = (u16)(i - gr->at);
        gr->count++;
      }
    }
  }
  n->nvert = np;
  n->verts = grab_mesh(r, sizeof(Vert) * (size_t)np + 1);
  n->point = grab_mesh(r, sizeof(u16) * (size_t)np + 1);
  for (int i = 0; i < np; i++) {
    n->verts[i] = made[i].v;
    n->point[i] = made[i].skin;
  }
}

static int rref(Rd *r) {
  int id = r16(r);
  if (!id || r->bad) return 0;
  if (id > r->m->n) {
    r->bad = true;
    return 0;
  }
  Node *n = &r->m->nodes[id];
  if (n->type) return id;
  n->type = r8(r);
  n->name = "";
  switch (n->type) {
    case 0x10:
    case 0x11:
    case 0x12:
    case 0x13:
    case 0x14:
      n->name = rname(r);
      n->nchild = r16(r);
      n->child = rrefs(r, n->nchild);
      for (int i = 0; i < n->nchild && !r->bad; i++)
        if (!r->m->nodes[n->child[i]].parent)
          r->m->nodes[n->child[i]].parent = id;
      if (n->type != 0x10) n->xf = rref(r);
      if (n->type == 0x12) {
        n->shape = rref(r);
        n->mat = rref(r);
      }
      if (n->type == 0x13) n->path = rref(r);
      break;
    case 0x20:
    case 0x40:
    case 0x50:
      n->m = rm(r, &n->scaled);
      rm(r, NULL);
      break;
    case 0x21:
    case 0x31:
    case 0x41:
      for (int i = 0; i < 3; i++) n->ref[i] = rref(r);
      break;
    case 0x22:
      n->fps = (float)r32(r);
      n->nseq = r8(r);
      if (!need(r, (size_t)n->nseq * 52)) break;
      n->seq = grab(r, sizeof(m34) * (size_t)n->nseq);
      for (int i = 0; i < n->nseq; i++) {
        bool s;
        n->seq[i] = rm(r, &s);
        n->scaled |= s;
      }
      break;
    case 0x23:
    case 0x24:
    case 0x30:
      n->pos = rv3(r);
      break;
    case 0x32:
      n->ref[0] = rref(r);
      n->nmix = r8(r);
      n->mix = grab(r, sizeof(int) * (size_t)n->nmix + 1);
      n->mixw = grab(r, sizeof(int) * (size_t)n->nmix + 1);
      for (int i = 0; i < n->nmix; i++) {
        n->mix[i] = rref(r);
        n->mixw[i] = rref(r);
      }
      break;
    case 0x60:
      n->val = rfx(r);
      break;
    case 0x61:
    case 0x62:
      n->nkeys = r16(r);
      n->keys = grab(r, sizeof(BezKey) * (size_t)n->nkeys + 1);
      for (int i = 0; i < n->nkeys && !r->bad; i++) {
        BezKey *k = &n->keys[i];
        k->t = rfx(r);
        if (n->type == 0x61) {
          k->inv = rfx(r);
          k->c3 = rfx(r);
          k->c2 = rfx(r);
          k->c1 = rfx(r);
          k->c0 = rfx(r);
        } else {
          k->inv = 1;
          k->c1 = rfx(r);
          k->c0 = rfx(r);
        }
      }
      break;
    case 0x70:
    case 0x71:
    case 0x72:
    case 0x73:
      static_mesh(r, n);
      break;
    case 0x74:
      skin_mesh(r, n);
      break;
    case 0x75:
      n->mfps = (float)r32(r);
      n->nitem = r16(r);
      n->item = rrefs(r, n->nitem);
      break;
    case 0x80:
      n->nkeys = r16(r);
      n->pkeys = grab(r, sizeof(PathKey) * (size_t)n->nkeys + 1);
      for (int i = 0; i < n->nkeys && !r->bad; i++) {
        PathKey *k = &n->pkeys[i];
        k->t = rfx(r);
        k->c3 = rv3(r);
        k->c2 = rv3(r);
        k->c1 = rv3(r);
        k->c0 = rv3(r);
      }
      break;
    case 0x90:
      n->nitem = r16(r);
      n->item = rrefs(r, n->nitem);
      break;
    case 0x91:
      n->colour = r16(r);
      break;
    case 0x92:
      n->tex = rname(r);
      n->difamb = r32(r);
      break;
    case 0x93:
      break;
    case 0x94:
      n->mfps = rfx(r);
      n->mofs = rfx(r);
      n->nitem = r16(r);
      n->item = rrefs(r, n->nitem);
      break;
    case 0xA0:
      n->xf = rref(r);
      n->name = rname(r);
      for (int i = 0; i < 16; i++) n->proj[i] = rfx(r);
      break;
    default:
      r->bad = true;
  }
  return id;
}

static void collect(Model *m, int id, int depth) {
  Node *n = &m->nodes[id];
  if (depth > 64) return;
  if (n->type == 0x12) m->render[m->nrender++] = id;
  for (int i = 0; i < n->nchild; i++) collect(m, n->child[i], depth + 1);
}

static Model **cache;
static int ncache;

static void blocks_free(u8 *b) {
  while (b) {
    u8 *nx = *(u8 **)b;
    free(b);
    b = nx;
  }
}
static void model_free(Model *m) {
  if (m->like) m->like->users--; /* it is still there: users kept it */
  blocks_free(m->arena);
  blocks_free(m->mesh);
  free(m->nodes);
  free(m->render);
  free(m);
}

/* ---- one mesh for all clips of a person ---- */

int dss_next_skin(const Model *m, int i) {
  while (++i <= m->n)
    if (m->nodes[i].type == 0x74) return i;
  return 0;
}
/* Each file rounds in its own way, see dss_same_points. The bones may have
 * other numbers, but they come in the same order. */
static bool same_mesh(const Node *a, const Node *b) {
#define SAME(what, n) !memcmp(a->what, b->what, sizeof *a->what *(size_t)(n))
  if (!dss_same_points(a, b) || a->ngroup != b->ngroup ||
      a->nvert != b->nvert || !SAME(groups, a->ngroup) ||
      !SAME(index, a->ncorner) || !SAME(point, a->nvert) ||
      !SAME(verts, a->nvert))
    return false;
#undef SAME
  int k = 0;
  for (int i = 0; i < a->nbone; i++) k += a->bones[i].count;
  while (k--)
    if (fabsf(a->recs[k].w - b->recs[k].w) > 0.005f) return false;
  return true;
}
static void share_mesh(Model *m) {
  for (int c = 0; c < ncache && dss_next_skin(m, 0); c++) {
    Model *o = cache[c];
    if (o->like || !o->from_package || SDL_strcasecmp(o->dir, m->dir)) continue;
    int i = 0, j = 0;
    do {
      i = dss_next_skin(m, i);
      j = dss_next_skin(o, j);
    } while (i && j && same_mesh(&m->nodes[i], &o->nodes[j]));
    if (i || j) continue;
    while ((i = dss_next_skin(m, i))) {
      j = dss_next_skin(o, j);
      Node *a = &m->nodes[i];
      const Node *b = &o->nodes[j];
      a->groups = b->groups;
      a->recs = b->recs;
      a->corner = b->corner;
      a->index = b->index;
      a->verts = b->verts;
      a->point = b->point;
      for (int k = 0; k < a->nbone; k++) {
        a->bones[k].mid = b->bones[k].mid;
        a->bones[k].half = b->bones[k].half;
      }
    }
    blocks_free(m->mesh);
    m->mesh = NULL;
    m->bytes -= m->mesh_bytes;
    m->mesh_bytes = 0;
    m->like = o;
    o->users++;
    return;
  }
}

static Model *load(const char *dir, const char *file) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", dir, file);
  size_t sz;
  u8 *d = vfs_read(path, &sz);
  if (!d) {
    wf_log("warning: model %s not found", path);
    return NULL;
  }
  Model *m = calloc(1, sizeof *m);
  Rd r = {d, d + sz, m, false, NULL, 0};
  snprintf(m->dir, sizeof m->dir, "%s", dir);
  snprintf(m->file, sizeof m->file, "%s", file);
  m->n = r16(&r);
  m->nodes = take(m, ((size_t)m->n + 1) * sizeof(Node));
  rref(&r);
  if (r.bad || r.p != r.end || m->nodes[1].type != 0x11) {
    wf_log("warning: model %s is damaged (offset %d of %d)", path,
           (int)(r.p - d), (int)sz);
    SDL_free(d);
    model_free(m);
    return NULL;
  }
  SDL_free(d);
  m->render = malloc(sizeof(int) * ((size_t)m->n * 4 + 1));
  collect(m, 1, 0);
  for (int i = 1; i <= m->n; i++)
    if (m->nodes[i].nvert) m->has_mesh = true;
  if ((m->from_package = vfs_owner(path) != 0)) share_mesh(m);
  cache = realloc(cache, sizeof *cache * (size_t)(ncache + 1));
  cache[ncache++] = m;
  dss_count = ncache;
  dss_bytes += m->bytes;
  return m;
}
Model *dss_load(const char *dir, const char *file) {
  for (int i = 0; i < ncache; i++)
    if (!SDL_strcasecmp(cache[i]->dir, dir) &&
        !SDL_strcasecmp(cache[i]->file, file))
      return cache[i];
  const int was = prof(P_LOADING);
  Model *m = load(dir, file);
  prof(was);
  return m;
}
static u32 leavings;
void dss_sweep(void (*gone)(Model *), bool (*enough)(void)) {
  while (!enough || !enough()) {
    int k = -1;
    for (int i = 0; i < ncache; i++)
      if (!cache[i]->users && (k < 0 || cache[i]->left < cache[k]->left)) k = i;
    if (k < 0) break;
    Model *m = cache[k];
    cache[k] = cache[--ncache];
    dss_bytes -= m->bytes;
    if (gone) gone(m);
    model_free(m);
  }
  dss_count = ncache;
}

int dss_find(const Model *m, const char *name) {
  for (int i = 1; i <= m->n; i++) {
    u8 t = m->nodes[i].type;
    if (((t >= 0x10 && t <= 0x14) || t == 0xA0) &&
        !strcmp(m->nodes[i].name, name))
      return i;
  }
  return 0;
}
float dss_length(const Model *m) {
  float best = 0;
  for (int i = 1; i <= m->n; i++) {
    const Node *n = &m->nodes[i];
    float l = 0;
    if (n->type == 0x22 && n->nseq > 1 && n->fps > 0)
      l = (float)n->nseq / n->fps;
    if ((n->type == 0x61 || n->type == 0x62) && n->nkeys)
      l = n->keys[n->nkeys - 1].t;
    if (l > best) best = l;
  }
  return best;
}

/* ---- evaluation ---- */

static float value(const Model *m, int id, double time) {
  const Node *n = &m->nodes[id];
  if (n->type == 0x60) return n->val;
  if (!n->nkeys) return 0;
  float end = n->keys[n->nkeys - 1].t, t = end > 0 ? (float)fmod(time, end) : 0;
  int i = 0;
  while (i + 1 < n->nkeys && n->keys[i + 1].t <= t) i++;
  const BezKey *k = &n->keys[i];
  float u = (t - k->t) * k->inv;
  return ((k->c3 * u + k->c2) * u + k->c1) * u + k->c0;
}
static v3 path_point(const Node *p, float t) {
  int i = 0;
  if (!p->nkeys) return V3(0, 0, 0);
  if (t >= p->pkeys[p->nkeys - 1].t) t = p->pkeys[0].t;
  while (i + 2 < p->nkeys && p->pkeys[i + 1].t <= t) i++;
  const PathKey *k = &p->pkeys[i];
  float d = i + 1 < p->nkeys ? p->pkeys[i + 1].t - k->t : 1,
        u = d > 0 ? (t - k->t) / d : 0;
  return add(mul(add(mul(add(mul(k->c3, u), k->c2), u), k->c1), u), k->c0);
}

static m34 local_matrix(Scene *s, int xf, const m34 *parent, bool *world) {
  const Model *m = s->model;
  const Node *n = &m->nodes[xf];
  *world = false;
  switch (n->type) {
    case 0x20:
      return n->m;
    case 0x22: {
      if (!n->nseq) return m_id();
      double f = s->time * n->fps;
      if (f < 0) f = 0;
      double fl = floor(f);
      int i = (int)fmod(fl, n->nseq);
      float a = (float)(f - fl);
      const m34 *p = &n->seq[i], *q = &n->seq[(i + 1) % n->nseq];
      return (m34){mix(p->x, q->x, a), mix(p->y, q->y, a), mix(p->z, q->z, a),
                   mix(p->t, q->t, a)};
    }
    case 0x21: {
      m34 r = m_id();
      const Node *p = &m->nodes[n->ref[0]], *q = &m->nodes[n->ref[1]],
                 *k = &m->nodes[n->ref[2]];
      if (q->type == 0x40)
        r = q->m;
      else if (q->type == 0x41) {
        float a[3];
        for (int i = 0; i < 3; i++) a[i] = value(m, q->ref[i], s->time);
        float cx = cosf(a[0]), sx = sinf(a[0]), cy = cosf(a[1]),
              sy = sinf(a[1]), cz = cosf(a[2]), sz = sinf(a[2]);
        m34 rx = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}, {0, 0, 0}},
            ry = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}, {0, 0, 0}},
            rz = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}, {0, 0, 0}};
        r = m_mul(&ry, &rx);
        r = m_mul(&rz, &r);
      }
      if (k->type == 0x50) r = m_mul(&r, &k->m);
      if (p->type == 0x30)
        r.t = p->pos;
      else if (p->type == 0x31)
        r.t = V3(value(m, p->ref[0], s->time), value(m, p->ref[1], s->time),
                 value(m, p->ref[2], s->time));
      else if (p->type == 0x32) {
        float t = value(m, p->ref[0], s->time), w = 0;
        v3 a = {0, 0, 0};
        for (int i = 0; i < p->nmix; i++) {
          float g = value(m, p->mixw[i], s->time);
          const Node *sp = &m->nodes[p->mix[i]];
          m34 sm;
          if (!sp->path) continue;
          scene_node_world(s, p->mix[i], &sm);
          a = mad(a, m_pt(&sm, path_point(&m->nodes[sp->path], t)), g);
          w += g;
        }
        r.t = w > 0 ? mul(a, 1 / w) : a;
      }
      return r;
    }
    case 0x23:
    case 0x24: {
      m34 r;
      *world = true;
      r.t = m_pt(parent, n->pos);
      if (n->type == 0x23) {
        r.x = mul(s->cam_right, -1);
        r.y = s->cam_back;
        r.z = s->cam_up;
      } else {
        r.x = V3(-s->cam_right.x, -s->cam_right.y, 0);
        r.x = dot(r.x, r.x) > 1e-10f ? norm(r.x) : V3(1, 0, 0);
        r.z = V3(0, 0, 1);
        r.y = cross(r.z, r.x);
      }
      return r;
    }
  }
  return m_id();
}

static void eval(Scene *s, int id, const m34 *parent, u8 vis, int depth) {
  const Node *n = &s->model->nodes[id];
  m34 w = *parent;
  bool world;
  if (depth > 64 || s->flags[id] & NF_GONE) return;
  if (n->xf) {
    m34 l = local_matrix(s, n->xf, parent, &world);
    w = world ? l : m_mul(parent, &l);
  }
  if (n->type == 0x12) vis &= s->flags[id];
  s->world[id] = w;
  s->vis[id] = vis;
  for (int i = 0; i < n->nchild; i++)
    eval(s, n->child[i], &s->world[id], vis, depth + 1);
}
void scene_eval(Scene *s, double time) {
  m34 id = m_id();
  s->time = time;
  const int was = prof(P_ANIMATION);
  memset(s->vis, 0, (size_t)s->model->n + 1);
  eval(s, 1, &id, NF_DRAW | NF_PICK, 0);
  prof(was);
}

/* World matrix without a full evaluation; used for cameras, waypoints and
 * splines. */
bool scene_node_world(Scene *s, int id, m34 *out) {
  const Model *m = s->model;
  int chain[64], n = 0;
  m34 w = m_id();
  bool world;
  if (!id) return false;
  for (int i = id; i && n < 64; i = m->nodes[i].parent) chain[n++] = i;
  while (n--) {
    const Node *k = &m->nodes[chain[n]];
    if (!k->xf) continue;
    m34 l = local_matrix(s, k->xf, &w, &world);
    w = world ? l : m_mul(&w, &l);
  }
  *out = w;
  return true;
}

void scene_init(Scene *s, const Model *m) {
  memset(s, 0, sizeof *s);
  s->model = m;
  ((Model *)m)->users++;
  s->flags = calloc((size_t)m->n + 1, 1);
  s->vis = calloc((size_t)m->n + 1, 1);
  s->world = calloc((size_t)m->n + 1, sizeof(m34));
  s->cam_right = V3(1, 0, 0);
  s->cam_up = V3(0, 0, 1);
  s->cam_back = V3(0, -1, 0);
  for (int i = 1; i <= m->n; i++) {
    s->flags[i] = NF_DRAW | NF_PICK;
    if (m->nodes[i].type == 0x12)
      for (const char *p = m->nodes[i].name; *p && strchr("?-^*", *p); p++) {
        if (*p == '?') s->flags[i] &= (u8)~NF_DRAW;
        if (*p == '-') s->flags[i] &= (u8)~NF_PICK;
      }
  }
}
void scene_free(Scene *s) {
  Model *m = (Model *)s->model;
  if (m && !--m->users) m->left = ++leavings;
  free(s->flags);
  free(s->vis);
  free(s->world);
  memset(s, 0, sizeof *s);
}
void scene_mark(Scene *s, int id, u8 set, u8 clear) {
  if (id) s->flags[id] = (u8)((s->flags[id] | set) & ~clear);
}

/* ---- rays ---- */

static bool tri(v3 o, v3 d, v3 a, v3 b, v3 c, float *t) {
  v3 e1 = sub(b, a), e2 = sub(c, a), n = cross(e1, e2);
  float dn = dot(n, d);
  if (dn >= 0) return false; /* back face */
  v3 ao = sub(o, a);
  float h = -dot(n, ao) / dn;
  if (h < 0 || h > *t) return false;
  v3 q = mad(ao, d, h);
  float nn = dot(n, n);
  const float eps = 1e-3f;
  float u = dot(cross(q, e2), n) / nn, v = dot(cross(e1, q), n) / nn;
  if (u < -eps || v < -eps || u + v > 1 + eps) return false;
  *t = h;
  return true;
}
static bool box_ray(v3 lo, v3 hi, v3 o, v3 d, float tmax) {
  float t0 = 0, t1 = tmax;
  const float *L = &lo.x, *H = &hi.x, *O = &o.x, *D = &d.x;
  for (int i = 0; i < 3; i++) {
    float l = L[i] - 1e-3f, h = H[i] + 1e-3f;
    if (fabsf(D[i]) < 1e-12f) {
      if (O[i] < l || O[i] > h) return false;
      continue;
    }
    float a = (l - O[i]) / D[i], b = (h - O[i]) / D[i];
    if (a > b) {
      float x = a;
      a = b;
      b = x;
    }
    if (a > t0) t0 = a;
    if (b < t1) t1 = b;
    if (t0 > t1) return false;
  }
  return true;
}

bool scene_ray(const Scene *s, v3 o, v3 d, float max_t, Hit *hit) {
  const Model *m = s->model;
  bool any = false;
  float best = max_t;
  for (int r = 0; r < m->nrender; r++) {
    int id = m->render[r];
    const Node *n = &m->nodes[id], *sh = &m->nodes[n->shape];
    if (!(s->vis[id] & NF_PICK) || !sh->nvert || sh->type == 0x74) continue;
    m34 inv = m_inv(&s->world[id]);
    v3 lo = m_pt(&inv, o), ld = m_dir(&inv, d); /* t keeps world units */
    if (!box_ray(sh->lo, sh->hi, lo, ld, best)) continue;
    /* A mirrored matrix flips the winding, as it does on screen. */
    for (int i = 0; i + 2 < sh->nvert; i += 3) {
      v3 a = sh->verts[i].p, b = sh->verts[i + 1].p, c = sh->verts[i + 2].p;
      if (!tri(lo, ld, a, b, c, &best)) continue;
      any = true;
      if (hit) {
        v3 k = cross(sub(b, a), sub(c, a));
        hit->n = norm(V3(dot(V3(inv.x.x, inv.x.y, inv.x.z), k),
                         dot(V3(inv.y.x, inv.y.y, inv.y.z), k),
                         dot(V3(inv.z.x, inv.z.y, inv.z.z), k)));
        hit->t = best;
        hit->node = id;
        hit->p = mad(o, d, best);
      }
    }
  }
  return any;
}

/* The same for up to 16 directions from one point. t: how far each may go, and
   then how far it came. Because they begin at the same point, most of the work
   is done once for all of them, and what turns its back to that point is left
   out at once. */
void scene_rays(const Scene *s, v3 o, const v3 *d, float *t, int n) {
  const Model *m = s->model;
  v3 ld[16];
  int at[16];
  for (int r = 0; r < m->nrender; r++) {
    int id = m->render[r], q = 0;
    const Node *sh = &m->nodes[m->nodes[id].shape];
    if (!(s->vis[id] & NF_PICK) || !sh->nvert || sh->type == 0x74) continue;
    const m34 inv = m_inv(&s->world[id]);
    const v3 lo = m_pt(&inv, o);
    for (int k = 0; k < n && k < 16; k++) {
      ld[q] = m_dir(&inv, d[k]);
      if (box_ray(sh->lo, sh->hi, lo, ld[q], t[k])) at[q++] = k;
    }
    for (int i = 0; q && i + 2 < sh->nvert; i += 3) {
      const v3 a = sh->verts[i].p, e1 = sub(sh->verts[i + 1].p, a),
               e2 = sub(sh->verts[i + 2].p, a), k = cross(e1, e2),
               ao = sub(lo, a);
      const float high = dot(k, ao);
      if (high < 0) continue;
      for (int j = 0; j < q; j++) {
        const float dn = -dot(k, ld[j]);
        if (dn <= 0 || high > dn * t[at[j]]) continue;
        const float h = high / dn, nn = dot(k, k), eps = 1e-3f;
        const v3 p = mad(ao, ld[j], h);
        const float u = dot(cross(p, e2), k) / nn,
                    v = dot(cross(e1, p), k) / nn;
        if (u >= -eps && v >= -eps && u + v <= 1 + eps) t[at[j]] = h;
      }
    }
  }
}

bool scene_bounds(const Scene *s, v3 *lo, v3 *hi) {
  const Model *m = s->model;
  bool any = false;
  *lo = V3(1e9f, 1e9f, 1e9f);
  *hi = V3(-1e9f, -1e9f, -1e9f);
  for (int r = 0; r < m->nrender; r++) {
    int id = m->render[r];
    const Node *sh = &m->nodes[m->nodes[id].shape];
    if (!(s->vis[id] & NF_DRAW) || !sh->nvert || sh->type == 0x74) continue;
    for (int c = 0; c < 8; c++) {
      v3 p = m_pt(&s->world[id],
                  V3(c & 1 ? sh->hi.x : sh->lo.x, c & 2 ? sh->hi.y : sh->lo.y,
                     c & 4 ? sh->hi.z : sh->lo.z));
      *lo = V3(fminf(lo->x, p.x), fminf(lo->y, p.y), fminf(lo->z, p.z));
      *hi = V3(fmaxf(hi->x, p.x), fmaxf(hi->y, p.y), fmaxf(hi->z, p.z));
    }
    any = true;
  }
  return any;
}

/* ---- skinning ---- */

/* The weights of a vertex (W * scale) add up to 1, so the mesh translation and
   the render node's own matrix cancel out and the bones give scene-space
   positions directly. */
void scene_skin(const Scene *s, const Node *n, v3 *p, v3 *q) {
  memset(p, 0, sizeof *p * (size_t)n->nskin);
  memset(q, 0, sizeof *q * (size_t)n->nskin);
  for (int b = 0; b < n->nbone; b++) {
    const SkinBone *sb = &n->bones[b];
    const m34 *w = &s->world[sb->bone];
    for (int i = sb->first; i < sb->first + sb->count; i++) {
      const SkinRec *k = &n->recs[i];
      p[k->vert] = add(p[k->vert], add(m_dir(w, k->p), mul(w->t, k->w)));
    }
  }
  for (int i = 0; i + 2 < n->ncorner; i += 3) {
    int a = n->corner[i], b = n->corner[i + 1], c = n->corner[i + 2];
    v3 f = cross(sub(p[b], p[a]), sub(p[c], p[a]));
    q[a] = add(q[a], f);
    q[b] = add(q[b], f);
    q[c] = add(q[c], f);
  }
  for (int i = 0; i < n->nskin; i++) q[i] = norm(q[i]);
}
/* A vertex is a mean of the places where its bones would put it. So it lies
 * between them, and the boxes of all bones together hold the mesh in any pose.
 */
void scene_skin_box(const Scene *s, v3 *lo, v3 *hi) {
  const Model *m = s->model;
  const float more =
      0.02f; /* the weights are rounded, and do not add up to exactly 1 */
  for (int r = 0; r < m->nrender; r++) {
    const int id = m->render[r];
    const Node *n = &m->nodes[m->nodes[id].shape];
    if (n->type != 0x74 || !(s->vis[id] & NF_DRAW)) continue;
    for (int b = 0; b < n->nbone; b++) {
      const SkinBone *k = &n->bones[b];
      const m34 *w = &s->world[k->bone];
      const v3 c = m_pt(w, k->mid), h = k->half;
      if (h.x < 0) continue;
      const v3 e = V3(fabsf(w->x.x) * h.x + fabsf(w->y.x) * h.y +
                          fabsf(w->z.x) * h.z + more,
                      fabsf(w->x.y) * h.x + fabsf(w->y.y) * h.y +
                          fabsf(w->z.y) * h.z + more,
                      fabsf(w->x.z) * h.x + fabsf(w->y.z) * h.y +
                          fabsf(w->z.z) * h.z + more);
      *lo = V3(fminf(lo->x, c.x - e.x), fminf(lo->y, c.y - e.y),
               fminf(lo->z, c.z - e.z));
      *hi = V3(fmaxf(hi->x, c.x + e.x), fmaxf(hi->y, c.y + e.y),
               fmaxf(hi->z, c.z + e.z));
    }
  }
}
bool dss_same_skin(const Node *a, const Node *b) {
  return a->type == 0x74 && b->type == 0x74 && a->ncorner == b->ncorner &&
         a->nskin == b->nskin &&
         (a->corner == b->corner ||
          !memcmp(a->corner, b->corner, sizeof(u16) * (size_t)a->ncorner));
}
/* The clips of a character are files of their own, with their own rounding. */
bool dss_same_points(const Node *a, const Node *b) {
  if (a->recs == b->recs) return true; /* they share one mesh */
  if (!dss_same_skin(a, b) || a->nbone != b->nbone) return false;
  for (int i = 0, k = 0; i < a->nbone; i++) {
    if (a->bones[i].count != b->bones[i].count) return false;
    for (const int end = k + a->bones[i].count; k < end; k++) {
      const v3 e = sub(a->recs[k].p, b->recs[k].p);
      if (a->recs[k].vert != b->recs[k].vert || dot(e, e) > 0.005f * 0.005f)
        return false;
    }
  }
  return true;
}
/* Which bones hold a point: "holds" gets their number, and "of" the bones. A
 * bone can have several records for the same point. */
static bool skin_holds(const Node *n, u8 *holds, u8 (*of)[SKIN_HOLDS]) {
  if (n->nbone > SKIN_BONES) return false;
  for (int b = 0; b < n->nbone; b++)
    for (int i = n->bones[b].first; i < n->bones[b].first + n->bones[b].count;
         i++) {
      const int v = n->recs[i].vert;
      int k = 0;
      while (k < holds[v] && of[v][k] != b) k++;
      if (k == SKIN_HOLDS) return false;
      if (k == holds[v]) of[v][holds[v]++] = (u8)b;
    }
  return true;
}
bool dss_chip_skin(const Node *n) {
  u8 *t = calloc((size_t)n->nskin + 1, 1 + SKIN_HOLDS);
  const bool fits = skin_holds(n, t, (u8(*)[SKIN_HOLDS])(t + n->nskin));
  free(t);
  return fits;
}
/* The processor works out the normals anew in every pose. On the chip they go
   along with the bones: each bone adds the normal as it is in its own space,
   times its weight. A skirt between two legs bends more than that, so this is
   the mean of what it is in POSES moments of the clip. */
void scene_skin_points(Scene *s, const Node *n, SkinVert *out) {
  enum { POSES = 4 };
  const float length = dss_length(s->model);
  const size_t all = (size_t)n->nskin + 1;
  SkinVert *at = calloc(all, sizeof *at);
  u8 *t = calloc(all, 1 + SKIN_HOLDS),
     (*of)[SKIN_HOLDS] = (u8(*)[SKIN_HOLDS])(t + n->nskin);
  v3 *p = malloc(sizeof *p * 2 * all), *q = p + all,
     (*sum)[SKIN_HOLDS] = calloc(all, sizeof *sum);
  skin_holds(n, t, of);
  for (int b = 0; b < n->nbone; b++)
    for (int i = n->bones[b].first; i < n->bones[b].first + n->bones[b].count;
         i++) {
      const SkinRec *r = &n->recs[i];
      int k = 0;
      while (of[r->vert][k] != b || k >= t[r->vert]) k++;
      SkinVert *v = &at[r->vert];
      v->bone[k] = (u8)b;
      v->at[k].p = add(v->at[k].p, r->p);
      v->at[k].w += r->w;
    }
  for (int j = 0; j < POSES; j++) {
    m34 back[SKIN_BONES];
    scene_eval(s, length * (float)j / POSES);
    scene_skin(s, n, p, q);
    for (int b = 0; b < n->nbone; b++)
      back[b] = m_inv(&s->world[n->bones[b].bone]);
    for (int i = 0; i < n->nskin; i++)
      for (int k = 0; k < t[i]; k++)
        sum[i][k] = add(sum[i][k], norm(m_dir(&back[at[i].bone[k]], q[i])));
  }
  for (int i = 0; i < n->nskin; i++)
    for (int k = 0; k < t[i]; k++) {
      const v3 m = mul(norm(sum[i][k]), 32767 * clampf(at[i].at[k].w, 0, 1));
      at[i].n[k][0] = (s16)m.x;
      at[i].n[k][1] = (s16)m.y;
      at[i].n[k][2] = (s16)m.z;
    }
  for (int i = 0; i < n->nvert; i++) {
    out[i] = at[n->point[i]];
    out[i].u = n->verts[i].u;
    out[i].v = n->verts[i].v;
  }
  free(at);
  free(t);
  free(p);
  free(sum);
}

const Node *dss_material(const Model *m, int mat, int index, double time) {
  for (int guard = 0; guard < 16; guard++) {
    const Node *n = &m->nodes[mat];
    if (n->type == 0x90 && n->nitem)
      mat = n->item[index % n->nitem];
    else if (n->type == 0x94 && n->nitem)
      mat = n->item[(int)fmod(floor((time + n->mofs) * n->mfps), n->nitem)];
    else
      return n;
  }
  return &m->nodes[mat];
}
