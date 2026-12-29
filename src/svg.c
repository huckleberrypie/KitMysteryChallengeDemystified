/* Pictures made of lines and curves (SVG), such as the buttons of controllers.
 * nanosvg comes from ControllerImage. */
#include "wf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"

/* Illustrator writes colours into a style sheet: <style> .st0 { fill: #fcfcfc;
   } </style> and class="st0". nanosvg only knows style="...", so each class
   gets the rules that belong to it. Returns a new text. */
static size_t rule(const char *css, const char *end, const char *name, size_t l,
                   char *o) { /* the inside of every .name { }; o may be NULL */
  size_t n = 0;
  for (const char *p = css; (p = memchr(p, '.', (size_t)(end - p)));) {
    p++;
    if ((size_t)(end - p) <= l || strncmp(p, name, l) ||
        !strchr(" \t\r\n,{", p[l]))
      continue;
    const char *a = memchr(p, '{', (size_t)(end - p)),
               *b = a ? memchr(a, '}', (size_t)(end - a)) : NULL;
    if (!b) break;
    for (a++; a < b; a++, n++)
      if (o) o[n] = *a == '"' || (unsigned char)*a < 32 ? ' ' : *a;
    if (o) o[n] = ';';
    n++;
    p = b;
  }
  return n;
}
static char *styled(const char *s) {
  const char *css = strstr(s, "<style"),
             *end = css ? strstr(css, "</style") : NULL;
  size_t cap = strlen(s) + 1, n = 0;
  char *o = NULL;
  css = end ? strchr(css, '>') : NULL;
  for (int pass = 0; pass < 2; pass++) { /* measure, then write */
    const char *p = s;
    n = 0;
    for (const char *c; css && css < end && (c = strstr(p, " class=\""));) {
      const char *v = c + 8, *q = strchr(v, '"');
      if (!q) break;
      if (o) {
        memcpy(o + n, p, (size_t)(c - p));
        memcpy(o + n + (c - p), " style=\"", 8);
      }
      n += (size_t)(c - p) + 8;
      while (v < q) {
        size_t l = strcspn(v, " \t\r\n\"");
        if (l) n += rule(css, end, v, l, o ? o + n : NULL);
        v += l;
        while (v < q && strchr(" \t\r\n", *v)) v++;
      }
      p = q;
    }
    size_t rest = strlen(p) + 1;
    if (o) memcpy(o + n, p, rest);
    n += rest;
    if (!pass && !(o = malloc(n > cap ? n : cap))) return NULL;
  }
  return o;
}

/* Filters. nanosvg does not know them, so they are worked out here for single
   shapes: the steps that make up a drop shadow or a glow. All pictures in
   between have the colour multiplied by alpha. */
typedef struct {
  char name[32];
  u8 *px;
  bool unknown;
} Step;
static const char *tag_end(const char *p) {
  char q = 0;
  for (; *p && (q || *p != '>'); p++)
    if (q) {
      if (*p == q) q = 0;
    } else if (*p == '"' || *p == '\'')
      q = *p;
  return p;
}
static bool attr(const char *tag, const char *name, char *o,
                 size_t cap) { /* tag points to its '<' */
  const char *end = tag_end(tag);
  size_t l = strlen(name);
  o[0] = 0;
  for (const char *p = tag; p < end; p++) {
    if (*p == '"') {
      p = memchr(p + 1, '"', (size_t)(end - p - 1));
      if (!p) break;
      continue;
    }
    if (strchr(" \t\r\n", *p) && !strncmp(p + 1, name, l) && p[l + 1] == '=' &&
        p[l + 2] == '"') {
      const char *v = p + l + 3;
      size_t k = strcspn(v, "\"");
      if (k >= cap) k = cap - 1;
      memcpy(o, v, k);
      o[k] = 0;
      return true;
    }
  }
  return false;
}
static const char *by_id(const char *text, const char *id) {
  for (const char *p = text; *id && (p = strchr(p, '<')); p++) {
    char v[64];
    if (attr(p, "id", v, sizeof v) && !strcmp(v, id)) return p;
  }
  return NULL;
}
static const char *filter_of(
    const char *text,
    const char *id) { /* the <filter> that a shape uses, or NULL */
  const char *tag = by_id(text, id), *u = tag;
  if (!tag) return NULL;
  const char *end = tag_end(tag);
  while ((u = strstr(u, "filter")) && u < end) {
    u += 6;
    if (strncmp(u, ":url(#", 6) && strncmp(u, "=\"url(#", 7)) continue;
    u = strchr(u, '#') + 1;
    char v[64];
    size_t k = strcspn(u, ")");
    if (k >= sizeof v) return NULL;
    memcpy(v, u, k);
    v[k] = 0;
    u = by_id(text, v);
    return u && !strncmp(u, "<filter", 7) ? u : NULL;
  }
  return NULL;
}
/* n groups of values. Each one becomes the mean from l groups before it to r
   after it; outside is nothing. The sums of a whole group go along together, so
   a picture is read row by row for both directions. Processors without a
   division (the one of the PS Vita) multiply by 2^24 / d instead: for d < 256
   the result is the same. */
