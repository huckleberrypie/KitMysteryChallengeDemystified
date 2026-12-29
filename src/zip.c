/* See zip.h. The format: PKWARE's APPNOTE, as far as common programs use it
 * (stored and deflated files), and RFC 1951. */
#include "zip.h"
#include "prof.h"
#include <SDL3/SDL.h>

enum { FILE_MAX = 64 << 20, FILES = 10000 };
static const u64 ALL_MAX = 512ull << 20;

/* ---- deflate ---- */

typedef struct {
  const u8 *in;
  size_t n, at;
  u32 bits;
  int have;
  u8 *out;
  size_t size, done;
  bool bad;
} Flate;
typedef struct {
  u16 count[16], sym[288];
} Codes;

static u32 take(Flate *s, int k) {
  while (s->have < k) {
    if (s->at == s->n) {
      s->bad = true;
      return 0;
    }
    s->bits |= (u32)s->in[s->at++] << s->have;
    s->have += 8;
  }
  u32 v = s->bits & ((1u << k) - 1);
  s->bits >>= k;
  s->have -= k;
  return v;
}
static bool codes(Codes *c, const u8 *len,
                  int n) { /* false: more codes than there can be */
  u16 at[16] = {0};
  int room = 1;
  memset(c, 0, sizeof *c);
  for (int i = 0; i < n; i++) c->count[len[i]]++;
  c->count[0] = 0;
  for (int l = 1; l < 16; l++)
    if ((room = room * 2 - c->count[l]) < 0) return false;
  for (int l = 1; l < 15; l++) at[l + 1] = (u16)(at[l] + c->count[l]);
  for (int i = 0; i < n; i++)
    if (len[i]) c->sym[at[len[i]]++] = (u16)i;
  return true;
}
static int symbol(Flate *s, const Codes *c) {
  /* no code is longer */
  while (s->have < 15 && s->at < s->n) {
    s->bits |= (u32)s->in[s->at++] << s->have;
    s->have += 8;
  }
  int code = 0, first = 0, at = 0;
  u32 b = s->bits;
  for (int l = 1; l < 16 && l <= s->have; l++, b >>= 1) {
    code |= (int)(b & 1);
    int k = c->count[l];
    if (code - k < first) {
      s->bits >>= l;
      s->have -= l;
      return c->sym[at + code - first];
    }
    at += k;
    first = (first + k) << 1;
    code <<= 1;
  }
  s->bad = true;
  return 0;
}
static void block(Flate *s, const Codes *lit, const Codes *dist) {
  static const u16 lb[] = {3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                           15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                           67, 83, 99, 115, 131, 163, 195, 227, 258},
                   le[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0},
                   db[] = {1,    2,    3,    4,     5,     7,    9,    13,
                           17,   25,   33,   49,    65,    97,   129,  193,
                           257,  385,  513,  769,   1025,  1537, 2049, 3073,
                           4097, 6145, 8193, 12289, 16385, 24577},
                   de[] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                           6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  while (!s->bad) {
    int c = symbol(s, lit);
    if (s->bad || c == 256) return;
    if (c < 256) {
      if (s->done == s->size)
        s->bad = true;
      else
        s->out[s->done++] = (u8)c;
      continue;
    }
    if ((c -= 257) >= COUNT(lb)) {
      s->bad = true;
      return;
    }
    size_t l = lb[c] + take(s, le[c]);
    c = symbol(s, dist);
    if (s->bad || c >= COUNT(db)) {
      s->bad = true;
      return;
    }
    size_t d = db[c] + take(s, de[c]);
    if (s->bad || d > s->done || l > s->size - s->done) {
      s->bad = true;
      return;
    }
    for (; l; l--, s->done++) s->out[s->done] = s->out[s->done - d];
  }
}
static void tables(Flate *s, Codes *lit, Codes *dist) {
  static const u8 order[] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                             11, 4,  12, 3, 13, 2, 14, 1, 15};
  u8 len[320] = {0};
  int nl = (int)take(s, 5) + 257, nd = (int)take(s, 5) + 1,
      nc = (int)take(s, 4) + 4;
  if (nl > 286 || nd > 30) {
    s->bad = true;
    return;
  }
  for (int i = 0; i < nc; i++) len[order[i]] = (u8)take(s, 3);
  Codes c;
  if (!codes(&c, len, 19)) {
    s->bad = true;
    return;
  }
  memset(len, 0, sizeof len);
  for (int i = 0; i < nl + nd && !s->bad;) {
    int v = symbol(s, &c), k = 1, w = v;
    if (v == 16) {
      if (!i) {
        s->bad = true;
        return;
      }
      w = len[i - 1];
      k = 3 + (int)take(s, 2);
    } else if (v == 17) {
      w = 0;
      k = 3 + (int)take(s, 3);
    } else if (v == 18) {
      w = 0;
      k = 11 + (int)take(s, 7);
    }
    if (i + k > nl + nd) {
      s->bad = true;
      return;
    }
    while (k--) len[i++] = (u8)w;
  }
  if (!s->bad &&
      (!len[256] || !codes(lit, len, nl) || !codes(dist, len + nl, nd)))
    s->bad = true;
}
bool zip_inflate(const u8 *in, size_t n, u8 *out, size_t size) {
  Flate s = {.in = in, .n = n, .out = out, .size = size};
  for (bool last = false; !last && !s.bad;) {
    last = take(&s, 1);
    u32 kind = take(&s, 2);
    Codes lit, dist;
    if (kind == 0) {
      s.at -= (size_t)s.have / 8;
      s.bits = 0;
      s.have = 0;
      if (s.n - s.at < 4) return false;
      size_t l = in[s.at] | (size_t)in[s.at + 1] << 8,
             not = in[s.at + 2] | (size_t)in[s.at + 3] << 8;
      s.at += 4;
      if (l != (~not & 0xffff) || l > s.n - s.at || l > s.size - s.done)
        return false;
      memcpy(out + s.done, in + s.at, l);
      s.at += l;
      s.done += l;
    } else if (kind == 1) {
      u8 len[318];
      for (int i = 0; i < 318; i++)
        len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : i < 288 ? 8 : 5;
      codes(&lit, len, 288);
      codes(&dist, len + 288, 30);
      block(&s, &lit, &dist);
    } else if (kind == 2) {
      tables(&s, &lit, &dist);
      if (!s.bad) block(&s, &lit, &dist);
    } else
      return false;
  }
  return !s.bad && s.done == size;
}

