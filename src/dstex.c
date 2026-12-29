/* Reads and writes .dstex textures. */
#include "dstex.h"

static const u8 BITS[8] = {0, 8, 2, 4,
                           8, 0, 8, 16}; /* per pixel, for each format */
static size_t pixel_bytes(int format, int w, int h) {
  return ((size_t)w * (size_t)h * BITS[format] + 7) / 8;
}
static u8 wide(int v, int top) { return (u8)(v * 255 / top); }
static int narrow(int v, int top) { return (v * top + 127) / 255; }
static int key_of(const u8 *q) {
  return narrow(q[0], 31) | narrow(q[1], 31) << 5 | narrow(q[2], 31) << 10;
}
static void colour_of(int key, u8 *q) {
  for (int k = 0; k < 3; k++) q[k] = wide(key >> (5 * k) & 31, 31);
}

u8 *dstex_read(const u8 *d, size_t n, Dstex *t) {
  if (!d || n < 5) return NULL;
  int f = d[0], w = d[1] | d[2] << 8, h = d[3] | d[4] << 8, np = 0;
  size_t at = 5;
  if (f > 7 || !BITS[f] || w < 1 || h < 1 || w > 1024 || h > 1024) return NULL;
  if (f != DSTEX_DIRECT) {
    if (n < 7) return NULL;
    np = d[5] | d[6] << 8;
    at = 7;
  }
  if (np > 256 || n - at < (size_t)np * 2 + pixel_bytes(f, w, h)) return NULL;
  u8 pal[256][4] = {0};
  const u8 *p = d + at;
  for (int i = 0; i < np;
       i++, p += 2) { /* only the first colour can be the invisible one */
    int c = p[0] | p[1] << 8;
    colour_of(c, pal[i]);
    pal[i][3] = i == 0 && !dstex_soft(f) && !(c & 0x8000) ? 0 : 255;
  }
  u8 *o = malloc((size_t)w * (size_t)h * 4);
  if (!o) return NULL;
  u8 *q = o;
  const int all = w * h;
#define TEXELS for (int i = 0; i < all; i++, q += 4)
  switch (f) {
    case DSTEX_A3I5:
      TEXELS {
        memcpy(q, pal[p[i] & 31], 4);
        q[3] = wide(p[i] >> 5, 7);
      }
      break;
    case DSTEX_A5I3:
      TEXELS {
        memcpy(q, pal[p[i] & 7], 4);
        q[3] = wide(p[i] >> 3, 31);
      }
      break;
    case DSTEX_4:
      TEXELS memcpy(q, pal[p[i >> 2] >> ((i & 3) * 2) & 3], 4);
      break;
    case DSTEX_16:
      TEXELS memcpy(q, pal[p[i >> 1] >> ((i & 1) * 4) & 15], 4);
      break;
    case DSTEX_256:
      TEXELS memcpy(q, pal[p[i]], 4);
      break;
    case DSTEX_DIRECT:
      TEXELS {
        int c = p[i * 2] | p[i * 2 + 1] << 8;
        colour_of(c, q);
        q[3] = c & 0x8000 ? 255 : 0;
      }
  }
#undef TEXELS
  *t = (Dstex){w, h, f, np, np};
  return o;
}

/* ---- fewer colours: median cut, then k-means ---- */

enum { ALL = 32768 }; /* colours of 15 bits */
typedef struct {
  int from, n, axis;
  double score;
} Box;
static int part(int key, int axis) { return key >> (5 * axis) & 31; }
static void measure(Box *b, const u16 *key,
                    const u32 *count) { /* along which axis the colours of a box
                                           differ most, and how much */
  b->score = 0;
  b->axis = 0;
  for (int x = 0; x < 3 && b->n > 1; x++) {
    double sum = 0, all = 0, s = 0;
    for (int i = b->from; i < b->from + b->n; i++) {
      sum += (double)part(key[i], x) * count[key[i]];
      all += count[key[i]];
    }
    for (int i = b->from; i < b->from + b->n; i++) {
      double v = part(key[i], x) - sum / all;
      s += v * v * count[key[i]];
    }
    if (s > b->score) {
      b->score = s;
      b->axis = x;
    }
  }
}
static void cut(
    Box *b, Box *rest, u16 *key,
    const u32 *count) { /* in two halves with about as many pixels */
  static u16 sorted[ALL];
  int at[33] = {0};
  u16 *k = key + b->from;
  for (int i = 0; i < b->n; i++) at[part(k[i], b->axis) + 1]++;
  for (int i = 0; i < 32; i++) at[i + 1] += at[i];
  for (int i = 0; i < b->n; i++) sorted[at[part(k[i], b->axis)]++] = k[i];
  memcpy(k, sorted, sizeof *k * (size_t)b->n);
  double all = 0, sum = 0;
  for (int i = 0; i < b->n; i++) all += count[k[i]];
  int n = 0;
  while (n < b->n && (sum += count[k[n]]) < all / 2) n++;
  n = n < 1 ? 1 : n > b->n - 1 ? b->n - 1 : n;
  *rest = (Box){.from = b->from + n, .n = b->n - n};
  b->n = n;
  measure(b, key, count);
  measure(rest, key, count);
}
static int nearest(int key, const double (*c)[3], int n) {
  int best = 0;
  double least = 1e30;
  for (int i = 0; i < n; i++) {
    double d = 0;
    for (int x = 0; x < 3; x++) {
      double v = part(key, x) - c[i][x];
      d += v * v;
    }
    if (d < least) {
      least = d;
      best = i;
    }
  }
  return best;
}
/* key: the n colours of the picture, count: how many pixels each has. Fills pal
 * and says for each colour which one takes its place. */
