#include "pak.h"
#include "zip.h"
#include "prof.h"
#include <SDL3/SDL.h>
#include <stdarg.h>

int wf_warnings;
/* The last lines of the log stay for the console. --quiet: the log is kept
 * back, and its end comes out when something goes wrong. */
enum { LINES = 300, TAIL = 40 };
static char *lines[LINES];
static int nlines, held;
static bool quiet; /* held: how many lines have not come out yet */
int wf_log_count(void) { return nlines < LINES ? nlines : LINES; }
const char *wf_log_line(int i) {
  return lines[(nlines - wf_log_count() + i) % LINES];
}
void wf_log_clear(void) {
  for (int i = 0; i < LINES; i++) {
    free(lines[i]);
    lines[i] = NULL;
  }
  nlines = held = 0;
}
void wf_quiet(bool on) {
  if (quiet && !on) {
    quiet = false;
    for (int n = wf_log_count(), i = n - (held < TAIL ? held : TAIL) < 0
                                         ? 0
                                         : n - (held < TAIL ? held : TAIL);
         i < n; i++)
      fprintf(stderr, "%s\n", wf_log_line(i));
    fflush(stderr);
  }
  quiet = on;
  held = 0;
}

void wf_log(const char *fmt, ...) {
  char b[1024];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  if (!strncmp(b, "warning", 7)) wf_warnings++;
  size_t n = strlen(b) + 1;
  char *s = malloc(n);
  if (s) {
    memcpy(s, b, n);
    free(lines[nlines % LINES]);
    lines[nlines++ % LINES] = s;
  }
  if (quiet) {
    held++;
    return;
  }
  fprintf(stderr, "%s\n", b);
  fflush(stderr);
}
void wf_fatal(const char *fmt, ...) {
  char b[1024];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  wf_quiet(false);
  fprintf(stderr, "fatal: %s\n", b);
  fflush(stderr);
  if (!SDL_getenv("WF_HEADLESS"))
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Kit", b, NULL);
  exit(1);
}

u8 *file_load(const char *path, size_t *size) {
  size_t n = 0;
  const int was = prof(P_DISK);
  u8 *d = SDL_LoadFile(path, &n);
  prof(was);
  if (d) {
    const char *a = path;
    for (const char *c = path; *c; c++)
      if (*c == '/' || *c == '\\') a = c + 1;
    prof_disk(n, false);
    prof_loaded(a);
  }
  if (size) *size = n;
  return d;
}

/* The game's files, loose in a folder or inside FileSystem.pak. If there are
   both, a loose file comes before the one in the archive. Over them lie the
   files of the packages (mods.c). */
/* real: the loose file, or NULL: number no in zip or in the archive; owner: the
 * package, or 0 */
typedef struct {
  char *key, *real;
  const Zip *zip;
  int no, owner;
} Entry;
static Entry *ents;
static int nents, cap;
static Entry *base;
static int nbase; /* the game alone, as long as packages lie over it */

void vfs_norm(char *out, size_t n, const char *in) {
  size_t k = 0;
  for (; *in && k + 1 < n; in++) {
    char c = *in == '\\' ? '/' : (char)SDL_tolower((u8)*in);
    if (c == '/' && (k == 0 || out[k - 1] == '/')) continue;
    out[k++] = c;
  }
  out[k] = 0;
}
static int cmp(const void *a, const void *b) {
  return strcmp(((const Entry *)a)->key, ((const Entry *)b)->key);
}

typedef struct {
  const char *root;
  size_t skip;
} Walk;
static SDL_EnumerationResult SDLCALL visit(void *ud, const char *dir,
                                           const char *name) {
  Walk *w = ud;
  char full[1024], key[1024];
  SDL_PathInfo pi;
  size_t dl = strlen(dir);
  snprintf(full, sizeof full, "%s%s%s", dir,
           dl && (dir[dl - 1] == '/' || dir[dl - 1] == '\\') ? "" : "/", name);
  if (!SDL_GetPathInfo(full, &pi)) return SDL_ENUM_CONTINUE;
  if (pi.type == SDL_PATHTYPE_DIRECTORY) {
    SDL_EnumerateDirectory(full, visit, w);
    return SDL_ENUM_CONTINUE;
  }
  if (nents == cap) {
    cap = cap ? cap * 2 : 4096;
    ents = realloc(ents, (size_t)cap * sizeof *ents);
  }
  vfs_norm(key, sizeof key, full + w->skip);
  ents[nents++] = (Entry){SDL_strdup(key), SDL_strdup(full)};
  return SDL_ENUM_CONTINUE;
}
static const Entry *look(const char *key) {
  Entry k = {.key = (char *)key};
  return nents ? bsearch(&k, ents, (size_t)nents, sizeof *ents, cmp) : NULL;
}
static const Entry *find(const char *path) {
  char key[1024];
  vfs_norm(key, sizeof key, path);
  const Entry *e = look(key);
  if (e) return e;
  snprintf(key, sizeof key, "%08x.bin", pak_crc(key));
  return look(key); /* a file whose name is not in the list, for example of a
                       changed archive */
}

