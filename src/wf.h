/* Shared types and maths. World space: Z up, actors face +Y, angles in turns
 * (1.0 = full circle). */
#ifndef WF_H
#define WF_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;

#define COUNT(a) ((int)(sizeof(a) / sizeof(*(a))))
#define FX(v) ((float)(v) * (1.0f / 4096.0f))
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct {
  float x, y, z;
} v3;
/* Affine matrix: images of the axes, then the translation. Column vectors:
 * world = parent * local. */
typedef struct {
  v3 x, y, z, t;
} m34;

static inline v3 V3(float x, float y, float z) { return (v3){x, y, z}; }
static inline v3 add(v3 a, v3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline v3 sub(v3 a, v3 b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline v3 mul(v3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
static inline v3 mad(v3 a, v3 b, float s) {
  return V3(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s);
}
static inline float dot(v3 a, v3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline v3 cross(v3 a, v3 b) {
  return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x);
}
static inline float len(v3 a) { return sqrtf(dot(a, a)); }
static inline v3 norm(v3 a) {
  float l = len(a);
  return l > 1e-12f ? mul(a, 1 / l) : V3(0, 0, 0);
}
static inline v3 mix(v3 a, v3 b, float t) { return mad(a, sub(b, a), t); }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline float clampf(float v, float lo, float hi) {
  return v < lo ? lo : v > hi ? hi : v;
}
/* On some systems fminf and fmaxf are calls of the C library, because they have
 * to look for NaN */
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline int clampi(int v, int lo, int hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

static inline m34 m_id(void) {
  return (m34){{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
}
static inline v3 m_dir(const m34 *m, v3 v) {
  return add(add(mul(m->x, v.x), mul(m->y, v.y)), mul(m->z, v.z));
}
static inline v3 m_pt(const m34 *m, v3 v) { return add(m_dir(m, v), m->t); }
static inline m34 m_mul(const m34 *a, const m34 *b) {
  return (m34){m_dir(a, b->x), m_dir(a, b->y), m_dir(a, b->z), m_pt(a, b->t)};
}
static inline m34 m_inv(const m34 *m) {
  v3 a = cross(m->y, m->z), b = cross(m->z, m->x), c = cross(m->x, m->y);
  float d = dot(m->x, a);
  d = fabsf(d) > 1e-20f ? 1 / d : 0;
  a = mul(a, d);
  b = mul(b, d);
  c = mul(c, d);
  m34 r = {{a.x, b.x, c.x}, {a.y, b.y, c.y}, {a.z, b.z, c.z}, {0, 0, 0}};
  r.t = mul(m_dir(&r, m->t), -1);
  return r;
}
static inline m34 m_rotz(float turns) {
  float a = turns * (float)(2 * M_PI), c = cosf(a), s = sinf(a);
  return (m34){{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {0, 0, 0}};
}
/* Interpolate a rigid transform between two logic ticks. */
static inline m34 m_lerp_rigid(const m34 *a, const m34 *b, float t) {
  m34 r;
  r.t = mix(a->t, b->t, t);
  r.z = norm(mix(a->z, b->z, t));
  r.y = mix(a->y, b->y, t);
  if (dot(r.z, r.z) < 0.5f || dot(r.y, r.y) < 1e-3f) {
    r.x = b->x;
    r.y = b->y;
    r.z = b->z;
    return r;
  }
  r.y = norm(sub(r.y, mul(r.z, dot(r.y, r.z))));
  r.x = cross(r.y, r.z);
  return r;
}
static inline float wrap_half(float turns) {
  return turns - floorf(turns + 0.5f);
}

/* column major */
typedef struct {
  float m[16];
} m44;
static inline m44 m44_mul(const m44 *a, const m44 *b) {
  m44 r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += a->m[k * 4 + i] * b->m[c * 4 + k];
      r.m[c * 4 + i] = s;
    }
  return r;
}
static inline m44 m44_from(const m34 *m) {
  return (m44){{m->x.x, m->x.y, m->x.z, 0, m->y.x, m->y.y, m->y.z, 0, m->z.x,
                m->z.y, m->z.z, 0, m->t.x, m->t.y, m->t.z, 1}};
}

/* The log goes to stderr, and its last lines are kept for the console */
void wf_log(const char *fmt, ...);
int wf_log_count(void);
const char *wf_log_line(int i);
void wf_log_clear(void); /* 0 is the oldest line that is kept */
void wf_quiet(bool on);
void wf_fatal(const char *fmt, ...);
extern int wf_warnings; /* number of messages that start with "warning" */

u8 *file_load(const char *path,
              size_t *size); /* vfs.c: a file of the system, zero-terminated, or
                                NULL; SDL_free(). The profiler counts it. */

/* vfs.c: case-insensitive access to the game files, loose or in FileSystem.pak;
 * original backslash paths accepted */
const char *vfs_init(const char *root); /* a folder or the archive; returns what
                                           is wrong, or NULL */
u8 *vfs_read(const char *path,
             size_t *size); /* zero-terminated, or NULL; SDL_free() */
const u8 *vfs_lend(const char *path, size_t *size);
void vfs_return(const u8 *d); /* the same without a copy, if it can be done; not
                                 zero-terminated */
bool vfs_mount(
    const char *dir,
    const char *prefix); /* adds the files of one folder under a virtual path */
bool vfs_exists(const char *path);
void vfs_ahead(void); /* reads the archive and the packages in use into memory,
                         in a thread; call it again after mods_start() */
void vfs_quit(void);
int vfs_count(void);
const char *vfs_name(int i); /* lower case, forward slashes */
void vfs_norm(char *out, size_t n,
              const char *path); /* the spelling that vfs_name uses, whether
                                    there is such a file or not */
const char *vfs_key(const char *path); /* the same spelling for a path, or NULL
                                          if there is no such file */
struct Zip;
int vfs_lay(const char *path, const char *real, const struct Zip *zip, int no,
            int owner); /* a file of a package over the others; returns whose
                           file it covers, or -1 */
void vfs_bare(void);    /* takes the packages away again */
u8 *vfs_game(
    int i, const char **name,
    size_t *n); /* file i of the game without packages, or NULL; SDL_free() */
int vfs_owner(const char *path); /* the number of the package that the file
                                    comes from, or 0 */

#endif
