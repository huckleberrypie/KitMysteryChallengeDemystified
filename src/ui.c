/* Text and pictures for the interface. */
#include "ui.h"
#include "pak.h"
#include "gui.h"
#include <SDL3/SDL.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

int ui_w = 1280, ui_h = 720;
Col C_RED = {0.7f, 0.1f, 0.1f, 1}, C_GREEN = {0.1f, 0.4f, 0.2f, 1},
    C_CREAM = {1, 1, 1, 1};

static float high = UI_HIGH;
/* a minimized window can have no height */
float ui_unit(void) { return high / (float)(ui_h > 0 ? ui_h : 720); }
float S(float v) { return v / ui_unit(); }
float ui_fit(float least) {
  return high = fminf(UI_HIGH,
                      fmaxf(UI_HIGH * 100.f / (float)opt.ui_scale,
                            fmaxf(least, UI_LEAST_WIDE * (float)ui_h /
                                             (float)(ui_w > 0 ? ui_w : 1))));
}

/* ---- fonts ---- */

typedef struct {
  u64 key;
  short x, y, w, h, ox, oy;
  float adv;
} Glyph;
static struct {
  stbtt_fontinfo f;
  void *data;
  float ascent;
} fonts[F_MAX];
static Glyph *glyphs;
static int nglyph;
static int ax = 1, ay = 1, arow;
#define HASH 16384

static void blocks_forget(void);
bool ui_font(int i, const char *file) {
  void *d = file_load(file, NULL);
  stbtt_fontinfo f;
  if (!d || !stbtt_InitFont(&f, d, 0)) {
    SDL_free(d);
    return false;
  }
  int a, b, g;
  stbtt_GetFontVMetrics(&f, &a, &b, &g);
  blocks_forget();
  SDL_free(fonts[i].data);
  fonts[i].f = f;
  fonts[i].data = d;
  fonts[i].ascent = (float)a / (float)(a - b);
  return true;
}
void ui_fonts_changed(void) {
  if (glyphs) memset(glyphs, 0, HASH * sizeof *glyphs);
}
static u32 utf8(const char **s) {
  const u8 *p = (const u8 *)*s;
  u32 c = *p++;
  int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
  if (n) c &= 0x3fu >> n;
  while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 63);
  *s = (const char *)p;
  return c;
}
static const Glyph *glyph(int f, int px, u32 cp) {
  if (!glyphs) glyphs = calloc(HASH, sizeof *glyphs);
  u64 key = (u64)(f + 1) << 40 | (u64)px << 24 | cp;
  u32 h = (u32)((key * 0x9e3779b97f4a7c15u) >> 50);
  while (glyphs[h].key && glyphs[h].key != key) h = (h + 1) & (HASH - 1);
  Glyph *g = &glyphs[h];
  if (g->key) return g;
  if (!fonts[f].data) f = F_BODY;
  const stbtt_fontinfo *fi = &fonts[f].f;
  float sc = stbtt_ScaleForPixelHeight(fi, (float)px);
  int w = 0, hh = 0, ox = 0, oy = 0, adv, lsb;
  u8 *b = stbtt_GetCodepointBitmap(fi, sc, sc, (int)cp, &w, &hh, &ox, &oy);
  stbtt_GetCodepointHMetrics(fi, (int)cp, &adv, &lsb);
  if (ax + w + 1 >= 2048) {
    ax = 1;
    ay += arow + 1;
    arow = 0;
  }
  if (ay + hh + 1 >= 2048 ||
      nglyph >
          HASH /
              2) { /* full: start again; happens only after many window sizes */
    ui_fonts_changed();
    nglyph = 0;
    ax = ay = 1;
    arow = 0;
    gfx_2d_end();
    gfx_atlas_clear();
    stbtt_FreeBitmap(b, NULL);
    return glyph(f, px, cp);
  }
  if (b && w && hh) gfx_atlas_update(ax, ay, w, hh, b);
  stbtt_FreeBitmap(b, NULL);
  *g = (Glyph){key,       (short)ax, (short)ay, (short)w,
               (short)hh, (short)ox, (short)oy, (float)adv * sc};
  ax += w + 1;
  if (hh > arow) arow = hh;
  nglyph++;
  return g;
}

/* ---- text ---- */