static int reduce(const u16 *key, int n, const u32 *count, int limit, u16 *pal,
                  u8 *place) {
  if (n <= limit) {
    for (int i = 0; i < n; i++) {
      pal[i] = key[i];
      place[key[i]] = (u8)i;
    }
    return n;
  }
  static u16 order[ALL];
  memcpy(order, key, sizeof *order * (size_t)n);
  Box box[256] = {{.n = n}};
  int nb = 1;
  measure(box, order, count);
  while (nb < limit) {
    int k = 0;
    for (int i = 1; i < nb; i++)
      if (box[i].score > box[k].score) k = i;
    if (box[k].score <= 0) break;
    Box a = box[k];
    memmove(box + k, box + k + 1, sizeof *box * (size_t)(nb - k - 1));
    box[nb - 1] = a;
    cut(&box[nb - 1], &box[nb], order, count);
    nb++;
  }
  double c[256][3], sum[256][3], all[256];
  for (int round = 0; round < 9; round++) {
    memset(sum, 0, sizeof sum);
    memset(all, 0, sizeof all);
    for (int b = 0; b < nb; b++)
      for (int i = box[b].from; i < box[b].from + box[b].n; i++) {
        int o = order[i], k = round ? nearest(o, c, nb) : b;
        for (int x = 0; x < 3; x++) sum[k][x] += (double)part(o, x) * count[o];
        all[k] += count[o];
      }
    for (int k = 0; k < nb; k++)
      if (all[k] > 0)
        for (int x = 0; x < 3; x++) c[k][x] = sum[k][x] / all[k];
  }
  for (int k = 0; k < nb; k++) {
    pal[k] = 0;
    for (int x = 0; x < 3; x++) {
      c[k][x] = rint(c[k][x]);
      pal[k] |= (u16)((int)c[k][x] << (5 * x));
    }
  }
  for (int i = 0; i < n; i++) place[key[i]] = (u8)nearest(key[i], c, nb);
  return nb;
}

bool dstex_side(int s) { return s >= 8 && s <= 1024 && !(s & (s - 1)); }
u8 *dstex_write(const u8 *px, Dstex *t, size_t *size) {
  int n = t->w * t->h, f = t->format;
  if (!dstex_side(t->w) || !dstex_side(t->h) || f < 0 || f > 7 ||
      (f && !BITS[f]))
    return NULL;
  static u32 count[ALL];
  static u16 key[ALL];
  static u8 place[ALL];
  memset(count, 0, sizeof count);
  int nk = 0;
  bool partly = false, holes = false,
       fine = false; /* fine: more than the 8 steps of A3I5 */
  for (int i = 0; i < n; i++) {
    int a = px[i * 4 + 3];
    partly |= a > 8 && a < 247;
    fine |= wide(narrow(a, 7), 7) != a;
  }
  bool soft = f ? dstex_soft(f) : partly;
  for (int i = 0; i < n; i++) {
    int a = px[i * 4 + 3];
    if (soft ? a > 0 : a >= 128)
      count[key_of(px + i * 4)]++;
    else
      holes = true;
  }
  for (int i = 0; i < ALL; i++)
    if (count[i]) key[nk++] = (u16)i;
  int first = holes && !soft &&
              f != DSTEX_DIRECT; /* colour 0 is the invisible one then */
  if (!f)
    f = soft               ? (nk <= 8 && fine ? DSTEX_A5I3 : DSTEX_A3I5)
        : nk + first <= 4  ? DSTEX_4
        : nk + first <= 16 ? DSTEX_16
                           : DSTEX_256;
  static const int MOST[8] = {0, 32, 4, 16, 256, 0, 8, 0};
  u16 pal[256] = {0};
  int np = f == DSTEX_DIRECT ? 0
                             : first + reduce(key, nk, count, MOST[f] - first,
                                              pal + first, place);
  if (!np && f != DSTEX_DIRECT) np = 1;
  size_t head = f == DSTEX_DIRECT ? 5 : 7 + 2 * (size_t)np;
  *size = head + pixel_bytes(f, t->w, t->h);
  u8 *o = calloc(1, *size), *p = o + head;
  if (!o) return NULL;
  o[0] = (u8)f;
  o[1] = (u8)t->w;
  o[2] = (u8)(t->w >> 8);
  o[3] = (u8)t->h;
  o[4] = (u8)(t->h >> 8);
  if (f != DSTEX_DIRECT) {
    o[5] = (u8)np;
    o[6] = (u8)(np >> 8);
    for (int i = 0; i < np; i++) {
      int c = pal[i] | (i >= first && nk ? 0x8000 : 0);
      o[7 + i * 2] = (u8)c;
      o[8 + i * 2] = (u8)(c >> 8);
    }
  }
  for (int i = 0; i < n; i++) {
    const u8 *q = px + i * 4;
    bool seen = soft ? q[3] > 0 : q[3] >= 128;
    int k = key_of(q), x = seen ? place[k] + first : 0;
    switch (f) {
      case DSTEX_A3I5:
        p[i] = (u8)(x | narrow(q[3], 7) << 5);
        break;
      case DSTEX_A5I3:
        p[i] = (u8)(x | narrow(q[3], 31) << 3);
        break;
      case DSTEX_4:
        p[i >> 2] |= (u8)(x << ((i & 3) * 2));
        break;
      case DSTEX_16:
        p[i >> 1] |= (u8)(x << ((i & 1) * 4));
        break;
      case DSTEX_256:
        p[i] = (u8)x;
        break;
      case DSTEX_DIRECT:
        k |= seen ? 0x8000 : 0;
        p[i * 2] = (u8)k;
        p[i * 2 + 1] = (u8)(k >> 8);
    }
  }
  t->format = f;
  t->colours = np;
  t->before = nk + first;
  return o;
}
