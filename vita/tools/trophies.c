/* Makes TROPHY.TRP, what the system of the Vita knows about the trophies, only
   during the build: trophies UI TROPHY OUT.TRP UI is the folder ui with
   achievements.xml and its drawings, TROPHY the folder with what only the Vita
   needs: the platinum trophy.

   The file is an archive: a header, a list of names, and the files. Two of
   those are XML, one with the numbers and kinds of the trophies (TROPCONF.SFM)
   and one with their names as well (TROP.SFM). The others are pictures. All
   numbers are written with the largest byte first. */
#include "cli.h"
#include "png.h"
#include "xml.h"
#include <stdarg.h>

u8 *svg_pixels(char *text, int h, int *w, bool *all); /* src/svg.c */

enum { ICON = 240, MEDAL = 208, WIDE = 320, HIGH = 176, MOST = 128 };

/* ---- the archive ---- */

static struct {
  char name[32];
  Data d;
} files[MOST + 3];
static int nfile;
static void add_file(const char *name, Data d) {
  if (nfile == COUNT(files)) die("There are too many trophies.");
  if (!d.d) die("There is not enough memory.");
  snprintf(files[nfile].name, sizeof files[0].name, "%s", name);
  files[nfile++].d = d;
}
static void number(u8 *at, u64 v, int size) {
  for (int i = size; i--; v >>= 8) at[i] = (u8)v;
}

static u32 turn(u32 v, int n) { return v << n | v >> (32 - n); }
static void sha1(const u8 *d, size_t n, u8 out[20]) {
  u32 h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
  const size_t whole = (n + 9 + 63) / 64 * 64;
  u8 *m = calloc(1, whole);
  if (!m) die("There is not enough memory.");
  memcpy(m, d, n);
  m[n] = 0x80;
  number(m + whole - 8, (u64)n * 8, 8);
  for (const u8 *p = m; p < m + whole; p += 64) {
    u32 w[80], a = h[0], b = h[1], c = h[2], e = h[3], f = h[4];
    for (int i = 0; i < 16; i++)
      w[i] = (u32)p[i * 4] << 24 | (u32)p[i * 4 + 1] << 16 |
             (u32)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 80; i++)
      w[i] = turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
      const u32 k = i < 20   ? ((b & c) | (~b & e)) + 0x5a827999
                    : i < 40 ? (b ^ c ^ e) + 0x6ed9eba1
                    : i < 60 ? ((b & c) | (b & e) | (c & e)) + 0x8f1bbcdc
                             : (b ^ c ^ e) + 0xca62c1d6;
      const u32 t = turn(a, 5) + k + f + w[i];
      f = e;
      e = c;
      c = turn(b, 30);
      b = a;
      a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += e;
    h[4] += f;
  }
  for (int i = 0; i < 5; i++) number(out + i * 4, h[i], 4);
  free(m);
}
static void write_archive(const char *to) {
  enum { HEAD = 64, ENTRY = 64 };
  size_t end = HEAD + ENTRY * (size_t)nfile, at = end;
  for (int i = 0; i < nfile; i++) end += (files[i].d.n + 15) / 16 * 16;
  u8 *o = calloc(1, end);
  if (!o) die("There is not enough memory.");
  number(o, 0xdca24d00, 4);
  number(o + 4, 2, 4);
  number(o + 8, end, 8);
  number(o + 16, (u64)nfile, 4);
  number(o + 20, ENTRY, 4);
  for (int i = 0; i < nfile; i++) {
    u8 *e = o + HEAD + ENTRY * i;
    const Data d = files[i].d;
    memcpy(e, files[i].name, 32);
    number(e + 32, at, 8);
    number(e + 40, d.n, 8);
    memcpy(o + at, d.d, d.n);
    at += (d.n + 15) / 16 * 16;
  }
  u8 sum[20];
  sha1(o, end, sum);
  memcpy(o + 28, sum, sizeof sum); /* of the file with nothing in its place */
  write_file(to, o, end);
}

/* ---- the two lists ---- */

static char text[2][1 << 16];
static size_t filled[2]; /* TROPCONF.SFM, TROP.SFM */
static void line(int from, int to, const char *f, ...) {
  for (int i = from; i <= to; i++) {
    va_list a;
    va_start(a, f);
    const int n =
        vsnprintf(text[i] + filled[i], sizeof text[i] - filled[i], f, a);
    va_end(a);
    if (n < 0 || (filled[i] += (size_t)n) >= sizeof text[i])
      die("The names of the trophies are too long.");
  }
}
static const char *escaped(const char *s) {
  static char b[2][1024];
  static int k;
  k ^= 1;
  size_t n = 0;
  for (; *s && n + 6 < sizeof b[0]; s++)
    n += (size_t)snprintf(b[k] + n, 7,
                          *s == '&'   ? "&amp;"
                          : *s == '<' ? "&lt;"
                          : *s == '>' ? "&gt;"
                                      : "%c",
                          *s);
  b[k][n] = 0;
  return b[k];
}
static void trophy(int id, char kind, const XmlNode *n) {
  line(0, 1, " <trophy id=\"%03d\" hidden=\"no\" ttype=\"%c\" pid=\"%s\"", id,
       kind, id ? "000" : "-1");
  line(0, 0, "/>\n");
  line(1, 1, ">\n  <name>%s</name>\n  <detail>%s</detail>\n </trophy>\n",
       escaped(xml_get(n, "name", "")), escaped(xml_get(n, "text", "")));
}

