/* kit-extract: takes the files out of a .nds ROM and out of FileSystem.pak, and
 * puts them where the game looks for them. */
#include "cli.h"
#include "pak.h"
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#elifdef __APPLE__
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif

static const char USAGE[] =
    "kit-extract FILE [FOLDER] [options]\n"
    "\n"
    "FILE is the .nds ROM or FileSystem.pak. Its contents go to FOLDER, or else to\n"
    "a folder beside FILE with the same name.\n"
    "\n"
    "  --gamedata      put the files from FileSystem.pak into the folder gamedata\n"
    "                  beside this program, where the game looks for them\n"
    "  --gamedata-pak  put only FileSystem.pak there; the game can read it directly\n"
    "  --setup         for launchers: --gamedata-pak --overwrite, with messages that\n"
    "                  they can read. Without FILE it checks what is there already.\n"
    "  --overwrite     also replace files that are there already and are different\n"
    "  --names LIST    a text file with paths, one on each line, for an archive\n"
    "                  with files that this program does not know\n"
    "\n"
    "Without an option, and started by dropping FILE on it, the program asks.\n";

static bool overwrite;
static int written, same, kept;
static char kept_first[PATH];
/* A file appears under its name only when it is complete. One that is there
 * already and is different may be the user's own work. */
static void put(const char *dir, const char *name, const u8 *d, size_t n) {
  char p[PATH];
  int l = snprintf(p, sizeof p, "%s/", dir), start = l;
  for (const char *c = name; *c && l < PATH - 1; c++)
    p[l++] = *c == '\\'                              ? '/'
             : (u8)*c < 32 || strchr("<>:\"|?*", *c) ? '_'
                                                     : *c;
  p[l] = 0;
  if (l >= PATH - 1) die("The path of %s is too long.", name);
  for (char *c = p + start; *c;) {
    size_t k = strcspn(c, "/");
    if (!k || (c[0] == '.' && (k == 1 || (k == 2 && c[1] == '.'))))
      die("The name \"%s\" is not allowed.", name);
    c += k;
    c += *c == '/';
  }
  Data old;
  if (read_file(p, &old)) {
    bool eq = old.n == n && !memcmp(old.d, d, n);
    free(old.d);
    if (eq) {
      same++;
      return;
    }
    if (!overwrite) {
      if (!kept++) snprintf(kept_first, sizeof kept_first, "%s", p);
      return;
    }
  }
  write_file(p, d, n);
  written++;
}
static void report(const char *dir) {
  printf("%s\n  %d file%s written", dir, written, written == 1 ? "" : "s");
  if (same) printf(", %d were there already", same);
  printf("\n");
  if (kept)
    printf(
        "  %d files were there already with other contents and have been left alone,\n  for example %s\n  Use --overwrite to replace them.\n",
        kept, kept_first);
  written = same = kept = 0;
}

/* ---- FileSystem.pak ---- */

static bool from_memory(void *from, u64 at, void *to, size_t n) {
  const Data *m = from;
  if (at > m->n || n > m->n - at) return false;
  memcpy(to, m->d + at, n);
  return true;
}
static bool has(const Pak *p, const char *path) {
  u32 c = pak_crc(path);
  for (int i = 0; i < p->n; i++)
    if (p->e[i].crc == c) return true;
  return false;
}
static void put_pak(const Pak *p, const char *dir) {
  int bad = 0, unknown = 0;
  for (int i = 0; i < p->n; i++) {
    const PakEntry *e = &p->e[i];
    const char *name = pak_name(e->crc);
    char number[16];
    if (!name) {
      snprintf(number, sizeof number, "%08X.bin", e->crc);
      name = number;
      unknown++;
    }
    u8 *d = malloc((size_t)e->size + 1);
    if (!d) die("There is not enough memory.");
    if (pak_load(p, i, d))
      put(dir, name, d, e->size);
    else {
      fprintf(stderr, "%s is damaged and was left out.\n", name);
      bad++;
    }
    free(d);
    if (own_window && (i + 1) % 100 == 0) {
      printf("\r%d of %d files", i + 1, p->n);
      fflush(stdout);
    }
  }
  if (own_window) printf("\r                         \r");
  report(dir);
  if (unknown)
    printf(
        "  %d files have no known name. They are called after their number in the archive.\n",
        unknown);
  if (bad)
    die("%d files are damaged. The archive or the ROM is not a good copy.",
        bad);
}

/* ---- the ROM ---- */

