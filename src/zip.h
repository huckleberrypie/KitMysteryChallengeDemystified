/* Reads zip files. A file is unpacked into memory when it is wanted; nothing is
 * ever written to the disk. */
#ifndef ZIP_H
#define ZIP_H
#include "wf.h"

/* name: with forward slashes */
typedef struct {
  char *name;
  u32 crc, packed, size, at;
  bool deflated;
} ZipFile;
/* all: the whole file, if vfs.c has it in memory */
typedef struct Zip {
  void *io;
  char *path;
  u64 size;
  ZipFile *f;
  int n;
  const u8 *all;
} Zip;

Zip *zip_open(const char *path, char *err,
              size_t errlen); /* NULL if the file is damaged, or if one of its
                                 names or entries is not allowed */
u8 *zip_read(const Zip *z, int i,
             size_t *size); /* zero-terminated, or NULL; SDL_free() */
void zip_close(Zip *z);

bool path_ok(const char *name); /* a relative path that stays below its folder:
                                   no "..", no drive, no control characters */
u32 crc32_of(const u8 *d, size_t n);
bool zip_inflate(const u8 *in, size_t n, u8 *out,
                 size_t size); /* true if in unpacks to exactly size bytes */
#endif
