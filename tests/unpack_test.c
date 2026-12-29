/* Packs invented files in the game's own compression and in the one of zip
   files, unpacks them and compares. Then the same with damaged data: whatever
   comes out, nothing may be written outside of the space for it. */
#include "../src/pak.h"
#include "../src/zip.h"
#include "../src/prof.h"

bool prof_on;
/* zip.c counts what it reads; here nobody asks */
int prof_switch(int part) { return part; }
void prof_disk(size_t bytes, bool write) {
  (void)bytes;
  (void)write;
}

static u32 seed = 1;
static u32 any(u32 below) {
  seed = seed * 1103515245u + 12345u;
  u32 hi = seed >> 16;
  seed = seed * 1103515245u + 12345u;
  return (hi << 16 | seed >> 16) % below;
}
static int bad;
static void expect(bool ok, const char *what, int round) {
  if (!ok && bad++ < 10) printf("unpack: %s, round %d\n", what, round);
}

enum { MOST = 40000, GUARD = 64 };
static u8 plain[MOST + GUARD], packed[4 * MOST], out[MOST + 2 * GUARD];
static size_t np, nbits;
static bool top; /* top: bits from the top of 32-bit words */
static void put(
    u32 v,
    u32 n) { /* the highest bit of v first, or the lowest one in a zip file */
  for (u32 i = 0; i < n; i++, nbits++) {
    const u32 bit = v >> (top ? n - 1 - i : i) & 1;
    const size_t at =
        nbits / 32 * 4 + (top ? 3 - nbits % 32 / 8 : nbits % 32 / 8);
    if (!(nbits % 32)) memset(packed + nbits / 8, 0, 4);
    packed[at] |= (u8)(bit << (top ? 7 - nbits % 8 : nbits % 8));
  }
}
static u32 far_back(void) {
  return 1 + any(any(3) ? (np < 300 ? (u32)np : 300) : (u32)np);
}
static void copy(u32 back, u32 len) {
  while (len--) {
    plain[np] = plain[np - back];
    np++;
  }
}
static u8 some_byte(void) { return (u8)(any(3) ? 'a' + any(20) : any(256)); }

/* ---- the game's own ---- */

/* from 2 */
static void number(u32 v) {
  int k = 31;
  while (!(v >> k)) k--;
  while (k--) {
    put(v >> k & 1, 1);
    put(k > 0, 1);
  }
}
static void game_pack(void) {
  u32 low = 8, wide = 8, base = 0, last = 1;
  np = nbits = 0;
  top = true;
  const size_t want = any(8) ? 1 + any(8192) : 1 + any(30000);
  while (np < want) {
    const u32 kind = any(16);
    if (kind < 6) {
      const u8 b = some_byte();
      if (b < base || (wide == 7 && b > base + 127)) continue;
      put(1, 1);
      put(b - base, wide);
      plain[np++] = b;
    } else if (kind < 9 && np) {
      const bool same = any(4) == 0 && last <= np;
      const u32 back = same ? last : far_back(),
                more = same              ? 0
                       : back >= 0x10000 ? 3
                       : back >= 0x37ff  ? 2
                       : back >= 0x27f   ? 1
                       : back <= 0x7f    ? 4
                                         : 0,
                len = 2 + more + any(any(4) ? 20 : 900);
      put(1, 2);
      if (same)
        number(2);
      else {
        number((back >> low) + 3);
        put(back & ((1u << low) - 1), low);
      }
      number(len - more);
      last = back;
      copy(back, len);
    } else if (kind < 11 && np) {
      const u32 back = 1 + any(np < 127 ? (u32)np : 127), len = 2 + any(4);
      put(0, 3);
      put(back, 7);
      put(len - 2, 2);
      last = back;
      copy(back, len);
    } else if (kind == 11) {
      put(1, 3);
      put(1, 4);
      plain[np++] = 0;
    } else if (kind == 12 && np) {
      const u32 back = 1 + any(np < 14 ? (u32)np : 14);
      put(1, 3);
      put(back + 1, 4);
      copy(back, 1);
    } else if (kind == 13 && !any(20)) {
      put(1, 3);
      put(0, 4);
      put(1, 1);
      for (u32 n = 1 + any(2); n; n--) {
        for (int i = 0; i < 256; i++) put(plain[np++] = (u8)any(256), 8);
        put(n > 1, 1);
      }
    } else if (kind == 14) {
      put(1, 3);
      put(0, 5);
      wide = 7 + any(2);
      base = wide == 7 ? any(129) : 0;
      put(wide - 7, 1);
      if (wide == 7) put(base, 8);
    } else if (kind == 15) {
      const u32 k = 1 + any(3);
      low = any(17);
      if (low >> (k + 3)) low &= 7;
      put(0, 10);
      put(k, 2);
      put(low, k + 3);
    }
  }
  put(0, 12); /* the end */
  nbits = (nbits + 31) / 32 * 32;
}

/* ---- zip files ---- */