/* ---- reading ahead ---- */

/* On a system with slow files and enough memory, a thread reads the archive and
   the packages that are in use, while the game goes on. The main thread takes
   from there what has arrived, and reads the rest itself as usual. "have" is
   what connects the two: the bytes up to there are complete and never change.
 */
/* number 0 is the archive; a loose file of a package has no zip; lent: see
 * vfs_lend */
typedef struct {
  char *path;
  const Zip *zip;
  u8 *d;
  size_t size;
  SDL_AtomicInt have;
  bool lent;
} Ahead;
static Ahead *ahead;
static int nahead;
static SDL_Thread *reader;
static SDL_AtomicInt reader_ends;
static Uint64 ahead_ns;
static bool ahead_told;
static size_t ahead_have(const Ahead *a) {
  return (size_t)SDL_GetAtomicInt((SDL_AtomicInt *)&a->have);
}
static int SDLCALL read_ahead(void *u) {
  enum { PIECE = 64 << 10 }; /* the game may have to wait for one */
  const size_t most = 64 << 20, more = 16 << 20;
  size_t packages = 0;
  const Uint64 from = SDL_GetTicksNS();
  (void)u;
  SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
  for (int i = 0; i < nahead && !SDL_GetAtomicInt(&reader_ends); i++) {
    Ahead *a = &ahead[i];
    size_t n = ahead_have(a);
    if (n && n == a->size) {
      packages += i ? n : 0;
      continue;
    }
    SDL_IOStream *f = a->path ? SDL_IOFromFile(a->path, "rb") : NULL;
    const Sint64 size = f ? SDL_GetIOSize(f) : 0;
    /* not the file that it was */
    if (a->d && (Sint64)a->size != size) {
      if (f) SDL_CloseIO(f);
      continue;
    }
    if (size > 0 && (u64)size <= (i ? more - packages : most) &&
        (a->d || (a->d = SDL_malloc((size_t)size))) &&
        SDL_SeekIO(f, (Sint64)n, SDL_IO_SEEK_SET) >= 0) {
      a->size = (size_t)size;
      packages += i ? a->size : 0;
      for (size_t k; n < a->size && !SDL_GetAtomicInt(&reader_ends);
           SDL_SetAtomicInt(&a->have, (int)(n += k)))
        if (!(k = SDL_ReadIO(f, a->d + n,
                             a->size - n < PIECE ? a->size - n : PIECE)))
          break;
    }
    if (f) SDL_CloseIO(f);
  }
  ahead_ns += SDL_GetTicksNS() - from;
  return 0;
}
static void ahead_wait(void) {
  if (!reader) return;
  SDL_SetAtomicInt(&reader_ends, 1);
  SDL_WaitThread(reader, NULL);
  SDL_SetAtomicInt(&reader_ends, 0);
  reader = NULL;
}
static void ahead_drop(Ahead *a) {
  if (a->zip) ((Zip *)a->zip)->all = NULL;
  SDL_free(a->path);
  if (!a->lent) SDL_free(a->d);
  *a = (Ahead){0};
}
static const u8 *ahead_all(const Ahead *a) {
  const size_t n = ahead_have(a);
  return n && n == a->size ? a->d : NULL;
}
static const Ahead *ahead_find(const char *path) {
  for (int i = 1; i < nahead; i++)
    if (ahead[i].path && !strcmp(ahead[i].path, path)) return &ahead[i];
  return NULL;
}
static bool ahead_part(u64 at, void *to, size_t n) {
  if (!nahead || at + n > ahead_have(&ahead[0])) return false;
  memcpy(to, ahead[0].d + at, n);
  return true;
}
static void ahead_tell(void) { /* once, for the log */
  if (ahead_told || !reader ||
      SDL_GetThreadState(reader) != SDL_THREAD_COMPLETE)
    return;
  size_t n = 0;
  int files = 0;
  for (int i = 0; i < nahead; i++)
    if (ahead_all(&ahead[i])) {
      n += ahead[i].size;
      files++;
    }
  ahead_told = true;
  wf_log("read ahead: %d files, %.1f MB in %.1f s", files,
         (double)n / (1 << 20), (double)ahead_ns / 1e9);
}