static int px_of(float size) {
  int p = (int)(S(size) + 0.5f);
  return clampi(p, 8, 400);
}
/* Pictures that stand among letters, such as the buttons of a controller. They
 * take code points of the private use area. Black is a shadow. */
enum { SYMBOLS = 0xE000 };
static char symbols[128][80];
static int nsymbol;
u32 ui_symbol(const char *src) {
  for (int i = 0; i < nsymbol; i++)
    if (!strcmp(symbols[i], src)) return SYMBOLS + (u32)i;
  if (nsymbol == COUNT(symbols)) return 0;
  snprintf(symbols[nsymbol], sizeof symbols[0], "%s", src);
  return SYMBOLS + (u32)nsymbol++;
}
static float symbol(const char *src, int px, float x, float y, Col c,
                    bool draw) {
  char s[96];
  int h = (int)((float)px * 1.4f + 0.5f);
  snprintf(s, sizeof s, "%s#%d rim", src, h);
  Tex t = ui_image(s);
  float edge = floorf((float)h * 0.06f);
  if (draw && t.id) {
    float X = floorf(x + 0.5f) - edge,
          Y = floorf(y + (float)(px - h) * 0.5f + 0.5f);
    bool dark = c.r + c.g + c.b == 0;
    gfx_image(t, X, Y, X + (float)t.w, Y + (float)t.h,
              dark ? c : (Col){1, 1, 1, c.a});
  }
  return (float)t.w - 2 * edge;
}
static float put(int f, int px, float x, float y, u32 cp, Col c, bool draw) {
  if (cp >= SYMBOLS && cp < SYMBOLS + (u32)nsymbol)
    return symbol(symbols[cp - SYMBOLS], px, x, y, c, draw);
  Glyph k = *glyph(f, px, cp);
  if (draw && k.w) {
    float X = floorf(x + 0.5f) + k.ox,
          Y = floorf(y + fonts[f].ascent * (float)px + 0.5f) + k.oy;
    gfx_glyph(X, Y, X + k.w, Y + k.h, k.x / 2048.f, k.y / 2048.f,
              (k.x + k.w) / 2048.f, (k.y + k.h) / 2048.f, c);
  }
  return k.adv;
}
float text_width(int f, float size, const char *s) {
  float w = 0;
  int px = px_of(size);
  while (*s) w += put(f, px, 0, 0, utf8(&s), C_CREAM, false);
  return w;
}
void text_draw(int f, float size, float x, float y, const char *s, Col c,
               int reveal) {
  int px = px_of(size);
  if (!gfx_shows(y - (float)px, y + (float)px * 2)) return;
  while (*s && reveal--) x += put(f, px, x, y, utf8(&s), c, true);
}
void text_shadow(int f, float size, float x, float y, const char *s, Col c) {
  float o = fmaxf(1, S(2));
  text_draw(f, size, x + o, y + o, s, (Col){0, 0, 0, 0.75f * c.a}, -1);
  text_draw(f, size, x, y, s, c, -1);
}

/* "<font=ArialBold>", "<font=ArialRed>" and "</font>" are the markup of the
 * scripts. Returns its length, or 0. */
static size_t markup(const char *s, int base_font, Col base, int *font,
                     Col *c) {
  if (!strncmp(s, "</font>", 7)) {
    *font = base_font;
    *c = base;
    return 7;
  }
  const char *e = !strncmp(s, "<font=", 6) ? strchr(s, '>') : NULL;
  if (!e) return 0;
  const char *red = strstr(s, "Red"), *green = strstr(s, "Green");
  *font = F_BOLD;
  *c = base;
  if (red && red < e) {
    *c = C_RED;
    *font = F_SEMI;
  } else if (green && green < e) {
    *c = C_GREEN;
    *font = F_SEMI;
  }
  c->a = base.a;
  return (size_t)(e - s) + 1;
}
int text_length(const char *s) {
  int n = 0, f;
  Col c;
  while (*s) {
    size_t m = markup(s, 0, C_CREAM, &f, &c);
    if (m)
      s += m;
    else {
      utf8(&s);
      n++;
    }
  }
  return n;
}
/* Where the lines of a wrapped text begin. That stays the same from frame to
   frame, so it is remembered for the last few texts: the credits have thousands
   of letters, and only those in the window have to be drawn then. */