typedef struct {
  u8 len[288];
  u32 code[288];
} Tree;
static void number_codes(Tree *t, int n) {
  u32 c = 0;
  for (u32 l = 1; l < 16; l++, c <<= 1)
    for (int i = 0; i < n; i++)
      if (t->len[i] == l) t->code[i] = c++;
}
static void tree(Tree *t, int n,
                 u8 most) { /* any tree that has a place for each */
  memset(t, 0, sizeof *t);
  int k = 1;
  if (n > 1)
    while (k < n) {
      const int i = (int)any((u32)k);
      if (t->len[i] == most) continue;
      t->len[k++] = ++t->len[i];
    }
  for (int i = n - 1; i > 0; i--) {
    const int j = (int)any((u32)i + 1);
    const u8 l = t->len[i];
    t->len[i] = t->len[j];
    t->len[j] = l;
  }
  number_codes(t, n);
}
static void symbol(const Tree *t, int i) {
  for (u32 l = t->len[i]; l--;) put(t->code[i] >> l & 1, 1);
}
static void zip_pack(void) {
  static const u16 lb[] = {3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                           15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                           67, 83, 99, 115, 131, 163, 195, 227, 258},
                   le[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const u8 order[] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                             11, 4,  12, 3, 13, 2, 14, 1, 15};
  np = nbits = 0;
  top = false;
  for (int left = 1 + (int)any(4); left--;) {
    const u32 kind = any(3);
    put(!left, 1);
    put(kind, 2);
    const size_t want = np + any(8000);
    if (!kind) {
      while (nbits % 8) put(0, 1);
      const u32 n = any(3000);
      put(n, 16);
      put(~n & 0xffff, 16);
      for (u32 k = n; k--; np++) put(plain[np] = some_byte(), 8);
      continue;
    }
    Tree lit, dist;
    if (kind == 1) {
      for (int i = 0; i < 288; i++)
        lit.len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      number_codes(&lit, 288);
      for (int i = 0; i < 30; i++) dist.len[i] = 5;
      number_codes(&dist, 30);
    } else {
      tree(&lit, 286, 15);
      tree(&dist, 30, 15);
      Tree c;
      tree(&c, 19, 7);
      put(29, 5);
      put(29, 5);
      put(15, 4);
      for (int i = 0; i < 19; i++) put(c.len[order[i]], 3);
      u8 all[316];
      memcpy(all, lit.len, 286);
      memcpy(all + 286, dist.len, 30);
      for (int i = 0; i < 316;) {
        int run = 1;
        while (i + run < 316 && run < 6 && all[i + run] == all[i]) run++;
        symbol(&c, all[i++]);
        if (run >= 4) {
          symbol(&c, 16);
          put((u32)run - 4, 2);
          i += run - 1;
        }
      }
    }
    while (np < want) {
      if (!np || any(3)) {
        const u8 b = some_byte();
        symbol(&lit, b);
        plain[np++] = b;
        continue;
      }
      const u32 l = any(29), len = lb[l] + any(1u << le[l]),
                any_back = far_back(), back = any_back > 32768 ? 1 : any_back;
      if (l == 27 && len == 258) continue;
      u32 k = 0, from = 1, extra = 0;
      while (back >= from + (1u << (extra = k < 2 ? 0 : k / 2 - 1))) {
        from += 1u << extra;
        k++;
      }
      symbol(&lit, 257 + (int)l);
      put(len - lb[l], le[l]);
      symbol(&dist, (int)k);
      put(back - from, extra);
      copy(back, len);
    }
    symbol(&lit, 256);
  }
  nbits = (nbits + 7) / 8 * 8;
}

/* The space for the result begins and ends with bytes that have to stay. */
static bool unpack(bool zip, const u8 *in, size_t n, size_t size, size_t *got) {
  memset(out, 0xa5, GUARD + size + GUARD);
  bool ok = true;
  if (zip) {
    ok = zip_inflate(in, n, out + GUARD, size);
    *got = size;
  } else
    *got = wf_unpack(in, in + n, out + GUARD, size);
  for (int i = 0; i < GUARD; i++)
    if (out[i] != 0xa5 || out[GUARD + size + (size_t)i] != 0xa5)
      expect(false, zip ? "zip: written outside" : "written outside", 0);
  return ok;
}
int main(void) {
  int files = 0, damaged = 0;
  size_t got;
  for (int round = 0; round < 600; round++)
    for (int zip = 0; zip < 2; zip++) {
      if (zip)
        zip_pack();
      else
        game_pack();
      files++;
      const size_t n = nbits / 8, size = np;
      const bool ok = unpack(zip, packed, n, size, &got);
      expect(ok && got == size && !memcmp(out + GUARD, plain, size),
             zip ? "zip: other bytes" : "other bytes", round);
      for (int k = 0; k < 20;
           k++, damaged++) { /* in a space of its own, so that reading too far
                                can be noticed too */
        const size_t cut = k % 3 ? n : any((u32)n + 1);
        u8 *p = malloc(cut + 1);
        memcpy(p, packed, cut);
        for (u32 h = cut ? any(4) : 0; h--;)
          p[any((u32)cut)] ^= (u8)(1u << any(8));
        unpack(zip, p, cut, k % 5 ? size : size / 2, &got);
        free(p);
      }
    }
  printf("unpack: %d files, %d damaged ones, %d problems\n", files, damaged,
         bad);
  return bad > 0;
}