static void box(const u8 *s, u8 *o, int n, int group, int l, int r, u32 *sum) {
  const u32 d = (u32)(l + r + 1), half = d / 2, m = ((1u << 24) + d - 1) / d;
  memset(sum, 0, sizeof *sum * (size_t)group);
  for (int i = 0; i < r && i < n; i++)
    for (int k = 0; k < group; k++) sum[k] += s[i * group + k];
  for (int i = 0; i < n; i++, o += group) {
    if (i + r < n) {
      const u8 *in = s + (i + r) * group;
      for (int k = 0; k < group; k++) sum[k] += in[k];
    }
    if (i - l > 0) {
      const u8 *out = s + (i - l - 1) * group;
      for (int k = 0; k < group; k++) sum[k] -= out[k];
    }
    if (d < 256)
      for (int k = 0; k < group; k++) o[k] = (u8)((sum[k] + half) * m >> 24);
    else
      for (int k = 0; k < group; k++) o[k] = (u8)((sum[k] + half) / d);
  }
}
static bool blur(u8 *p, int w, int h, float sx,
                 float sy) { /* three means in a row are as good as a Gaussian,
                                says the SVG standard */
  u8 *q = malloc((size_t)w * (size_t)h * 4);
  u32 *sum = malloc(sizeof *sum * (size_t)w * 4);
  if (!q || !sum) {
    free(q);
    free(sum);
    return false;
  }
  for (int way = 0; way < 2;
       way++) { /* sideways each row by itself, four values for a pixel; then
                   all rows at once */
    const int d = (int)((way ? sy : sx) * 1.8799712f + 0.5f), n = way ? h : w,
              lines = way ? 1 : h, group = way ? w * 4 : 4, k = d / 2,
              less = d & 1 ? k : k - 1;
    if (d < 2) continue;
    for (int i = 0; i < lines; i++) {
      u8 *a = p + i * w * 4, *b = q + i * w * 4;
      box(a, b, n, group, k, less, sum);
      box(b, a, n, group, less, k, sum);
      box(a, b, n, group, k, k, sum);
    }
    memcpy(p, q, (size_t)w * (size_t)h * 4);
  }
  free(sum);
  free(q);
  return true;
}
/* also for what is not a number */
static float sane(float v) { return v > -4000 ? v < 4000 ? v : 4000 : -4000; }
static u8 part(int a, int b) { /* 255 is all of it */
  return (u8)((a * b + 127) / 255);
}
static bool compose(u8 *o, const u8 *a, const u8 *b, size_t n,
                    const char *op) { /* a over b, a in b ... */
  int k = !*op || !strcmp(op, "over") ? 0
          : !strcmp(op, "in")         ? 1
          : !strcmp(op, "out")        ? 2
          : !strcmp(op, "atop")       ? 3
          : !strcmp(op, "xor")        ? 4
                                      : -1;
  if (k < 0) return false;
  for (size_t i = 0; i < n; i++, a += 4, b += 4, o += 4) {
    int x = k == 0             ? 255
            : k == 1 || k == 3 ? b[3]
                               : 255 - b[3],
        y = k == 1 || k == 2 ? 0 : 255 - a[3];
    for (int c = 0; c < 4; c++) {
      int v = part(a[c], x) + part(b[c], y);
      o[c] = (u8)(v > 255 ? 255 : v);
    }
  }
  return true;
}
/* Changes the picture of a shape. unit: pixels for a length of 1 in the file.
 * False if something is not supported; the picture is then as far as it got. */
