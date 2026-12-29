/* What kit-extract and kit-dstex share. */
#include "cli.h"
#include <errno.h>
#include <stdarg.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define MAKE_DIR(p) _mkdir(p)
#else
#define MAKE_DIR(p) mkdir(p, 0777)
#endif

bool own_window;
const char *blame = "";
#ifdef _WIN32
int _dowildcard = -1; /* the start code of MinGW replaces *.png by the names of
                         the files, as the shells of other systems do */
#endif
void cli_start(int argc, char **argv) {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
  DWORD who[2], mode;
  own_window = GetConsoleProcessList(who, 2) == 1;
  /* A launcher gives the program a console that nobody sees, and reads the
   * output itself. Nobody could press Enter there. */
  if (!GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) ||
      !GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode))
    own_window = false;
  for (int i = 1; i < argc;
       i++) { /* "my folder\" arrives as my folder", with everything behind it
                 as far as the next quotation mark */
    char *q = strchr(argv[i], '"');
    if (q && !q[1])
      *q = 0;
    else if (q)
      die("Leave out the backslash before a quotation mark: %s", argv[i]);
  }
#else
  (void)argc;
  (void)argv;
#endif
}
void leave(int code) {
  if (own_window) {
    printf("\nPress Enter to close.\n");
    fflush(stdout);
    for (int c; (c = getchar()) != '\n' && c != EOF;) {
    }
  }
  exit(code);
}
void die(const char *f, ...) {
  va_list a;
  va_start(a, f);
  fflush(stdout);
  fputs(blame, stderr);
  vfprintf(stderr, f, a);
  va_end(a);
  fputc('\n', stderr);
  leave(1);
}

bool read_file(const char *path, Data *o) {
  FILE *f = fopen(path, "rb");
  *o = (Data){0};
  if (!f) return false;
  size_t room = 1 << 20, k;
  o->d = malloc(room + 1);
  while (o->d && (k = fread(o->d + o->n, 1, room - o->n, f)) > 0)
    if ((o->n += k) == room) {
      room *= 2;
      u8 *m = realloc(o->d, room + 1);
      if (!m) free(o->d);
      o->d = m;
    }
  bool ok = o->d && !ferror(f);
  fclose(f);
  if (!ok) {
    free(o->d);
    *o = (Data){0};
    return false;
  }
  o->d[o->n] = 0;
  return true;
}
bool is_dir(const char *p) {
  struct stat s;
  return !stat(p, &s) && (s.st_mode & S_IFMT) == S_IFDIR;
}
static void make_dirs(char *path) { /* the folders above a file */
  for (char *c = path + 1; *c; c++)
    if ((*c == '/' || *c == '\\') && c[-1] != ':' && c[-1] != '/' &&
        c[-1] != '\\') {
      char was = *c;
      *c = 0;
      if (!is_dir(path) && MAKE_DIR(path) && !is_dir(path))
        die("The folder %s could not be made: %s", path, strerror(errno));
      *c = was;
    }
}
void write_file(const char *path, const u8 *d, size_t n) {
  char p[PATH], t[PATH + 8];
  if (snprintf(p, sizeof p, "%s", path) >= PATH)
    die("The path of %s is too long.", path);
  make_dirs(p);
  snprintf(t, sizeof t, "%s.new", p);
  FILE *f = fopen(t, "wb");
  bool ok = f && fwrite(d, 1, n, f) == n;
  if (f && fclose(f)) ok = false;
  if (ok) {
    remove(p);
    ok = !rename(t, p);
  }
  if (!ok) {
    int e = errno;
    remove(t);
    die("%s could not be written: %s", p, strerror(e));
  }
}
