/* Writes invented pictures as .dstex in every format, reads them back and
 * compares. */
#include "../src/dstex.h"

static u32 seed = 1;
static int any(int below) {
  seed = seed * 1103515245u + 12345u;
  return (int)((seed >> 16) % (u32)below);
}
static int bad;
static void expect(bool ok, const char *what, int format, int w, int h) {
  if (!ok && bad++ < 10)
    printf("dstex: %s, format %d, %d x %d\n", what, format, w, h);
}

int main(void) {
  static const int FORMAT[] = {DSTEX_A3I5, DSTEX_4,    DSTEX_16,
                               DSTEX_256,  DSTEX_A5I3, DSTEX_DIRECT},
                   COLOURS[] = {32, 4, 16, 256, 8, 4000};
  int pictures = 0;
  for (int round = 0; round < 40; round++)
    for (int f = 0; f < COUNT(FORMAT); f++) {
      int w = 8 << any(6), h = 8 << any(6), n = w * h;
      bool soft = dstex_soft(FORMAT[f]), holes = !soft && any(2);
      u8 *px = malloc((size_t)n * 4), col[4000][3];
      pictures++;
      int nc = 1 + any(COLOURS[f] - (holes ? 1 : 0));
      for (int i = 0; i < nc; i++)
        for (int k = 0; k < 3; k++) col[i][k] = (u8)(any(32) * 255 / 31);
      for (int i = 0; i < n; i++) {
        memcpy(px + i * 4, col[any(nc)], 3);
        px[i * 4 + 3] = FORMAT[f] == DSTEX_A3I5   ? (u8)(any(8) * 255 / 7)
                        : FORMAT[f] == DSTEX_A5I3 ? (u8)(any(32) * 255 / 31)
                        : holes && !any(5)        ? 0
                                                  : 255;
      }
      for (int own = 0; own < 2; own++) { /* with the format given, then with
                                             the one that is chosen */
        Dstex a = {w, h, own ? 0 : FORMAT[f]}, b;
        size_t size;
        u8 *file = dstex_write(px, &a, &size),
           *back = file ? dstex_read(file, size, &b) : NULL;
        expect(back, "cannot be read back", a.format, w, h);
        if (!back) continue;
        expect(b.w == w && b.h == h && b.format == a.format, "wrong head",
               a.format, w, h);
        expect(own || a.format == FORMAT[f], "another format", a.format, w, h);
        bool eq = true;
        for (int i = 0; i < n; i++)
          eq &= px[i * 4 + 3] == back[i * 4 + 3] &&
                (!px[i * 4 + 3] || !memcmp(px + i * 4, back + i * 4, 3));
        expect(eq || (own && FORMAT[f] == DSTEX_DIRECT && nc > 255),
               "other pixels", a.format, w, h);
        for (int k = 0; k < 30; k++) {
          size_t cut = (size_t)any((int)size);
          u8 *p = malloc(cut + 1);
          memcpy(p, file, cut);
          u8 *o = dstex_read(p, cut, &b);
          expect(!o, "read although it is cut off", a.format, w, h);
          free(o);
          free(p);
        }
        free(back);
        free(file);
      }
      free(px);
    }
  Dstex t = {12, 8, 0};
  size_t size;
  u8 none[12 * 8 * 4] = {0};
  expect(!dstex_write(none, &t, &size), "a side of 12 pixels was accepted", 0,
         12, 8);
  printf("dstex: %d pictures, %d problems\n", pictures, bad);
  return bad > 0;
}