static bool filter(const char *f, u8 *px, int w, int h, float unit) {
  enum { MOST = 16 };
  Step st[MOST] = {{"SourceGraphic", px}};
  int n = 1, last = 0;
  bool ok = true;
  const size_t size = (size_t)w * (size_t)h * 4;
  const char *end = strstr(f, "</filter");
  if (!end) return false;
  for (const char *t = strstr(f, "<fe"); t && t < end;
       t = strstr(t + 1, "<fe")) {
    char kind[24], v[64];
    int in[2] = {last, last};
    size_t l = strcspn(t + 1, " \t\r\n/>");
    if (l >= sizeof kind) l = sizeof kind - 1;
    memcpy(kind, t + 1, l);
    kind[l] = 0;
    for (int k = 0; k < 2; k++)
      if (attr(t, k ? "in2" : "in", v, sizeof v)) {
        in[k] = -1;
        for (int i = n - 1; i >= 0 && in[k] < 0; i--)
          if (!strcmp(st[i].name, v)) in[k] = i;
      }
    const bool flood = !strcmp(kind, "feFlood"),
               two = !strcmp(kind, "feComposite");
    bool good = flood || (in[0] >= 0 && !st[in[0]].unknown &&
                          (!two || (in[1] >= 0 && !st[in[1]].unknown)));
    const u8 *a = good && !flood ? st[in[0]].px : NULL;
    u8 *o = malloc(size);
    if (!o) {
      ok = false;
      break;
    }
    if (!good)
      memset(o, 0, size);
    else if (flood) {
      unsigned c =
          attr(t, "flood-color", v, sizeof v) ? nsvg__parseColor(v) : 0;
      float p =
          attr(t, "flood-opacity", v, sizeof v) ? (float)nsvg__atof(v) : 1;
      int m = (int)((p < 0 ? 0 : p > 1 ? 1 : p) * 255 + 0.5f);
      const u8 one[4] = {part((int)(c & 255), m), part((int)(c >> 8 & 255), m),
                         part((int)(c >> 16 & 255), m), (u8)m};
      for (size_t i = 0; i < size; i += 4) memcpy(o + i, one, 4);
    } else if (!strcmp(kind, "feGaussianBlur")) {
      char *two_of;
      attr(t, "stdDeviation", v, sizeof v);
      float x = strtof(v, &two_of), y = *two_of ? strtof(two_of + 1, NULL) : x;
      memcpy(o, a, size);
      good = blur(o, w, h, sane(x * unit), sane(y * unit));
    } else if (!strcmp(kind, "feOffset")) {
      attr(t, "dx", v, sizeof v);
      int dx = (int)lroundf(sane((float)nsvg__atof(v) * unit));
      attr(t, "dy", v, sizeof v);
      int dy = (int)lroundf(sane((float)nsvg__atof(v) * unit));
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          int sx = x - dx, sy = y - dy;
          u32 c = 0;
          if (sx >= 0 && sy >= 0 && sx < w && sy < h)
            memcpy(&c, a + ((size_t)sy * (size_t)w + (size_t)sx) * 4, 4);
          memcpy(o + ((size_t)y * (size_t)w + (size_t)x) * 4, &c, 4);
        }
    } else if (two) {
      attr(t, "operator", v, sizeof v);
      good = compose(o, a, st[in[1]].px, size / 4, v);
    } else
      good = false; /* that only matters if a later step uses it */
    attr(t, "result", v, sizeof v);
    int i = n;
    if (*v)
      for (int j = 1; j < n; j++)
        if (!strcmp(st[j].name, v)) i = j;
    if (i == MOST) {
      free(o);
      ok = false;
      break;
    }
    if (i == n) {
      n++;
      st[i].px = NULL;
    }
    free(st[i].px);
    st[i].px = o;
    st[i].unknown = !good;
    snprintf(st[i].name, sizeof st[i].name, "%.31s", v);
    last = i;
  }
  if (st[last].unknown) {
    ok = false;
    while (last > 0 && st[last].unknown) last--;
  }
  if (last) memcpy(px, st[last].px, size);
  for (int i = 1; i < n; i++) free(st[i].px);
  return ok;
}

u8 *svg_pixels(char *file, int h, int *w,
               bool *all) { /* NULL if it is not a picture. all: false if a
                               filter in it could not be used */
  char *text = styled(file);
  *all = true;
  if (!text) return NULL;
  char *copy = strstr(text, "<filter") ? strdup(text)
                                       : NULL; /* nsvgParse changes the text */
  NSVGimage *im = nsvgParse(text, "px", 96);
  u8 *p = NULL;
  if (im && im->height > 0 && im->shapes) {
    float s = (float)h / im->height;
    *w = (int)(im->width * s + 0.5f);
    if (*w < 1) *w = 1;
    const size_t size = (size_t)*w * (size_t)h * 4;
    NSVGrasterizer *r = nsvgCreateRasterizer();
    p = calloc(size, 1);
    if (r && p && !copy) nsvgRasterize(r, im, 0, 0, s, p, *w, h, *w * 4);
    u8 *q = copy ? malloc(size) : NULL;
    if (r && p && q) { /* one shape after the other, each with its filter */
      char v[64];
      const char *top = strstr(copy, "<svg");
      float unit = s, vb[4];
      if (top && attr(top, "viewBox", v, sizeof v) &&
          sscanf(v, "%f%*[ ,]%f%*[ ,]%f%*[ ,]%f", &vb[0], &vb[1], &vb[2],
                 &vb[3]) == 4 &&
          vb[3] > 0)
        unit = (float)h / vb[3];
      int used = 0;
      for (NSVGshape *a = im->shapes, *next; a; a = next) {
        next = a->next;
        const float opacity = a->opacity;
        NSVGimage one = *im;
        one.shapes = a;
        a->next = NULL;
        a->opacity = 1;
        nsvgRasterize(r, &one, 0, 0, s, q, *w, h, *w * 4);
        a->next = next;
        a->opacity = opacity;
        for (size_t i = 0; i < size; i += 4)
          for (int c = 0; c < 3; c++) q[i + c] = part(q[i + c], q[i + 3]);
        const char *f = filter_of(copy, a->id);
        if (f) {
          used++;
          if (!filter(f, q, *w, h, unit)) *all = false;
        }
        if (opacity < 1)
          for (size_t i = 0; i < size; i++)
            q[i] = part(q[i], (int)(opacity * 255 + 0.5f));
        compose(p, q, p, size / 4, "over");
      }
      if (!used) *all = false; /* on a group, perhaps */
      nsvg__unpremultiplyAlpha(p, *w, h, *w * 4);
    }
    free(q);
    nsvgDeleteRasterizer(r);
  }
  if (im) nsvgDelete(im);
  free(copy);
  free(text);
  return p;
}
