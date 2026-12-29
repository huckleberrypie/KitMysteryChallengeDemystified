#include "pak.h"

/* The game's own compression: bits from the top of 32-bit words that say "a
 * byte", "copy so many from so far back" ... */
/* left: how many bits of "word" are still to come */
typedef struct {
  const u8 *p, *end;
  u64 word;
  u32 left;
  bool bad;
} Bits;
static inline u32 bits(Bits *b, u32 n) { /* up to 32 */
  if (b->left < n) {
    if (b->end - b->p < 4) {
      b->bad = true;
      b->left = 0;
      return 0;
    }
    b->word = b->word << 32 | (b->p[0] | (u32)b->p[1] << 8 |
                               (u32)b->p[2] << 16 | (u32)b->p[3] << 24);
    b->p += 4;
    b->left += 32;
  }
  b->left -= n;
  return (u32)(b->word >> b->left & ((1ull << n) - 1));
}
static u32 number(Bits *b) {
  u32 v = 1;
  do v = v << 1 | bits(b, 1);
  while (bits(b, 1));
  return v;
}
size_t wf_unpack(const u8 *d, const u8 *end, u8 *o, size_t cap) {
  Bits b = {d, end, 0, 0, false};
  size_t n = 0;
  u32 low = 8, base = 0, wide = 8, back = 1;
  while (!b.bad && n < cap) {
    u32 len;
    if (bits(&b, 1)) {
      o[n++] = (u8)(bits(&b, wide) + base);
      continue;
    }
    if (bits(&b, 1)) {
      u32 k = number(&b);
      if (k == 2)
        len = number(&b); /* as far back as the last time */
      else {
        back = ((k - 3) << low) + bits(&b, low);
        len = number(&b);
        len += back >= 0x10000  ? 3
               : back >= 0x37ff ? 2
               : back >= 0x27f  ? 1
               : back <= 0x7f   ? 4
                                : 0;
      }
    } else if (bits(&b, 1)) {
      u32 k = bits(&b, 4);
      if (k == 1)
        o[n++] = 0;
      else if (k) {
        if (k - 1 > n) break;
        o[n] = o[n - (k - 1)];
        n++;
      } else if (bits(&b, 1))
        do
          for (int i = 0; i < 256 && n < cap; i++) o[n++] = (u8)bits(&b, 8);
        while (bits(&b, 1) && n < cap);
      else {
        wide = 7 + bits(&b, 1);
        base = wide == 7 ? bits(&b, 8) : 0;
      }
      continue;
    } else {
      u32 k = bits(&b, 7);
      if (!k) {
        k = bits(&b, 2);
        if (!k) break;
        low = bits(&b, k + 3);
        if (low > 24) break;
        continue;
      }
      back = k;
      len = bits(&b, 2) + 2;
    }
    if (!back || back > n) break;
    if (len > cap - n) len = (u32)(cap - n);
    u8 *to = o + n;
    const u8 *from = to - back;
    n += len;
    while (len--) *to++ = *from++; /* may overlap */
  }
  return n;
}

/* ---- the archive ---- */

static u32 le32(const u8 *p) {
  return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

bool pak_open(Pak *p, PakRead read, void *from, u64 size) {
  u8 h[16];
  *p = (Pak){read, from, size, NULL, 0};
  if (size < 4 || !read(from, 0, h, 4)) return false;
  u32 n = le32(h);
  if (!n || n > (size - 4) / 16) return false;
  u8 *t = malloc((size_t)n * 16);
  p->e = malloc((size_t)n * sizeof *p->e);
  bool ok = t && p->e && read(from, 4, t, (size_t)n * 16);
  for (u32 i = 0; i < n && ok; i++) {
    PakEntry e = {le32(t + i * 16), le32(t + i * 16 + 4), le32(t + i * 16 + 8),
                  le32(t + i * 16 + 12)};
    p->e[i] = e;
    ok = e.at >= 4 + 16 * (u64)n && e.at <= size &&
         e.parts <= (size - e.at) / 4 && e.size < 1u << 28;
    if (ok && e.parts)
      ok = read(from, e.at + 4 * ((u64)e.parts - 1), h, 4) &&
           le32(h) <= size; /* the end of its last part */
  }
  free(t);
  if (!ok) {
    pak_close(p);
    return false;
  }
  p->n = (int)n;
  return true;
}
void pak_close(Pak *p) {
  free(p->e);
  *p = (Pak){0};
}

/* A file is stored in parts of up to 8 KB, each packed for itself. Their ends
 * come first, then the parts. */
bool pak_load(const Pak *p, int i, u8 *out) {
  const PakEntry *e = &p->e[i];
  if (!e->parts) return !e->size;
  size_t nt = (size_t)e->parts * 4, done = 0;
  u8 *ends = malloc(nt), *d = NULL;
  u64 start = (u64)e->at + nt, stop, at = 0;
  bool ok = ends && p->read(p->from, e->at, ends, nt) &&
            (stop = le32(ends + nt - 4)) >= start && stop <= p->size &&
            (d = malloc((size_t)(stop - start) + 1)) &&
            p->read(p->from, start, d, (size_t)(stop - start));
  for (u32 k = 0; k < e->parts && ok; k++) {
    u64 end = le32(ends + k * 4);
    if (end < start + at + 8 || end > stop) {
      ok = false;
      break;
    }
    end -= start;
    u32 packed = le32(d + at), size = le32(d + at + 4);
    const u8 *s = d + at + 8;
    if (size > e->size - done || packed > 1)
      ok = false;
    else if (packed)
      ok = wf_unpack(s, d + end, out + done, size) == size;
    else if ((ok = end - at - 8 >= size))
      memcpy(out + done, s, size);
    done += size;
    at = end;
  }
  free(ends);
  free(d);
  return ok && done == e->size;
}

/* ---- names ---- */

u32 pak_crc(const char *s) {
  u32 c = ~0u;
  for (; *s; s++) {
    u8 b = *s == '/' ? '\\' : *s >= 'A' && *s <= 'Z' ? (u8)(*s + 32) : (u8)*s;
    c ^= b;
    for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
  }
  return ~c;
}
typedef struct {
  u32 crc;
  const char *name;
} Name;
static Name *names;
static int nnames;
static int by_crc(const void *a, const void *b) {
  u32 x = ((const Name *)a)->crc, y = ((const Name *)b)->crc;
  return (x > y) - (x < y);
}
void pak_learn(char *s) {
  int lines = 1;
  for (const char *c = s; *c; c++) lines += *c == '\n';
  Name *m = realloc(names, (size_t)(nnames + lines) * sizeof *m);
  if (!m) return;
  names = m;
  while (*s) {
    size_t l = strcspn(s, "\r\n");
    bool last = !s[l];
    s[l] = 0;
    if (l) names[nnames++] = (Name){pak_crc(s), s};
    if (last) break;
    s += l + 1;
  }
  qsort(names, (size_t)nnames, sizeof *names, by_crc);
}
const char *pak_name(u32 crc) {
  static char list[] = {
#embed "pak_names.txt"
      , 0};
  static bool known;
  if (!known) {
    known = true;
    pak_learn(list);
  }
  Name k = {crc, NULL},
       *m =
           nnames ? bsearch(&k, names, (size_t)nnames, sizeof k, by_crc) : NULL;
  return m ? m->name : NULL;
}