/* first byte; letters before it; where the markup begins that counts here, + 1,
 * or 0 */
typedef struct {
  u32 at, n, mark;
} Line;
typedef struct {
  u64 text;
  size_t len;
  int font, px, n, cap;
  float w;
  Line *line;
  u32 used;
} Block;
static Block blocks[24];
static u32 block_now;
static void blocks_forget(void) {
  for (int i = 0; i < COUNT(blocks); i++) blocks[i].text = 0;
}
static void line(Block *b, size_t at, int n, size_t mark) {
  if (b->n == b->cap) {
    b->cap = b->cap ? b->cap * 2 : 8;
    b->line = realloc(b->line, sizeof *b->line * (size_t)b->cap);
  }
  b->line[b->n++] = (Line){(u32)at, (u32)n, (u32)mark};
}
static void wrap(Block *b, int base_font, int px, float w, const char *text) {
  const char *s = text;
  int n = 0, font = base_font;
  float cx = 0;
  Col c = C_CREAM;
  size_t mark = 0;
  bool any = false;
  b->n = 0;
  line(b, 0, 0, 0);
  while (*s) {
    size_t m = markup(s, base_font, C_CREAM, &font, &c);
    if (m) {
      mark = s[1] == '/' ? 0 : (size_t)(s - text) + 1;
      s += m;
      continue;
    }
    if (*s == '\n') {
      cx = 0;
      s++;
      n++;
      line(b, (size_t)(s - text), n, mark);
      continue;
    }
    if (*s == ' ') {
      if (cx > 0) cx += put(font, px, 0, 0, ' ', c, false);
      s++;
      n++;
      continue;
    }
    const char *e = s;
    float ww = 0; /* one word; markup ends it */
    while (*e && *e != ' ' && *e != '\n' && *e != '<')
      ww += put(font, px, 0, 0, utf8(&e), c, false);
    if (e == s) utf8(&e);
    if (cx > 0 && cx + ww > w) {
      cx = 0;
      line(b, (size_t)(s - text), n, mark);
    }
    const bool split =
        ww > w &&
        w > (float)
                px; /* a word that is wider than the line, a path for example */
    while (s < e) {
      const char *here = s;
      const float k = put(font, px, 0, 0, utf8(&s), c, false);
      if (split && cx > 0 && cx + k > w) {
        cx = 0;
        line(b, (size_t)(here - text), n, mark);
      }
      cx += k;
      n++;
      any = true;
    }
  }
  if (!any && b->n == 1) b->n = 0;
}
float text_block(int base_font, float size, float x, float y, float w,
                 const char *text, Col base, int reveal, bool measure) {
  const int px = px_of(size);
  const float lh = floorf((float)px * 1.22f);
  u64 h = 0xcbf29ce484222325u;
  size_t len = 0;
  for (; text[len]; len++) h = (h ^ (u8)text[len]) * 0x100000001b3u;
  Block *b = blocks;
  bool known = false;
  if (!h) h = 1;
  for (int i = 0; i < COUNT(blocks) && !known; i++) {
    Block *o = &blocks[i];
    known = o->text == h && o->len == len && o->font == base_font &&
            o->px == px && o->w == w;
    if (known || o->used < b->used) b = o;
  }
  if (!known) {
    wrap(b, base_font, px, w, text);
    b->text = h;
    b->len = len;
    b->font = base_font;
    b->px = px;
    b->w = w;
  }
  b->used = ++block_now;
  if (measure) return (float)b->n * lh;
  for (int i = 0; i < b->n; i++) {
    const Line *l = &b->line[i];
    const float top = y + (float)i * lh;
    const char *s = text + l->at,
               *end = i + 1 < b->n ? text + b->line[i + 1].at : text + len;
    int font = base_font, n = (int)l->n;
    float cx = 0;
    Col c = base;
    if (reveal >= 0 && n >= reveal) break;
    if (!gfx_shows(top - lh, top + lh * 2)) continue;
    if (l->mark) markup(text + l->mark - 1, base_font, base, &font, &c);
    while (s < end) {
      const size_t m = markup(s, base_font, base, &font, &c);
      if (m) {
        s += m;
        continue;
      }
      if (*s == '\n') {
        s++;
        n++;
        continue;
      }
      if (*s == ' ') {
        if (cx > 0) cx += put(font, px, 0, 0, ' ', c, false);
        s++;
        n++;
        continue;
      }
      const u32 cp = utf8(&s);
      cx += put(font, px, x + cx, top, cp, c, reveal < 0 || n < reveal);
      n++;
    }
  }
  return (float)b->n * lh;
}

