/* FileSystem.pak, the archive with all files of the game. The game and
 * kit-extract share this code; docs/filesystem-pak.md describes the format. */
#ifndef PAK_H
#define PAK_H
#include "wf.h"

typedef bool (*PakRead)(void *from, u64 at, void *to, size_t n);
typedef struct {
  u32 crc, at, size, parts;
} PakEntry;
typedef struct {
  PakRead read;
  void *from;
  u64 size;
  PakEntry *e;
  int n;
} Pak;

bool pak_open(Pak *p, PakRead read, void *from,
              u64 size); /* false if it is not such an archive, or cut off */
void pak_close(Pak *p);
bool pak_load(const Pak *p, int i,
              u8 *out); /* out has room for e[i].size bytes; false if this file
                           is damaged */
u32 pak_crc(
    const char *path); /* the archive has no names, only these numbers */
const char *pak_name(u32 crc); /* the path with this number as far as it is
                                  known (pak_names.txt), or NULL */
void pak_learn(char *list); /* more paths, one on each line; list is changed and
                               has to stay */

size_t wf_unpack(const u8 *d, const u8 *end, u8 *o,
                 size_t cap); /* the game's own compression; returns the number
                                 of bytes written */
#endif