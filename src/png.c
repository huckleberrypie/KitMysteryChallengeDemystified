/* PNG files for kit-dstex, through stb. */
#include "png.h"
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

bool png_is(const Data *f) {
  return f->n > 8 && !memcmp(f->d, "\x89PNG\r\n\x1a\n", 8);
}
bool png_size(const Data *f, int *w, int *h) {
  int k;
  return f->n < INT32_MAX && stbi_info_from_memory(f->d, (int)f->n, w, h, &k);
}
u8 *png_read(const Data *f, int *w, int *h) {
  int k;
  return f->n < INT32_MAX ? stbi_load_from_memory(f->d, (int)f->n, w, h, &k, 4)
                          : NULL;
}
static void keep(void *to, void *d, int n) {
  Data *o = to;
  o->d = malloc((size_t)n);
  if (o->d) {
    memcpy(o->d, d, (size_t)n);
    o->n = (size_t)n;
  }
}
Data png_write(const u8 *rgba, int w, int h) {
  Data o = {0};
  stbi_write_png_to_func(keep, &o, w, h, 4, rgba, w * 4);
  return o;
}
Data png_write_rgb(const u8 *rgb, int w, int h) {
  Data o = {0};
  stbi_write_png_to_func(keep, &o, w, h, 3, rgb, w * 3);
  return o;
}