/* ---- pictures ---- */

static Tex tbf(
    const char *file,
    int index) { /* the original menus' pictures: a table of 16-bit images */
  size_t sz;
  u8 *d = vfs_read(file, &sz);
  Tex t = {0, 0, 0};
  if (d && sz >= 8) {
    u32 cnt = d[4] | d[5] << 8 | d[6] << 16;
    const u8 *e = d + 8 + 16 * index;
    if ((u32)index < cnt && 8 + 16 * (size_t)cnt <= sz) {
      int w = e[2] | e[3] << 8, h = e[4] | e[5] << 8;
      size_t off = e[8] | e[9] << 8 | e[10] << 16 | (size_t)e[11] << 24;
      if (w > 0 && h > 0 && w <= 1024 && h <= 1024 &&
          off + (size_t)(w * h) * 2 <= sz) {
        u8 *q = malloc((size_t)(w * h) * 4);
        for (int i = 0; i < w * h; i++) {
          int v = d[off + (size_t)i * 2] | d[off + (size_t)i * 2 + 1] << 8;
          for (int k = 0; k < 3; k++)
            q[i * 4 + k] = (u8)(((v >> (5 * k)) & 31) * 255 / 31);
          q[i * 4 + 3] = v & 0x8000 ? 255 : 0;
        }
        t = gfx_texture(q, w, h, true);
        free(q);
      }
    }
  }
  SDL_free(d);
  return t;
}
typedef struct {
  const u8 *d;
  size_t n, p;
} Reader;
static u32 get(Reader *r, int bytes) {
  u32 v = 0;
  for (int i = 0; i < bytes; i++, r->p++)
    if (r->p < r->n) v |= (u32)r->d[r->p] << (8 * i);
  return v;
}
static bool named(Reader *r, const char *s, size_t l) {
  u32 n = get(r, 1);
  bool same = n == l && r->p + n <= r->n && !memcmp(r->d + r->p, s, l);
  r->p += n;
  return same;
}
/* AdvancedSprites/x.bin: things with their animations, then the pictures, each
   made of a few parts, then the colours. which: "3" is a picture, "Egg" the
   first one of a thing, "Egg.Break" the first one of an animation. */