u32 crc32_of(const u8 *d, size_t n) {
  static u32 t[256];
  if (!t[1])
    for (u32 i = 0; i < 256; i++) {
      u32 c = i;
      for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ c >> 1 : c >> 1;
      t[i] = c;
    }
  u32 c = ~0u;
  while (n--) c = t[(c ^ *d++) & 255] ^ c >> 8;
  return ~c;
}

/* ---- the archive ---- */

static u32 le16(const u8 *p) { return p[0] | (u32)p[1] << 8; }
static u32 le32(const u8 *p) { return le16(p) | le16(p + 2) << 16; }
static bool read_at(const Zip *z, u64 at, void *to, size_t n) {
  if (at > z->size || n > z->size - at) return false;
  if (z->all) {
    memcpy(to, z->all + at, n);
    return true;
  }
  if (SDL_SeekIO(z->io, (Sint64)at, SDL_IO_SEEK_SET) < 0) return false;
  const int was = prof(P_DISK);
  prof_disk(n, false);
  bool ok = true;
  for (size_t k; ok && n; n -= k, to = (u8 *)to + k)
    ok = (k = SDL_ReadIO(z->io, to, n)) > 0;
  prof(was);
  return ok;
}
bool path_ok(const char *s) {
  if (!*s || *s == '/' || strlen(s) > 200) return false;
  for (const char *p = s; *p;) {
    size_t l = strcspn(p, "/");
    if (!l || (l == 1 && *p == '.') || (l == 2 && p[0] == '.' && p[1] == '.'))
      return false;
    for (size_t i = 0; i < l; i++)
      if ((u8)p[i] < 32 || p[i] == ':' || p[i] == '\\' || p[i] == 127)
        return false;
    p += l;
    if (*p == '/' && !*++p) return true; /* a folder */
  }
  return true;
}
Zip *zip_open(const char *path, char *err, size_t errlen) {
#define FAIL(...)                       \
  do {                                  \
    snprintf(err, errlen, __VA_ARGS__); \
    SDL_free(cd);                       \
    SDL_free(end);                      \
    zip_close(z);                       \
    return NULL;                        \
  } while (0)
  Zip *z = calloc(1, sizeof *z);
  u8 *cd = NULL, *end = NULL;
  z->path = SDL_strdup(path);
  z->io = SDL_IOFromFile(path, "rb");
  if (!z->io) FAIL("The file cannot be read.");
  Sint64 size = SDL_GetIOSize(z->io);
  z->size = size > 0 ? (u64)size : 0;
  size_t tail = z->size < 65557 ? (size_t)z->size : 65557;
  end = SDL_malloc(tail + 1);
  if (tail < 22 || !read_at(z, z->size - tail, end, tail))
    FAIL("This is not a zip file.");
  long e = (long)tail - 22;
  while (e >= 0 && !(le32(end + e) == 0x06054b50 &&
                     (size_t)e + 22 + le16(end + e + 20) == tail))
    e--;
  if (e < 0) FAIL("This is not a zip file, or it is damaged.");
  const u32 n = le16(end + e + 10), len = le32(end + e + 12),
            at = le32(end + e + 16);
  if (n > FILES || at == 0xffffffff) FAIL("The zip file holds too many files.");
  if (le16(end + e + 4) || (u64)at + len > z->size - tail + (u64)e)
    FAIL("The zip file is damaged.");
  cd = SDL_malloc((size_t)len + 1);
  if (!cd || !read_at(z, at, cd, len)) FAIL("The zip file is damaged.");
  z->f = calloc(n + 1, sizeof *z->f);
  u64 all = 0;
  const u8 *p = cd, *stop = cd + len;
  for (u32 i = 0; i < n; i++) {
    if (stop - p < 46 || le32(p) != 0x02014b50)
      FAIL("The zip file is damaged.");
    const u32 nl = le16(p + 28), more = le16(p + 30) + le16(p + 32),
              host = p[5], mode = le32(p + 38) >> 16;
    if ((size_t)(stop - p) < 46 + (size_t)nl + more)
      FAIL("The zip file is damaged.");
    char name[256];
    snprintf(name, sizeof name, "%.*s", (int)nl, (const char *)p + 46);
    for (char *c = name; *c; c++)
      if (*c == '\\') *c = '/'; /* older versions of Windows write them */
    if (nl > 200 || strlen(name) != nl || !path_ok(name))
      FAIL("The zip file holds a path that is not allowed: %.80s", name);
    if ((host == 3 || host == 19) && (mode & 0170000) == 0120000)
      FAIL("The zip file holds a link, which is not allowed: %.80s", name);
    ZipFile *f = &z->f[z->n];
    *f = (ZipFile){.crc = le32(p + 16),
                   .packed = le32(p + 20),
                   .size = le32(p + 24),
                   .at = le32(p + 42),
                   .deflated = le16(p + 10) == 8};
    const bool folder = name[nl - 1] == '/', locked = le16(p + 8) & 1,
               known = f->deflated || !le16(p + 10);
    p += 46 + nl + more;
    if (folder) continue;
    if (locked) FAIL("The zip file has a password.");
    if (!known)
      FAIL(
          "%.80s is packed in a way that is not supported. Use the normal compression of zip files.",
          name);
    if (f->size > FILE_MAX || (all += f->size) > ALL_MAX)
      FAIL(
          "The zip file is too large: at most %d MB for one file and %d MB together.",
          FILE_MAX >> 20, (int)(ALL_MAX >> 20));
    f->name = SDL_strdup(name);
    z->n++;
  }
  SDL_free(cd);
  SDL_free(end);
  return z;
#undef FAIL
}
u8 *zip_read(const Zip *z, int i, size_t *size) {
  const ZipFile *f = &z->f[i];
  u8 h[30], *in = NULL, *out = NULL;
  if (size) *size = 0;
  if (!read_at(z, f->at, h, sizeof h) || le32(h) != 0x04034b50) return NULL;
  const u64 at = (u64)f->at + 30 + le16(h + 26) + le16(h + 28);
  if (at > z->size || f->packed > z->size - at) return NULL;
  in = SDL_malloc((size_t)f->packed + 1);
  out = SDL_malloc((size_t)f->size + 1);
  bool ok = in && out && read_at(z, at, in, f->packed);
  if (ok && f->deflated)
    ok = zip_inflate(in, f->packed, out, f->size);
  else if (ok && (ok = f->packed == f->size))
    memcpy(out, in, f->size);
  SDL_free(in);
  if (!ok || crc32_of(out, f->size) != f->crc) {
    SDL_free(out);
    return NULL;
  }
  out[f->size] = 0;
  if (size) *size = f->size;
  return out;
}
void zip_close(Zip *z) {
  if (!z) return;
  for (int i = 0; i < z->n; i++) SDL_free(z->f[i].name);
  free(z->f);
  if (z->io) SDL_CloseIO(z->io);
  SDL_free(z->path);
  free(z);
}