static Pak pak;
static SDL_IOStream *pak_file;
static char pak_path[1024];
static bool read_at(SDL_IOStream *f, u64 at, void *to, size_t n) {
  const int was = prof(P_DISK);
  prof_disk(n, false);
  bool ok = SDL_SeekIO(f, (Sint64)at, SDL_IO_SEEK_SET) >= 0;
  for (size_t k; ok && n; n -= k, to = (u8 *)to + k)
    ok = (k = SDL_ReadIO(f, to, n)) > 0;
  prof(was);
  return ok;
}
/* A place consists of a hundred small files, and most of them are close
   together in the archive. Each read costs the memory card of a PS Vita one to
   three ms, however little it is. So whole blocks are read, and the last few
   are kept. 16 of 8 KB were tried on the console too: 7 % slower. */
enum { BLOCK = 32 << 10, BLOCKS = 4 };
static struct {
  u8 *data;
  u64 at, used;
  size_t n;
} block[BLOCKS];
static u64 block_now, pak_size;
static void blocks_forget(void) {
  for (int i = 0; i < BLOCKS; i++) block[i].n = 0;
}
static bool pak_io(void *f, u64 at, void *to, size_t n) {
  if (ahead_part(at, to, n)) return true;
  for (size_t k; n; n -= k, at += k, to = (u8 *)to + k) {
    const u64 start = at / BLOCK * BLOCK;
    const size_t skip = (size_t)(at - start);
    if (at >= pak_size) return false;
    /* large things need no help */
    if (!skip && n >= BLOCK) {
      k = n / BLOCK * BLOCK;
      if (!read_at(f, at, to, k)) return false;
      continue;
    }
    int b = 0;
    for (int i = 0; i < BLOCKS; i++) {
      if (block[i].n && block[i].at == start) {
        b = i;
        break;
      }
      if (block[i].used < block[b].used) b = i;
    }
    if (!block[b].n || block[b].at != start) {
      const size_t all =
          pak_size - start < BLOCK ? (size_t)(pak_size - start) : BLOCK;
      if (!block[b].data) block[b].data = malloc(BLOCK);
      block[b].n = 0;
      if (!block[b].data || !read_at(f, start, block[b].data, all))
        return false;
      block[b].n = all;
      block[b].at = start;
    }
    block[b].used = ++block_now;
    if (skip >= block[b].n) return false;
    k = block[b].n - skip;
    if (k > n) k = n;
    memcpy(to, block[b].data + skip, k);
  }
  return true;
}
static bool pak_mount(const char *file) {
  pak_file = SDL_IOFromFile(file, "rb");
  if (!pak_file) return false;
  snprintf(pak_path, sizeof pak_path, "%s", file);
  const Sint64 size = SDL_GetIOSize(pak_file);
  blocks_forget();
  pak_size = size > 0 ? (u64)size : 0;
  if (size < 0 || !pak_open(&pak, pak_io, pak_file, (u64)size)) {
    SDL_CloseIO(pak_file);
    pak_file = NULL;
    return false;
  }
  int loose = nents;
  Entry *all = malloc((size_t)(loose + pak.n) * sizeof *all);
  if (loose) memcpy(all, ents, (size_t)loose * sizeof *all);
  int n = loose;
  for (int i = 0; i < pak.n; i++) {
    const char *name = pak_name(pak.e[i].crc);
    char key[1024];
    if (name)
      vfs_norm(key, sizeof key, name);
    else
      snprintf(key, sizeof key, "%08x.bin", pak.e[i].crc);
    if (!look(key)) all[n++] = (Entry){.key = SDL_strdup(key), .no = i};
  }
  free(ents);
  ents = all;
  nents = cap = n;
  qsort(ents, (size_t)nents, sizeof *ents, cmp);
  return true;
}