static Tex sprite(const char *file, const char *which) {
  Tex t = {0, 0, 0};
  size_t sz, nl = strcspn(which, ".");
  u8 *d = vfs_read(file, &sz), *q = NULL;
  if (!d) return t;
  Reader r = {d, sz, 0};
  const char *anim = which[nl] ? which + nl + 1 : NULL;
  int no = SDL_isdigit((u8)*which) ? SDL_atoi(which) : -1;
  for (u32 c = get(&r, 1); c; c--) {
    bool mine = named(&r, which, nl);
    u32 k = get(&r, 1);
    r.p += 4;
    for (; k; k--) {
      size_t at = r.p;
      bool it = !anim;
      if (anim)
        it = named(&r, anim, strlen(anim));
      else
        r.p = at + 1 + (at < sz ? d[at] : 0);
      r.p += 4;
      u32 l = get(&r, 2);
      if (mine && it && no < 0 && l > 4 && r.p + l <= sz) no = d[r.p + 4];
      r.p += l;
    }
  }
  struct {
    u32 at;
    int w, h, x, y;
  } part[16];
  int np = 0, w = 0, h = 0;
  bool colours = false;
  u32 end = 0;
  for (int i = 0, n = (int)get(&r, 1); i < n; i++) {
    bool c = get(&r, 1) != 0;
    int k = (int)get(&r, 1);
    if (i == no) colours = c;
    for (; k; k--) {
      u32 at = end & ~3u;
      int v[4];
      for (int j = 0; j < 4; j++) v[j] = (int)get(&r, 1);
      end = get(&r, 4);
      if (i != no || np == COUNT(part)) continue;
      part[np].at = at;
      part[np].w = v[0];
      part[np].h = v[1];
      part[np].x = v[2];
      part[np].y = v[3];
      np++;
      w = SDL_max(w, v[0] + v[2]);
      h = SDL_max(h, v[1] + v[3]);
    }
  }
  size_t data = r.p;
  r.p += end;
  u32 ncol = get(&r, 2);
  size_t pal = r.p;
  bool ok = np && w && h && pal + (size_t)ncol * 2 <= sz;
  if (ok) q = calloc((size_t)(w * h), 4);
  for (int i = 0; i < np && ok; i++) {
    int pw = part[i].w, ph = part[i].h;
    size_t need = (size_t)(pw * ph) * (colours ? 1 : 2);
    u8 *px = calloc(need + 1, 1);
    r.p = data + part[i].at;
    u32 packed = get(&r, 4), size = get(&r, 4);
    ok = size == need && r.p < sz && packed < 2;
    if (ok && packed)
      ok = wf_unpack(d + r.p, d + sz, px, need) == need;
    else if (ok && (ok = r.p + need <= sz))
      memcpy(px, d + r.p, need);
    for (int k = 0; k < pw * ph && ok;
         k++) { /* with a table of colours the picture is stored in squares of 8
                   x 8 */
      int x = colours ? k / 64 % (pw / 8 ? pw / 8 : 1) * 8 + k % 8 : k % pw,
          y = colours ? k / 64 / (pw / 8 ? pw / 8 : 1) * 8 + k / 8 % 8 : k / pw;
      u32 v = 0;
      if (x >= pw || y >= ph) continue;
      if (!colours)
        v = px[k * 2] | (u32)px[k * 2 + 1] << 8;
      else if (px[k] && px[k] < ncol)
        v = 0x8000 | d[pal + px[k] * 2u] | (u32)d[pal + px[k] * 2u + 1] << 8;
      u8 *o = q + ((part[i].y + y) * w + part[i].x + x) * 4;
      if (v & 0x8000) {
        for (int j = 0; j < 3; j++) o[j] = (u8)((v >> (5 * j) & 31) * 255 / 31);
        o[3] = 255;
      }
    }
    free(px);
  }
  for (int i = 0; i < w * h && ok; i++)
    if (!q[i * 4 + 3])
      for (int k = 0; k < 4;
           k++) { /* clear pixels take the colour beside them, or enlarging
                     would mix black into the outline */
        int x = i % w + (k == 0) - (k == 1), y = i / w + (k == 2) - (k == 3);
        const u8 *s = q + (y * w + x) * 4;
        if (x >= 0 && y >= 0 && x < w && y < h && s[3]) memcpy(q + i * 4, s, 3);
      }
  if (ok) t = gfx_texture(q, w, h, true);
  free(q);
  SDL_free(d);
  return t;
}
/* The format of the game's own textures. A file in the ui folder comes first.
 */
static Tex dstex(const char *file) {
  Tex t = {0, 0, 0};
  size_t n = 0;
  u8 *d = gui_file(file, &n);
  if (!d) d = vfs_read(file, &n);
  int w, h;
  bool trans;
  u8 *p = dstex_pixels(d, n, &w, &h, &trans);
  if (p) t = gfx_texture(p, w, h, true);
  free(p);
  return t;
}
static Tex png(const char *file) {
  Tex t = {0, 0, 0};
  size_t n = 0;
  u8 *d = gui_file(file, &n);
  SDL_Surface *a = d ? SDL_LoadPNG_IO(SDL_IOFromConstMem(d, n), true) : NULL,
              *b = a ? SDL_ConvertSurface(a, SDL_PIXELFORMAT_RGBA32) : NULL;
  if (b && b->pitch == b->w * 4) t = gfx_texture(b->pixels, b->w, b->h, true);
  SDL_DestroySurface(b);
  SDL_DestroySurface(a);
  SDL_free(d);
  return t;
}
/* "logo.svg#200" is drawn 200 pixels high. With " rim" it gets a thin light
 * edge, so that dark parts can be seen on a dark ground. */