static u32 rd(const Data *r, u64 at, int bytes) {
  u32 v = 0;
  for (int i = 0; i < bytes; i++)
    if (at + (u64)i < r->n) v |= (u32)r->d[at + (u64)i] << (8 * i);
  return v;
}
static bool is_rom(const Data *r) {
  u32 c = 0xffff;
  if (r->n < 0x200) return false;
  for (int i = 0; i < 0x15e; i++) {
    c ^= r->d[i];
    for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xa001 : c >> 1;
  }
  return c == rd(r, 0x15e, 2);
}
typedef void (*Each)(void *to, const char *name, Data file);
static Data piece(const Data *r, u64 at, u64 n, const char *what) {
  if (at > r->n || n > r->n - at)
    die("The ROM is cut off: %s is not complete.", what);
  return (Data){r->d + at, (size_t)n};
}
static Data by_number(const Data *r, u32 id, const char *what) {
  u64 at = (u64)rd(r, 0x48, 4) + 8 * (u64)id;
  if (8 * (u64)id + 8 > rd(r, 0x4c, 4))
    die("The ROM is damaged: %s has no place in it.", what);
  u32 a = rd(r, at, 4), b = rd(r, at + 4, 4);
  if (b < a) die("The ROM is damaged: %s has no size.", what);
  return piece(r, a, b - a, what);
}
static void rom_folder(const Data *r, u32 dir, const char *above, int depth,
                       int *left, Each each, void *to) {
  u64 names = rd(r, 0x40, 4), at = names + rd(r, names + 8 * (u64)dir, 4);
  u32 id = rd(r, names + 8 * (u64)dir + 4, 2);
  for (u32 k; at < r->n && (k = r->d[at]); id++) {
    if (depth > 16 || --*left < 0)
      die("The ROM is damaged: its list of files does not end.");
    char p[PATH];
    snprintf(p, sizeof p, "%s/%.*s", above, (int)(k & 127),
             at + 1 + (k & 127) <= r->n ? (const char *)r->d + at + 1 : "");
    at += 1 + (k & 127);
    if (k & 128) {
      rom_folder(r, rd(r, at, 2) & 0xfff, p, depth + 1, left, each, to);
      at += 2;
      id--;
    } else
      each(to, p, by_number(r, id, p));
  }
}
static void rom_files(const Data *r, Each each, void *to) {
  int left = 65536;
  if (rd(r, 0x44, 4)) rom_folder(r, 0, "files", 0, &left, each, to);
}
static void each_put(void *dir, const char *name, Data f) {
  put(dir, name, f.d, f.n);
}
static void each_find(void *to, const char *name, Data f) {
  const char *want = "/filesystem.pak";
  size_t l = strlen(name), k = strlen(want);
  if (l < k) return;
  for (size_t i = 0; i < k; i++) {
    char c = name[l - k + i];
    if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != want[i]) return;
  }
  *(Data *)to = f;
}
static void put_rom(const Data *r, const char *dir) {
  Data p = piece(r, 0, 0x200, "the header");
  put(dir, "header.bin", p.d, p.n);
  p = piece(r, rd(r, 0x20, 4), rd(r, 0x2c, 4), "arm9.bin");
  put(dir, "arm9.bin", p.d, p.n);
  p = piece(r, rd(r, 0x30, 4), rd(r, 0x3c, 4), "arm7.bin");
  put(dir, "arm7.bin", p.d, p.n);
  u32 at = rd(r, 0x68, 4), v = rd(r, at, 2);
  if (at) {
    p = piece(r, at,
              v == 0x103 ? 0x23c0
              : v == 3   ? 0xa40
              : v == 2   ? 0x940
                         : 0x840,
              "banner.bin");
    put(dir, "banner.bin", p.d, p.n);
  }
  for (int cpu = 0; cpu < 2; cpu++)
    for (u32 i = 0, t = rd(r, cpu ? 0x58 : 0x50, 4),
             n = rd(r, cpu ? 0x5c : 0x54, 4) / 32;
         i < n && i < 65536; i++) {
      char s[64];
      snprintf(s, sizeof s, "overlay/arm%d_%04u.bin", cpu ? 7 : 9, i);
      p = by_number(r, rd(r, t + 32 * (u64)i + 0x18, 4), s);
      put(dir, s, p.d, p.n);
    }
  rom_files(r, each_put, (void *)dir);
  report(dir);
}

/* ---- */