/* ---- the pictures ---- */

static u8 *svg(const char *folder, const char *name, int h, int *w) {
  char p[PATH];
  Data d;
  bool all = true;
  snprintf(p, sizeof p, "%s/%s", folder, name);
  if (!read_file(p, &d)) die("%s cannot be read.", p);
  u8 *px = svg_pixels((char *)d.d, h, w, &all);
  if (!px) die("%s is not a picture.", p);
  free(d.d);
  return px;
}
static void wall(u8 *o, int w, int h) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      for (int i = 0; i < 3; i++)
        o[3 * (y * w + x) + i] =
            (u8)(((int[]){66, 43, 28})[i] +
                 ((int[]){24, 15, 9}[i] - (int[]){66, 43, 28}[i]) * y / h);
}
static void lay(u8 *o, int w, int h, const u8 *px, int pw,
                int ph) { /* in the middle */
  for (int y = 0; y < ph; y++)
    for (int x = 0; x < pw; x++) {
      const int u = x + (w - pw) / 2, v = y + (h - ph) / 2;
      if (u < 0 || v < 0 || u >= w || v >= h) continue;
      const u8 *p = px + 4 * (y * pw + x);
      u8 *q = o + 3 * (v * w + u);
      for (int i = 0; i < 3; i++)
        q[i] = (u8)((p[i] * p[3] + q[i] * (255 - p[3]) + 127) / 255);
    }
}
static void icon(int id, const char *folder, const char *medal,
                 const char *drawing) {
  static u8 o[ICON * ICON * 3];
  char name[32];
  wall(o, ICON, ICON);
  for (int i = 0; i < 2; i++) {
    const char *f = i ? drawing : medal;
    int w;
    if (!f) continue;
    u8 *px = svg(folder, f, MEDAL, &w);
    lay(o, ICON, ICON, px, w, MEDAL);
    free(px);
  }
  snprintf(name, sizeof name, "TROP%03d.PNG", id);
  add_file(name, png_write_rgb(o, ICON, ICON));
}

static XmlDoc *read_xml(const char *folder, const char *name) {
  char p[PATH], err[300];
  Data d;
  snprintf(p, sizeof p, "%s/%s", folder, name);
  if (!read_file(p, &d)) die("%s cannot be read.", p);
  XmlDoc *x = xml_parse(name, (char *)d.d, err, sizeof err);
  if (!x) die("%s", err);
  free(d.d);
  return x;
}
int main(int argc, char **argv) {
  if (argc != 4) die("trophies UI TROPHY OUT.TRP");
  const char *ui = argv[1], *own = argv[2];
  XmlDoc *list = read_xml(ui, "achievements.xml"),
         *set = read_xml(own, "platinum.xml");
  const XmlNode *p = set->root;
  char f[2][96];
  int n = 0, w;

  line(0, 1, "<!--Sce-Np-Trophy-Signature: ");
  for (int i = 0; i < 320; i++) line(0, 1, "x");
  line(0, 1,
       "-->\n"); /* a real one would be here; NoTrpDrm does not look at it */
  line(
      0, 1,
      "<trophyconf version=\"1.1\" platform=\"psp2\" policy=\"large\">\n <npcommid>KMCD00001_00</npcommid>\n <trophyset-version>%s</trophyset-version>\n <parental-level license-area=\"default\">0</parental-level>\n",
      xml_get(p, "version", ""));
  line(1, 1, " <title-name>%s</title-name>\n <title-detail>%s</title-detail>\n",
       escaped(xml_get(p, "game", "")), escaped(xml_get(p, "about", "")));
  add_file("TROPCONF.SFM", (Data){(u8 *)text[0], 1});
  add_file("TROP.SFM",
           (Data){(u8 *)text[1], 1}); /* their places; the lengths follow */

  static u8 front[WIDE * HIGH * 3];
  wall(front, WIDE, HIGH);
  int h = HIGH - 20;
  u8 *logo = svg(ui, "demystified_logo.svg", h, &w);
  if (w > WIDE - 20) {
    free(logo);
    h = h * (WIDE - 20) / w;
    logo = svg(ui, "demystified_logo.svg", h, &w);
  }
  lay(front, WIDE, HIGH, logo, w, h);
  free(logo);
  add_file("ICON0.PNG", png_write_rgb(front, WIDE, HIGH));

  trophy(0, 'P', p);
  icon(0, own, "platinum.svg", NULL);
  for (const XmlNode *a = list->root->child; a; a = a->next) {
    if (strcmp(a->name, "achievement")) continue;
    const char *grade = xml_get(a, "grade", "");
    trophy(++n,
           !strcmp(grade, "gold")     ? 'G'
           : !strcmp(grade, "silver") ? 'S'
                                      : 'B',
           a);
    snprintf(f[0], sizeof f[0], "achievements/medal-%s.svg", grade);
    snprintf(f[1], sizeof f[1], "achievements/%s.svg", xml_get(a, "icon", ""));
    icon(n, ui, f[0], f[1]);
  }
  line(0, 1, "</trophyconf>\n");
  for (int i = 0; i < 2; i++) files[i].d.n = filled[i];
  write_archive(argv[3]);
  xml_free(list);
  xml_free(set);
  return 0;
}