static Tex svg(const char *file, const char *how) {
  Tex t = {0, 0, 0};
  int h = clampi(SDL_atoi(how), 8, 2048), w = 0;
  char *d = (char *)file_load(gui_path(file), NULL);
  bool all = true;
  u8 *p = d ? svg_pixels(d, h, &w, &all) : NULL;
  SDL_free(d);
  if (!p) return t;
  if (!all)
    wf_log(
        "warning: %s has a filter that cannot be shown. Drop shadows on single shapes work",
        file);
  if (strstr(how, "rim")) {
    float r = fmaxf(1, (float)h * 0.035f);
    int n = (int)ceilf(r);
    u8 *q = malloc((size_t)(w * h) * 4);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        float m = 0;
        for (int j = -n; j <= n; j++)
          for (int i = -n; i <= n; i++)
            if (x + i >= 0 && y + j >= 0 && x + i < w && y + j < h)
              m = fmaxf(m, (float)p[((y + j) * w + x + i) * 4 + 3] *
                               clampf(r + 0.5f - sqrtf((float)(i * i + j * j)),
                                      0, 1));
        const u8 *s = p + (y * w + x) * 4;
        u8 *o = q + (y * w + x) * 4;
        float a = (float)s[3] / 255, e = m / 255 * (1 - a), sum = a + e;
        for (int k = 0; k < 3; k++)
          o[k] =
              (u8)(sum > 0 ? ((float)s[k] * a + (&C_CREAM.r)[k] * 255 * e) / sum
                           : 0);
        o[3] = (u8)(sum * 255 + 0.5f);
      }
    free(p);
    p = q;
  }
  t = strstr(how, "rim") ? gfx_texture_exact(p, w, h)
                         : gfx_texture(p, w, h, true);
  free(p);
  return t; /* the ones with a rim stand among letters */
}
/* Pictures stay loaded while they fit into PIC_BYTES. Above that, the ones that
   were not shown for the longest time go, but not within PIC_MS: over a large
   background, a picture that blinks would be read again each time. */
enum { PIC_BYTES = 4 << 20, PIC_KEEP = 64, PIC_MS = 2000 };
static struct {
  char src[96];
  Tex t;
  u32 used;
} pics[128];
static int npic;
static u32 now;
static size_t pic_drop(int i) {
  size_t n = gfx_tex_bytes;
  gfx_texture_free(pics[i].t);
  pics[i] = pics[--npic];
  return n - gfx_tex_bytes;
}
void ui_images_sweep(void) {
  size_t n = 0;
  for (int i = 0; i < npic; i++)
    n += (size_t)pics[i].t.w * (size_t)pics[i].t.h * 16 / 3;
  while (n > PIC_BYTES || npic > PIC_KEEP) {
    int old = 0;
    for (int i = 1; i < npic; i++)
      if (pics[i].used < pics[old].used) old = i;
    if (pics[old].used == now ||
        (npic <= PIC_KEEP && now - pics[old].used < PIC_MS))
      break;
    n -= pic_drop(old);
  }
  now = (u32)SDL_GetTicks();
}
Tex ui_image(const char *src) {
  for (int i = 0; i < npic; i++)
    if (!strcmp(pics[i].src, src)) {
      pics[i].used = now;
      return pics[i].t;
    }
  if (npic == COUNT(pics)) {
    wf_log("warning: more than %d pictures at once, %s is left out",
           COUNT(pics), src);
    return (Tex){0, 0, 0};
  }
  char f[96];
  snprintf(f, sizeof f, "%s", src);
  char *no = strchr(f, '#');
  if (no) *no++ = 0;
  const char *dot = strrchr(f, '.');
  if (!dot) dot = "";
  if (!no) no = "0";
  const int was = prof(P_LOADING);
  Tex t = !SDL_strcasecmp(dot, ".png")     ? png(f)
          : !SDL_strcasecmp(dot, ".svg")   ? svg(f, no)
          : !SDL_strcasecmp(dot, ".dstex") ? dstex(f)
          : !SDL_strcasecmp(dot, ".bin")   ? sprite(f, no)
                                           : tbf(f, SDL_atoi(no));
  prof(was);
  if (!t.id) wf_log("warning: picture %s not found or damaged", src);
  snprintf(pics[npic].src, sizeof pics[npic].src, "%s", src);
  pics[npic].used = now;
  pics[npic++].t = t;
  return t;
}
void ui_images_changed(void) {
  while (npic) pic_drop(npic - 1);
}