/* root: a folder with the loose files, with FileSystem.pak or with both; or the
 * archive itself. Returns what is wrong, or NULL. */
const char *vfs_init(const char *root) {
  SDL_PathInfo pi;
  nents = 0;
  pak_close(&pak);
  if (pak_file) SDL_CloseIO(pak_file);
  pak_file = NULL;
  if (!SDL_GetPathInfo(root, &pi)) return "This does not exist.";
  const char *archive = pi.type == SDL_PATHTYPE_DIRECTORY ? NULL : root;
  if (!archive) {
    Walk w = {root, strlen(root)};
    if (!SDL_EnumerateDirectory(root, visit, &w))
      return "The folder cannot be read.";
    if (nents) qsort(ents, (size_t)nents, sizeof *ents, cmp);
    const Entry *e = look("filesystem.pak");
    if (e) archive = e->real;
  }
  int loose = nents;
  if (archive && !pak_mount(archive))
    return "FileSystem.pak is damaged, or it is not the archive of the game.";
  if (!vfs_exists("scripts/main.lua"))
    return archive
               ? "FileSystem.pak belongs to another game: Scripts/main.lua is missing."
               : "There is neither FileSystem.pak nor the files from it: Scripts/main.lua is missing.";
  if (archive)
    wf_log("game files: %d in %s, %d loose files before them", nents - loose,
           archive, archive == root ? 0 : loose - 1);
  else
    wf_log("game files: %d loose files in %s", nents, root);
  return NULL;
}
bool vfs_mount(const char *dir, const char *prefix) {
  int n = 0;
  char **l = SDL_GlobDirectory(dir, NULL, 0, &n);
  char v[512], full[1024], key[512];
  for (int i = 0; i < n; i++) {
    snprintf(v, sizeof v, "%s%s", prefix, l[i]);
    snprintf(full, sizeof full, "%s%s", dir, l[i]);
    vfs_norm(key, sizeof key, v);
    if (look(key)) {
      ((Entry *)look(key))->real = SDL_strdup(full);
      continue;
    }
    ents = realloc(ents, (size_t)(nents + 1) * sizeof *ents);
    cap = nents + 1;
    ents[nents++] = (Entry){SDL_strdup(key), SDL_strdup(full)};
    qsort(ents, (size_t)nents, sizeof *ents, cmp);
  }
  SDL_free(l);
  return n > 0;
}
/* Packages: one more file over the others, loose or number no of a zip file.
 * Returns whose file it covers: 0 is the game, -1 nobody. */
int vfs_lay(const char *path, const char *real, const Zip *zip, int no,
            int owner) {
  if (!base) {
    base = malloc(sizeof *base * (size_t)nents);
    memcpy(base, ents, sizeof *base * (size_t)nents);
    nbase = nents;
  }
  char key[1024];
  vfs_norm(key, sizeof key, path);
  Entry *e = (Entry *)look(key);
  const Entry mine = {SDL_strdup(key), real ? SDL_strdup(real) : NULL, zip, no,
                      owner};
  if (e) {
    const int was = e->owner;
    if (was) {
      SDL_free(e->key);
      SDL_free(e->real);
    }
    *e = mine;
    return was;
  }
  if (nents == cap) {
    cap += 256;
    ents = realloc(ents, (size_t)cap * sizeof *ents);
  }
  int a = 0, b = nents;
  while (a < b) {
    const int m = (a + b) / 2;
    if (strcmp(ents[m].key, key) < 0)
      a = m + 1;
    else
      b = m;
  }
  memmove(ents + a + 1, ents + a, sizeof *ents * (size_t)(nents++ - a));
  ents[a] = mine;
  return -1;
}
void vfs_bare(void) {
  if (!base) return;
  for (int i = 0; i < nents; i++)
    if (ents[i].owner) {
      SDL_free(ents[i].key);
      SDL_free(ents[i].real);
    }
  free(ents);
  ents = base;
  nents = cap = nbase;
  base = NULL;
}
/* The game alone, for comparing: file i of it, with its name; NULL after the
 * last one */
