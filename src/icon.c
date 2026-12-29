/* Makes the .ico files of the programs, only during the build: icon IN.png
   OUT.ico [IN.png OUT.ico ...] An .ico holds the picture in several sizes, and
   Windows takes the one it needs: 16 pixels in a title bar, 256 in a folder
   with large pictures. */
#include "cli.h"
#include "png.h"
#include <math.h>

static const int SIZES[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
enum { COUNT_SIZES = sizeof SIZES / sizeof *SIZES, LARGEST = 256 };

static u8 out[1 << 20];
static size_t end;
static void bytes(const void *d, size_t n) {
  if (end + n > sizeof out) die("The picture is too large.");
  memcpy(out + end, d, n);
  end += n;
}
static void number(u32 v, int size) {
  u8 b[4] = {(u8)v, (u8)(v >> 8), (u8)(v >> 16), (u8)(v >> 24)};
  bytes(b, (size_t)size);
}

/* How much of a pixel lies between two positions */
static double part(int pixel, double from, double to) {
  return fmax(0, fmin(pixel + 1, to) - fmax(pixel, from));
}

/* Each new pixel is the average of those under it. Clear pixels have a colour,
 * too. It must not show at the edges, so colours count by their opacity. */
static void shrink(const u8 *picture, int side, u8 *small, int size) {
  const double step = (double)side / size;
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++) {
      double colour[3] = {0}, opacity = 0, area = 0;
      for (int v = (int)(y * step); v < side && v < (y + 1) * step; v++)
        for (int u = (int)(x * step); u < side && u < (x + 1) * step; u++) {
          const u8 *p = picture + 4 * (v * side + u);
          const double a = part(u, x * step, (x + 1) * step) *
                           part(v, y * step, (y + 1) * step);
          for (int i = 0; i < 3; i++) colour[i] += a * p[3] * p[i];
          opacity += a * p[3];
          area += a;
        }
      u8 *q = small + 4 * (y * size + x);
      for (int i = 0; i < 3; i++)
        q[i] = opacity > 0 ? (u8)lround(colour[i] / opacity) : 0;
      q[3] = (u8)lround(opacity / area);
    }
}

/* The smaller sizes are bitmaps, because not every program can read PNG there:
 * bottom row first, blue before red, then a mask of one bit per pixel */
static void bitmap(const u8 *p, int size) {
  number(40, 4);
  number((u32)size, 4);
  number((u32)size * 2, 4);
  number(1, 2);
  number(32, 2);
  for (int i = 0; i < 6; i++) number(0, 4);
  for (int y = size - 1; y >= 0; y--)
    for (int x = 0; x < size; x++) {
      const u8 *c = p + 4 * (y * size + x);
      bytes((u8[]){c[2], c[1], c[0], c[3]}, 4);
    }
  for (int y = size - 1; y >= 0; y--) {
    u8 row[LARGEST / 8] = {0};
    for (int x = 0; x < size; x++)
      if (!p[4 * (y * size + x) + 3]) row[x / 8] |= (u8)(0x80 >> (x % 8));
    bytes(row, (size_t)(size + 31) / 32 * 4);
  }
}

static void make(const char *from, const char *to) {
  Data in;
  int w = 0, h = 0;
  u8 *picture = read_file(from, &in) ? png_read(&in, &w, &h) : NULL;
  if (!picture) die("%s is not a PNG picture.", from);
  if (w != h || w < LARGEST)
    die("%s has %d x %d pixels. An icon needs a square with at least %d x %d.",
        from, w, h, LARGEST, LARGEST);

  end = 0;
  number(0, 2);
  number(1, 2);
  number(COUNT_SIZES, 2);
  const size_t list = end;
  end += 16 * COUNT_SIZES;
  for (int i = 0; i < COUNT_SIZES; i++) {
    static u8 small[4 * LARGEST * LARGEST];
    const int size = SIZES[i];
    const size_t start = end;
    shrink(picture, w, small, size);
    if (size == LARGEST) {
      Data png = png_write(small, size, size);
      if (!png.d) die("There is not enough memory.");
      bytes(png.d, png.n);
    } else
      bitmap(small, size);

    const size_t behind = end;
    end = list + 16 * (size_t)i; /* 256 is written as 0 */
    number((u8)size, 1);
    number((u8)size, 1);
    number(0, 2);
    number(1, 2);
    number(32, 2);
    number((u32)(behind - start), 4);
    number((u32)start, 4);
    end = behind;
  }
  write_file(to, out, end);
}

int main(int argc, char **argv) {
  if (argc < 3 || argc % 2 == 0)
    die("icon IN.png OUT.ico [IN.png OUT.ico ...]");
  for (int i = 1; i < argc; i += 2) make(argv[i], argv[i + 1]);
  return 0;
}
