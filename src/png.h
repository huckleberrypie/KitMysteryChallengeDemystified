/* PNG files for kit-dstex. */
#ifndef PNG_H
#define PNG_H
#include "cli.h"

bool png_is(const Data *file);
bool png_size(const Data *file, int *w, int *h);
u8 *png_read(const Data *file, int *w,
             int *h); /* RGBA, top row first; NULL if the file is damaged */
Data png_write(const u8 *rgba, int w,
               int h); /* d is NULL if there is not enough memory */
Data png_write_rgb(const u8 *rgb, int w, int h);
#endif