u8 *vfs_game(int i, const char **name, size_t *n) {
  const Entry *e = base ? base : ents;
  if (i >= (base ? nbase : nents)) return NULL;
  e += i;
  *name = e->key;
  if (e->real) return file_load(e->real, n);
  *n = pak.e[e->no].size;
  u8 *d = SDL_calloc(*n + 1, 1);
  if (d) pak_load(&pak, e->no, d);
  return d;
}
int vfs_owner(const char *path) {
  const Entry *e = find(path);
  return e ? e->owner : 0;
}
bool vfs_exists(const char *path) { return find(path) != NULL; }
const char *vfs_key(const char *path) {
  const Entry *e = find(path);
  return e ? e->key : NULL;
}
int vfs_count(void) { return nents; }
const char *vfs_name(int i) { return ents[i].key; }

/* Begins to read ahead, and again after other packages were chosen: what is
 * there already and still wanted stays, except for loose files, which may have
 * changed. */
void vfs_ahead(void) {
  ahead_wait();
  Ahead *was = ahead;
  const int nwas = nahead;
  ahead = calloc((size_t)nents + 1, sizeof *ahead);
  nahead = 1;
  ahead_told = false;
  if (nwas) {
    ahead[0] = was[0];
    was[0] = (Ahead){0};
  } else if (pak_file)
    ahead[0].path = SDL_strdup(pak_path);
  for (int i = 0; i < nents; i++) {
    const Entry *e = &ents[i];
    if (!e->owner) continue;
    if (!e->zip) {
      ahead[nahead++].path = SDL_strdup(e->real);
      continue;
    }
    int k = 1;
    while (k < nahead && ahead[k].zip != e->zip) k++;
    if (k < nahead) continue;
    for (int j = 1; j < nwas; j++)
      if (was[j].zip == e->zip) {
        ahead[k] = was[j];
        was[j] = (Ahead){0};
      }
    nahead++;
    if (!ahead[k].zip) {
      ahead[k].zip = e->zip;
      ahead[k].path = SDL_strdup(e->zip->path);
    }
  }
  for (int j = 0; j < nwas; j++) ahead_drop(&was[j]);
  free(was);
  reader = SDL_CreateThread(read_ahead, "read ahead", NULL);
  if (!reader) read_ahead(NULL);
}
void vfs_quit(void) {
  ahead_wait();
  for (int i = 0; i < nahead; i++) ahead_drop(&ahead[i]);
  free(ahead);
  ahead = NULL;
  nahead = 0;
}

u8 *vfs_read(const char *path, size_t *size) {
  ahead_tell();
  const Entry *e = find(path);
  size_t n = 0;
  u8 *d = NULL;
  const int was = prof(P_LOADING);
  if (e) prof_loaded(e->key);
  const Ahead *a = e && e->owner && nahead
                       ? ahead_find(e->zip ? e->zip->path : e->real)
                       : NULL;
  const u8 *all = a ? ahead_all(a) : NULL;
  if (all && e->zip && a->size != e->zip->size)
    all = NULL; /* somebody has replaced the file */
  if (all && !e->zip) {
    n = a->size;
    d = SDL_malloc(n + 1);
    if (d) {
      memcpy(d, all, n);
      d[n] = 0;
    }
  } else if (e && e->real)
    d = file_load(e->real, &n);
  else if (e && e->zip) {
    ((Zip *)e->zip)->all = all;
    d = zip_read(e->zip, e->no, &n);
    if (!d) wf_log("warning: %s in a zip file is damaged", e->key);
  } else if (e) {
    n = pak.e[e->no].size;
    d = SDL_malloc(n + 1);
    if (d && pak_load(&pak, e->no, d))
      d[n] = 0;
    else {
      wf_log("warning: %s in FileSystem.pak is damaged", e->key);
      SDL_free(d);
      d = NULL;
    }
  }
  if (size) *size = d ? n : 0;
  prof(was);
  return d;
}
/* For a large file that is needed for a long time: if it was read ahead, it is
 * there already, and a second copy would be a waste. */
const u8 *vfs_lend(const char *path, size_t *size) {
  const Entry *e = find(path);
  Ahead *a =
      e && e->owner && !e->zip && nahead ? (Ahead *)ahead_find(e->real) : NULL;
  const u8 *d = a && !a->lent ? ahead_all(a) : NULL;
  if (!d) return vfs_read(path, size);
  ahead_tell();
  a->lent = true;
  *size = a->size;
  return d;
}
/* if it is not there any more, others have been read ahead meanwhile */
void vfs_return(const u8 *d) {
  for (int i = 1; i < nahead; i++)
    if (d && ahead[i].d == d) {
      ahead[i].lent = false;
      return;
    }
  SDL_free((u8 *)d);
}
