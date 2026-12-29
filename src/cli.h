/* What kit-extract and kit-dstex share: files, folders and messages. */
#ifndef CLI_H
#define CLI_H
#include "wf.h"

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif
enum { PATH = 1024 };
typedef struct {
  u8 *d;
  size_t n;
} Data;

extern bool own_window;   /* started from the desktop: the window would close at
                             the end */
extern const char *blame; /* what die() writes before its message, for
                             launchers; normally nothing */
void cli_start(int argc, char **argv);
[[noreturn]] void leave(int code);
[[noreturn, gnu::format(printf, 1, 2)]] void die(const char *f, ...);

bool read_file(const char *path, Data *o); /* with a 0 behind the end */
bool is_dir(const char *path);
void write_file(const char *path, const u8 *d,
                size_t n); /* makes the folders above it; the file appears under
                              its name only when it is complete */
#endif