static void beside_program(char *p, const char *name) {
#ifdef _WIN32
  if (!GetModuleFileNameA(NULL, p, PATH - 64)) *p = 0;
#elifdef __APPLE__
  uint32_t n = PATH - 64;
  if (_NSGetExecutablePath(p, &n)) *p = 0;
#else
  ssize_t n = readlink("/proc/self/exe", p, PATH - 64);
  p[n > 0 ? n : 0] = 0;
#endif
  char *s = p;
  for (char *c = p; *c; c++)
    if (*c == '/' || *c == '\\') s = c + 1;
  snprintf(s, 64, "%s", name);
}
int main(int argc, char **argv) {
  cli_start(argc, argv);
  const char *file = NULL, *folder = NULL, *list = NULL;
  bool loose = false, archive = false, setup = false;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (!strcmp(a, "--gamedata"))
      loose = true;
    else if (!strcmp(a, "--gamedata-pak"))
      archive = true;
    else if (!strcmp(a, "--overwrite"))
      overwrite = true;
    else if (!strcmp(a, "--setup"))
      setup = archive = overwrite = true;
    else if (!strcmp(a, "--names") && i + 1 < argc)
      list = argv[++i];
    else if (a[0] == '-' || folder) {
      fputs(USAGE, stdout);
      return strcmp(a, "--help") ? 2 : 0;
    } else if (file)
      folder = a;
    else
      file = a;
  }
  char data[PATH], own[PATH], there[PATH + 32];
  beside_program(data, "gamedata");
  snprintf(there, sizeof there, "%s/FileSystem.pak", data);
  /* the form of recomplauncher.json: the launcher asks for the file "game"
   * again and shows the reason */
  if (setup) {
    blame = "wrong-input game ";
    if (!file) file = there;
  }
  if (!file) {
    fputs(USAGE, stdout);
    if (own_window)
      printf("\nDrop the .nds file or FileSystem.pak on this program.\n");
    leave(2);
  }
  if (loose && archive) die("Choose either --gamedata or --gamedata-pak.");
  if (list) {
    Data l;
    if (!read_file(list, &l)) die("%s cannot be read.", list);
    pak_learn((char *)l.d);
  }

  Data in, box = {0};
  if (!read_file(file, &in))
    die("%s cannot be read: %s", file, strerror(errno));
  bool rom = is_rom(&in);
  if (rom)
    rom_files(&in, each_find, &box);
  else
    box = in;
  Pak pak = {0};
  bool ok = box.n && pak_open(&pak, from_memory, &box, box.n);
  if (!rom && !ok)
    die("%s is neither a Nintendo DS ROM nor a complete FileSystem.pak.", file);
  if (rom)
    printf("ROM %.12s (%.4s), %s\n", (const char *)in.d,
           (const char *)in.d + 12,
           ok ? "with FileSystem.pak" : "without a usable FileSystem.pak");
  if (ok)
    printf("FileSystem.pak: %d files, %.1f MB\n", pak.n, (double)box.n / 1e6);

  snprintf(own, sizeof own, "%s", file);
  char *dot = NULL;
  for (char *c = own; *c; c++)
    if (*c == '.')
      dot = c;
    else if (*c == '/' || *c == '\\')
      dot = NULL;
  if (dot)
    *dot = 0;
  else
    snprintf(own + strlen(own), sizeof own - strlen(own),
             "_files"); /* a file cannot have the same path as the folder */
  bool usable = ok && has(&pak, "scripts\\main.lua");
  if (!folder && !loose && !archive && own_window && usable) {
    printf(
        "\n  1  Put the files of the game into %s\n  2  Put only FileSystem.pak there. The game can read it directly.\n  3  Take the %s apart into %s\n\nWhich one? ",
        data, rom ? "ROM" : "archive", own);
    fflush(stdout);
    char b[32];
    if (!fgets(b, sizeof b, stdin)) *b = 0;
    printf("\n");
    if (*b == '1')
      loose = true;
    else if (*b == '2')
      archive = true;
    else if (*b != '3') {
      printf("Nothing was done.\n");
      leave(0);
    }
  }
  if ((loose || archive) && !usable)
    die(ok ? "This FileSystem.pak belongs to another game: Scripts/main.lua is missing."
           : "There is no usable FileSystem.pak in this ROM.");
  blame = ""; /* the file is the right one; what can fail now is writing */
  if (folder || (!loose && !archive)) {
    if (rom)
      put_rom(&in, folder ? folder : own);
    else
      put_pak(&pak, folder ? folder : own);
  }
  if (loose) put_pak(&pak, data);
  if (archive) {
    put(data, "FileSystem.pak", box.d, box.n);
    if (setup)
      printf("progress 1 %s\n",
             written ? "The game files are ready" : "Already built");
    report(data);
    char p[PATH + 32];
    snprintf(p, sizeof p, "%s/%s", data,
             pak_name(pak_crc("scripts\\main.lua")));
    for (char *c = p; *c; c++)
      if (*c == '\\') *c = '/';
    FILE *f = fopen(p, "rb");
    if (f) {
      fclose(f);
      printf(
          "  There are loose files, too. The game uses them before those in FileSystem.pak.\n");
    }
  }
  leave(0);
}