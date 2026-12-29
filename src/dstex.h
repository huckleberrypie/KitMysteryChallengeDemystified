/* .dstex, the textures of the game. The game and kit-dstex share this code;
 * docs/model-format.md describes the format. */
#ifndef DSTEX_H
#define DSTEX_H
#include "wf.h"

/* A3I5: 32 colours, 8 steps of transparency. A5I3: 8 colours, 32 steps. The
 * others only know visible and invisible. */
enum {
  DSTEX_A3I5 = 1,
  DSTEX_4,
  DSTEX_16,
  DSTEX_256,
  DSTEX_A5I3 = 6,
  DSTEX_DIRECT
};
/* colours: length of the palette; before: colours of a picture before they were
 * reduced */
typedef struct {
  int w, h, format;
  int colours, before;
} Dstex;

u8 *dstex_read(const u8 *file, size_t n,
               Dstex *t); /* the pixels as RGBA, top row first; NULL if the file
                             is damaged */
/* The opposite. t has the size and the format, or 0 for the smallest one that
 * suits the picture. NULL if the size is not allowed. */
u8 *dstex_write(const u8 *rgba, Dstex *t, size_t *n);
bool dstex_side(int pixels); /* whether a side may have this length */
static inline bool dstex_soft(int format) {
  return format == DSTEX_A3I5 || format == DSTEX_A5I3;
}
#endif
