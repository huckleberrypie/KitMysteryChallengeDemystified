/* The part of OpenGL that src/gfx.c uses, for the PS Vita.

   The Vita has no shader compiler of its own. Sony's is a separate file,
   libshacccg.suprx, which players have to get out of their console first.
   Places and the interface do without it: they are drawn with three shaders
   that are compiled already (../shaders), and those can only move a corner by a
   matrix and multiply a texture by a colour. What the shaders of gfx.c do
   beyond that happens here: the light is worked out for each corner by the
   processor, and a tint or a blur is drawn in several passes. Everything else
   goes on to vitaGL as it is. People and animals are too much work for the
   processor: every point moves with several bones and needs its light anew in
   each frame. For them there is a fourth shader, see compile.c. If the console
   has no compiler, gfx.c is told so and brings their points like those of a
   place.

   FXAA is not here. start.c switches anti-aliasing off, and the options do not
   offer it. */
#include "gfx.h"
#include "vita.h"
#include <vitaGL.h>
#include <arm_neon.h>

#define SHADER(name, file) \
  static const u8 name[] __attribute__((aligned(16))) = {
/* clang-format off */
SHADER(MOVE, "textured_v")
#embed "../shaders/textured_v.gxp"
};
SHADER(PAINT, "textured_none_f") /* texture x colour */
#embed "../shaders/textured_none_f.gxp"
};
SHADER(CUT_OUT, "textured_alpha_none_f") /* the same, but it leaves out what is less than half opaque */
#embed "../shaders/textured_alpha_none_f.gxp"
};
/* clang-format on */

/* from "bones" on only for skins; has: which bones it got last */
typedef struct {
  GLuint id;
  GLint matrix, bones, light, dif, amb;
  u32 has;
} Program;
static Program paint, cut_out, skin_paint, skin_cut_out;
/* what a corner consists of, in the order of the shader. Those of a skin come
 * after these, so both can stay where they are. */
enum { POS, COL, TEX, SKIN_AT };
static const char *const CORNER[] = {"in_pos", "in_col", "in_tex"},
                         *const SKIN_CORNER[] = {
                             "in_at0", "in_at1", "in_at2", "in_at3",  "in_n0",
                             "in_n1",  "in_n2",  "in_n3",  "in_bone", "in_tex"};

static Program link_program(const void *vertex, int nv, const u8 *fragment,
                            int nf, int first, const char *const *part,
                            int parts) {
  const GLuint v = glCreateShader(GL_VERTEX_SHADER),
               f = glCreateShader(GL_FRAGMENT_SHADER);
  Program p = {glCreateProgram()};
  vglShaderGxpBinary(1, &v, vertex, nv);
  vglShaderGxpBinary(1, &f, fragment, nf);
  glAttachShader(p.id, v);
  glAttachShader(p.id, f);
  for (int i = 0; i < parts; i++)
    glBindAttribLocation(p.id, (GLuint)(first + i), part[i]);
  glLinkProgram(p.id);
#define U(name, in) p.name = glGetUniformLocation(p.id, in)
  U(matrix, "mvp_matrix");
  if (part == SKIN_CORNER) {
    U(bones, "bones");
    U(light, "light");
    U(dif, "dif");
    U(amb, "amb");
  }
#undef U
  return p;
}
static const char *no_skins; /* why not */
static void make_skins(void) {
  int n;
  void *gxp = skin_shader(&n, &no_skins);
  if (!gxp) return;
  static const char *const VALUES[] = {"mvp_matrix", "bones", "light", "dif",
                                       "amb"};
  bool all = true;
  for (int i = 0; i < COUNT(SKIN_CORNER); i++)
    all &= sceGxmProgramFindParameterByName(gxp, SKIN_CORNER[i]) != NULL;
  for (int i = 0; i < COUNT(VALUES); i++)
    all &= sceGxmProgramFindParameterByName(gxp, VALUES[i]) != NULL;
  if (all) {
    skin_paint = link_program(gxp, n, PAINT, sizeof PAINT, SKIN_AT, SKIN_CORNER,
                              COUNT(SKIN_CORNER));
    skin_cut_out = link_program(gxp, n, CUT_OUT, sizeof CUT_OUT, SKIN_AT,
                                SKIN_CORNER, COUNT(SKIN_CORNER));
  } else
    no_skins = "the compiled shader lacks a part";
  free(gxp);
}

/* ---- the programs of gfx.c and their values ---- */

/* gfx.c hands over GLSL. Here it only shows which program is meant: each of
 * these names is in one of the sources. */
typedef enum { UNKNOWN, SCENE, FLAT, BLUR, SKIN } Kind;
static const struct {
  const char *name;
  Kind kind;
} MARKS[] = {
    {"uOver", SCENE}, {"uAtlas", FLAT}, {"uSigma", BLUR}, {"uBones", SKIN}};
static Kind shader_kind[32], program_kind[16], in_use;
static GLuint nshader, nprogram;

static GLuint create_shader(GLenum type) {
  (void)type;
  return nshader + 1 < COUNT(shader_kind) ? ++nshader : 0;
}
static void shader_source(GLuint s, GLsizei n, const GLchar *const *src,
                          const GLint *len) {
  (void)n;
  (void)len;
  for (int i = 0; i < COUNT(MARKS); i++)
    if (strstr(*src, MARKS[i].name)) shader_kind[s] = MARKS[i].kind;
}
static void compile_shader(GLuint s) {
  if (shader_kind[s] == SKIN) make_skins();
}
static GLuint create_program(void) {
  return nprogram + 1 < COUNT(program_kind) ? ++nprogram : 0;
}
static void attach_shader(GLuint p, GLuint s) {
  if (shader_kind[s] && program_kind[p] != SKIN)
    program_kind[p] = shader_kind[s];
}
static void link_nothing(GLuint p) { (void)p; }
static void it_worked(GLuint o, GLenum what, GLint *v) {
  (void)o;
  (void)what;
  *v = 1;
}
static void compiled(GLuint s, GLenum what, GLint *v) {
  (void)what;
  *v = shader_kind[s] != SKIN || skin_paint.id;
}
static void compile_log(GLuint s, GLsizei cap, GLsizei *n, GLchar *log) {
  (void)s;
  if (n) *n = 0;
  snprintf(log, (size_t)cap, "%s", no_skins ? no_skins : "");
}
static void no_log(GLuint o, GLsizei cap, GLsizei *n, GLchar *log) {
  (void)o;
  if (n) *n = 0;
  if (cap) *log = 0;
}
static void bind_attribute(GLuint p, GLuint i, const GLchar *name) {
  (void)p;
  (void)i;
  (void)name;
}
static void use_program(GLuint p) { in_use = program_kind[p]; }

/* clang-format off */
#define VALUES(X) \
  X(uVP) X(uW) X(uL) X(uDif) X(uAmb) \
  X(uMode) X(uOver) X(uCut) X(uAlpha) X(uScreen) \
  X(uStep) X(uSigma) X(uBones)
/* clang-format on */
#define X(name) name,
enum { VALUES(X) NVALUES };
#undef X
static float value[NVALUES][16]; /* one set for all programs, because gfx.c sets
                                    the size of the screen again for each */
static GLint value_place(GLuint p, const GLchar *name) {
  (void)p;
#define X(n) \
  if (!strcmp(name, #n)) return n;
  VALUES(X)
#undef X
  return -1;
}
static void set(GLint i, int n, const float *v) {
  if (i >= 0) memcpy(value[i], v, sizeof *v * (size_t)n);
}
static void set_1i(GLint i, GLint a) { set(i, 1, (float[]){(float)a}); }
static void set_1f(GLint i, GLfloat a) { set(i, 1, (float[]){a}); }
static void set_2f(GLint i, GLfloat a, GLfloat b) {
  set(i, 2, (float[]){a, b});
}
static void set_3f(GLint i, GLfloat a, GLfloat b, GLfloat c) {
  set(i, 3, (float[]){a, b, c});
}
static void set_4f(GLint i, GLfloat a, GLfloat b, GLfloat c, GLfloat d) {
  set(i, 4, (float[]){a, b, c, d});
}
static const float *bones;
static int nrows;
static u32
    which_bones; /* gfx.c leaves them alone until it has drawn everything */
static void set_4fv(GLint i, GLsizei n, const GLfloat *v) {
  (void)i;
  bones = v;
  nrows = n;
  which_bones++;
}
static void set_matrix(GLint i, GLsizei n, GLboolean turned, const GLfloat *m) {
  (void)n;
  (void)turned;
  set(i, 16, m);
}

/* ---- corners ---- */

/* A buffer that stays (a model) goes to the graphics chip once, with the
   colours that its corners bring. Most of a place is drawn like that, without
   any work for the processor. What the light needs stays here: the normals, the
   same colours again, and room for those that come out. A buffer for one frame
   is only remembered. gfx.c leaves the data alone until it has drawn it. An
   index list, which people and animals have, always stays, and the chip reads
   it from there. So do SkinVerts: gfx.c sends them to a place of their own. */
typedef struct {
  float x, y, z, u, v;
} Place;
typedef struct {
  Place p;
  u8 c[4];
} Corner;
/* own and lit are in the same block as normal */
typedef struct {
  GLuint gl;
  s16 (*normal)[4];
  u8 (*own)[4], (*lit)[4];
  const void *data;
  bool used;
} Buf;
enum { COPY_WRITE_BUFFER = 0x8f37 }; /* vitaGL does not know it */
static Buf *bufs;
static int nbuf;
static Buf *bound;
static GLuint bound_index;
static const void *streams,
    *skin_streams; /* where the chip gets its corners at the moment, see
                      attributes(), and those of skins */

static void gen_buffers(GLsizei n, GLuint *id) {
  streams = skin_streams = NULL;
  while (n--) {
    int i = 0;
    while (i < nbuf && bufs[i].used) i++;
    if (i == nbuf) {
      const ptrdiff_t at = bound ? bound - bufs : -1;
      bufs = realloc(bufs, sizeof *bufs * (size_t)++nbuf);
      if (at >= 0) bound = bufs + at;
    }
    bufs[i] = (Buf){.used = true};
    *id++ = (GLuint)i + 1;
  }
}
static void delete_buffers(GLsizei n, const GLuint *id) {
  streams = skin_streams = NULL;
  for (; n--; id++)
    if (*id) {
      Buf *b = &bufs[*id - 1];
      if (b->gl) glDeleteBuffers(1, &b->gl);
      free(b->normal);
      *b = (Buf){0};
      if (bound == b) bound = NULL;
    }
}
static void bind_buffer(GLenum target, GLuint id) {
  if (target == GL_ELEMENT_ARRAY_BUFFER)
    bound_index = id;
  else
    bound = id ? &bufs[id - 1] : NULL;
}
static void buffer_data(GLenum target, GLsizeiptr size, const void *data,
                        GLenum usage) {
  if (target == COPY_WRITE_BUFFER) {
    if (!bound->gl) glGenBuffers(1, &bound->gl);
    glBindBuffer(GL_ARRAY_BUFFER, bound->gl);
    glBufferData(GL_ARRAY_BUFFER, size, data, usage);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return;
  }
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    GLuint *gl = &bufs[bound_index - 1].gl;
    if (!*gl) glGenBuffers(1, gl);
    glBindBuffer(target, *gl);
    glBufferData(target, size, data, usage);
    return;
  }
  if (usage != GL_STATIC_DRAW) {
    bound->data = data;
    return;
  }
  const Vert *v = data;
  const int n = (int)((size_t)size / sizeof *v), room = n + 8;
  Corner *p = malloc(
      sizeof *p * (size_t)(n + 1)); /* + 8: light_static() works on 8 at once */
  free(bound->normal);
  bound->normal = calloc((size_t)room, 16);
  bound->own = (u8(*)[4])(bound->normal + room);
  bound->lit = bound->own + room;
  streams = NULL;
  for (int i = 0; i < n; i++) {
    p[i] = (Corner){{v[i].p.x, v[i].p.y, v[i].p.z, v[i].u, v[i].v}};
    memcpy(p[i].c, v[i].c, 4);
    memcpy(bound->own[i], v[i].c, 4);
    s16 *to = bound->normal[i];
    to[0] = (s16)(clampf(v[i].n.x, -1, 1) * 32767);
    to[1] = (s16)(clampf(v[i].n.y, -1, 1) * 32767);
    to[2] = (s16)(clampf(v[i].n.z, -1, 1) * 32767);
  }
  if (!bound->gl) glGenBuffers(1, &bound->gl);
  glBindBuffer(GL_ARRAY_BUFFER, bound->gl);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof *p * (size_t)n), p,
               GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  free(p);
}
/* How gfx.c arranges its corners is known: Vert for a scene, FlatCorner for
 * everything flat. */
static void attribute_place(GLuint i, GLint n, GLenum type, GLboolean whole,
                            GLsizei stride, const void *at) {
  (void)i;
  (void)n;
  (void)type;
  (void)whole;
  (void)stride;
  (void)at;
}
static void attribute_switch(GLuint i) { (void)i; }
/* V2 of gfx.c */
typedef struct {
  float x, y, u, v;
  u8 c[4];
} FlatCorner;

/* ---- textures ---- */

/* texels that are less than half opaque; texels that are not there at all */
enum { HOLES = 1, CLEAR = 2 };
static u8 looks[16384];
static GLuint texture, white;
#define LOOK(t) looks[(t) & (COUNT(looks) - 1)]
/* The chip draws only into pictures whose width is a multiple of 8. gfx.c may
   ask for another one for the blur, so that is rounded up, and what is drawn is
   stretched along with it. */
#define EIGHTS(w) (((w) + 7) & ~7)
static bool into_picture;
static void bind_framebuffer(GLenum target, GLuint id) {
  into_picture = id != 0;
  glBindFramebuffer(target, id);
}
static void viewport(GLint x, GLint y, GLsizei w, GLsizei h) {
  glViewport(x, y, into_picture ? EIGHTS(w) : w, h);
}
static void renderbuffer_storage(GLenum target, GLenum format, GLsizei w,
                                 GLsizei h) {
  glRenderbufferStorage(target, format, EIGHTS(w), h);
}

static void bind_texture(GLenum target, GLuint t) {
  texture = t;
  glBindTexture(target, t);
}
/* The smaller versions of two kinds of textures are made here:
   Holes: the shader for them leaves out what is less than 50 % opaque, and
   gfx.c wants 40 %. For a texture that is either there or not, this matters
   only in its smaller versions, where a thin wire becomes a mean of both. Those
   are made 1.25 times as opaque, which comes to the same. A width of 8 n + 1:
   vitaGL takes the rows for shorter than they are, and its smaller version is
   slanted. The chip mixes a little of that in even when the texture is shown in
   its own size. */
static u8 *wire;
static int wire_w, wire_h;
static bool wire_holes;
static void generate_mipmap(GLenum target) {
  glGenerateMipmap(target);
  u8 *p = wire;
  wire = NULL;
  if (!p) return;
  sceGxmTransferFinish(); /* vitaGL only gives the order for its smaller
                             versions. Without waiting they would come later and
                             replace these. */
  u8 *out = malloc((size_t)wire_w * (size_t)wire_h);
  for (int level = 1, w = wire_w, h = wire_h; w > 1 && h > 1; level++) {
    const int row = w * 4;
    w /= 2;
    h /= 2;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        for (int c = 0; c < 4; c++) {
          const u8 *from = p + y * 2 * row + x * 8 + c;
          const int at = (y * w + x) * 4 + c,
                    mean =
                        (from[0] + from[4] + from[row] + from[row + 4] + 2) / 4;
          p[at] = (u8)mean;
          out[at] =
              (u8)(c == 3 && wire_holes ? clampi(mean * 5 / 4, 0, 255) : mean);
        }
    glTexSubImage2D(target, level, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out);
  }
  free(out);
  free(p);
}
static int letters_w;
static void tex_image(GLenum target, GLint level, GLint kept_as, GLsizei w,
                      GLsizei h, GLint border, GLenum format, GLenum type,
                      const void *data) {
  (void)kept_as;
  /* the letters: white, and as opaque as the byte says */
  if (format == GL_RED) {
    glTexImage2D(target, level, GL_ALPHA, w, h, border, GL_ALPHA, type, data);
    letters_w = EIGHTS(w);
    return;
  }
  if (!data) w = EIGHTS(w);
  const size_t size = (size_t)w * (size_t)h * 4;
  u8 look = 0;
  bool halves = false; /* halves: something is partly transparent */
  if (data)
    for (const u8 *a = (const u8 *)data + 3, *end = a + size; a < end; a += 4) {
      if (*a < 128) look |= *a < 3 ? HOLES | CLEAR : HOLES;
      if (*a > 2 && *a < 253) halves = true;
    }
  free(wire);
  wire = NULL;
  wire_holes = look & HOLES && !halves;
  if (data && (wire_holes || (w & 7) == 1)) {
    wire = memcpy(malloc(size), data, size);
    wire_w = w;
    wire_h = h;
  }
  LOOK(texture) = look;
  glTexImage2D(target, level, GL_RGBA, w, h, border, GL_RGBA, type, data);
}
/* A new letter. vitaGL would make a copy of the whole texture first, because
   the chip may still be reading it, and that takes 60 ms: the processor reads
   the memory of the chip very slowly. But nothing has been drawn yet from the
   place of a new letter, so it can be written right there. */
static void tex_part(GLenum target, GLint level, GLint x, GLint y, GLsizei w,
                     GLsizei h, GLenum format, GLenum type, const void *data) {
  u8 *to = format == GL_RED ? vglGetTexDataPointer(target) : NULL;
  if (!to) {
    glTexSubImage2D(target, level, x, y, w, h,
                    format == GL_RED ? GL_ALPHA : format, type, data);
    return;
  }
  for (int i = 0; i < h; i++)
    memcpy(to + (y + i) * letters_w + x, (const u8 *)data + i * w, (size_t)w);
}

/* ---- drawing ---- */

static bool depth_kept = true;
static void depth_mask(GLboolean on) {
  depth_kept = on;
  glDepthMask(on);
}

static Corner *corners;
static int ncorner;
static Corner *room(int n) {
  if (n > ncorner) {
    ncorner = n + n / 2;
    corners = realloc(corners, sizeof *corners * (size_t)ncorner);
  }
  return corners;
}
/* Where the corners come from: b, or "corners" if it is NULL. own: with the
   colours they bring, otherwise with b->lit. Returns the number of the first
   corner for glDrawArrays. Each change costs vitaGL some work, so it is told
   only when there is one. But if a part of a corner is not in a buffer, vitaGL
   takes the wrong ones for any first corner except 0, so the places are moved
   instead. */
static int attributes(const Buf *b, bool own, int first) {
  const bool stays = !b || own;
  const void *from = b ? (const void *)b : corners;
  if (!b) first = 0;
  if (stays && from == streams) return first;
  const Corner *at =
      b ? (const Corner *)(sizeof *at * (size_t)(stays ? 0 : first)) : corners;
  streams = stays ? from : NULL;
  if (b) glBindBuffer(GL_ARRAY_BUFFER, b->gl);
  glVertexAttribPointer(POS, 3, GL_FLOAT, GL_FALSE, sizeof *at, &at->p.x);
  glVertexAttribPointer(TEX, 2, GL_FLOAT, GL_FALSE, sizeof *at, &at->p.u);
  if (stays)
    glVertexAttribPointer(COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *at, at->c);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  if (!stays)
    glVertexAttribPointer(COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, b->lit + first);
  return stays ? first : 0;
}
/* The same for the points of a skin. The numbers in their index list count from
 * the first point of the model. */
static void skin_attributes(const Buf *b) {
  if (skin_streams == b) return;
  skin_streams = b;
  glBindBuffer(GL_ARRAY_BUFFER, b->gl);
  const SkinVert *at = NULL;
  const GLsizei step = sizeof *at;
  for (GLuint i = 0; i < SKIN_HOLDS; i++) {
    glVertexAttribPointer(SKIN_AT + i, 4, GL_FLOAT, GL_FALSE, step, &at->at[i]);
    glVertexAttribPointer(SKIN_AT + SKIN_HOLDS + i, 4, GL_SHORT, GL_TRUE, step,
                          at->n[i]);
  }
  glVertexAttribPointer(SKIN_AT + 8, 4, GL_UNSIGNED_BYTE, GL_TRUE, step,
                        at->bone);
  glVertexAttribPointer(SKIN_AT + 9, 2, GL_FLOAT, GL_FALSE, step, &at->u);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}
/* of a skin. dif[3]: no more light than that; amb[3]: how opaque it is */
static struct {
  float light[4], dif[4], amb[4];
} shade;
static GLsizei elements;
static const void *element; /* how many numbers of the index list the drawing
                               takes, and from where; 0: it goes without one */
/* These shaders want the matrix by rows, and gfx.c has it by columns. */
static void draw(Program *p, const float matrix[16], GLenum mode, int first,
                 int n) {
  float rows[16];
  for (int i = 0; i < 16; i++) rows[i] = matrix[i % 4 * 4 + i / 4];
  glUseProgram(p->id);
  glUniformMatrix4fv(p->matrix, 1, GL_FALSE, rows);
  if (p == &skin_paint || p == &skin_cut_out) {
    if (p->has != which_bones) {
      p->has = which_bones;
      glUniform4fv(p->bones, nrows, bones);
    }
    glUniform4fv(p->light, 1, shade.light);
    glUniform4fv(p->dif, 1, shade.dif);
    glUniform4fv(p->amb, 1, shade.amb);
  }
  if (elements) {
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, bufs[bound_index - 1].gl);
    glDrawRangeElements(mode, 0, (GLuint)n - 1, elements, GL_UNSIGNED_SHORT,
                        element);
  } else
    glDrawArrays(mode, first, n);
  measure_drawn();
}

static u8 byte(float v) { return (u8)(clampf(v, 0, 1) * 255 + 0.5f); }
static void one_colour(u8 *to, int step, int n, const float rgb[3], float a) {
  const u8 c[4] = {byte(rgb[0]), byte(rgb[1]), byte(rgb[2]), byte(a)};
  for (; n--; to += step) memcpy(to, c, 4);
}

/* Light on a corner: dif * max(0, normal . l) + amb, at most top. This is the
 * largest part of the work for a place, so it is done for 8 corners at once. */
typedef struct {
  v3 l, dif, amb;
  float top;
  u8 a;
} Light;
static inline uint8x8x4_t light8(const Light *k, const float32x4_t x[2],
                                 const float32x4_t y[2],
                                 const float32x4_t z[2]) {
  uint16x4_t c[3][2];
  const float32x4_t top = vdupq_n_f32(k->top), none = vdupq_n_f32(0);
  const float *dif = &k->dif.x, *amb = &k->amb.x;
  for (int i = 0; i < 2; i++) {
    const float32x4_t f = vmaxq_f32(
        none, vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(x[i], k->l.x), y[i], k->l.y),
                          z[i], k->l.z));
    for (int j = 0; j < 3; j++)
      c[j][i] = vmovn_u32(vcvtq_u32_f32(
          vminq_f32(top, vmlaq_n_f32(vdupq_n_f32(amb[j]), f, dif[j]))));
  }
  uint8x8x4_t out;
  for (int j = 0; j < 3; j++)
    out.val[j] = vmovn_u16(vcombine_u16(c[j][0], c[j][1]));
  out.val[3] = vdup_n_u8(k->a);
  return out;
}
static void light_static(const Light *k, const s16 (*normal)[4], u8 (*to)[4],
                         int n) { /* may write up to 7 more */
  for (int i = 0; i < n; i += 8) {
    const int16x8x4_t s = vld4q_s16(normal[i]);
    float32x4_t v[3][2];
    for (int j = 0; j < 3; j++) {
      v[j][0] = vcvtq_f32_s32(vmovl_s16(vget_low_s16(s.val[j])));
      v[j][1] = vcvtq_f32_s32(vmovl_s16(vget_high_s16(s.val[j])));
    }
    vst4_u8(to[i], light8(k, v[0], v[1], v[2]));
  }
}
static void light_moving(const Light *k, const Vert *from, Corner *to, int n) {
  for (int i = 0; i < n; i += 8) {
    float32x4_t v[3][2];
    u32 c[8];
    for (int h = 0; h < 2;
         h++) { /* four normals, each with the number behind it, turned into
                   four x, four y and four z */
      const Vert *q = from + i + h * 4, *end = from + n - 1;
      float32x4_t r[4];
      for (int j = 0; j < 4; j++)
        r[j] = vld1q_f32(&(q + j < end ? q + j : end)->n.x);
      const float32x4x2_t a = vtrnq_f32(r[0], r[1]), b = vtrnq_f32(r[2], r[3]);
      v[0][h] = vcombine_f32(vget_low_f32(a.val[0]), vget_low_f32(b.val[0]));
      v[1][h] = vcombine_f32(vget_low_f32(a.val[1]), vget_low_f32(b.val[1]));
      v[2][h] = vcombine_f32(vget_high_f32(a.val[0]), vget_high_f32(b.val[0]));
    }
    vst4_u8((u8 *)c, light8(k, v[0], v[1], v[2]));
    for (int j = 0; j < 8 && i + j < n; j++) memcpy(to[i + j].c, &c[j], 4);
  }
}

/* What is drawn next has one colour. Returns the number of the first corner. */
typedef struct {
  const Buf *b;
  u8 *to;
  int step, first, n;
  bool skin;
} Drawn;
static int one_tone(const Drawn *d, const float rgb[3], float a) {
  if (d->skin) {
    for (int i = 0; i < 3; i++) {
      shade.dif[i] = 0;
      shade.amb[i] = rgb[i];
    }
    shade.dif[3] = 1;
    shade.amb[3] = a;
    return 0;
  }
  one_colour(d->to, d->step, d->n, rgb, a);
  return attributes(d->b, false, d->first);
}
/* The programs for scenes and skins. uMode 1: the corners bring their colours,
 * 0: the light gives them. uOver tints everything. */
static void draw_scene(GLenum mode, int first, int n, bool skin) {
  const Buf *b = bound->gl ? bound : NULL;
  const Vert *vert = b ? NULL : (const Vert *)bound->data + first;
  const float *l = value[uL], *dif = value[uDif], *amb = value[uAmb],
              *over = value[uOver];
  const float alpha = value[uAlpha][0], cut = value[uCut][0], own = 1 - over[3];
  const bool lit = value[uMode][0] == 0,
             as_is = b && !lit && own == 1 && alpha == 1;
  Program *const solid = skin ? &skin_paint : &paint, *const holes =
                                                          skin ? &skin_cut_out
                                                               : &cut_out;
  if (!b) {
    room(n);
    for (int i = 0; i < n; i++)
      corners[i].p =
          (Place){vert[i].p.x, vert[i].p.y, vert[i].p.z, vert[i].u, vert[i].v};
  }
  const int step = b ? 4 : sizeof(Corner);
  u8 *to = skin ? NULL : b ? b->lit[first] : corners->c;
  const Drawn all = {b, to, step, first, n, skin};
  if (skin) {
    for (int i = 0; i < 3; i++) {
      shade.light[i] = l[i];
      shade.dif[i] = dif[i] * own;
      shade.amb[i] = amb[i] * own;
    }
    shade.dif[3] = own;
    shade.amb[3] = alpha;
  } else if (lit) {
    const float k = own * 255, unit = b ? 1.f / 32767 : 1;
    const Light with = {
        V3(l[0] * unit, l[1] * unit, l[2] * unit),
        V3(dif[0] * k, dif[1] * k, dif[2] * k),
        V3(amb[0] * k + 0.5f, amb[1] * k + 0.5f, amb[2] * k + 0.5f), k + 0.5f,
        byte(alpha)};
    if (b)
      light_static(&with, b->normal + first, b->lit + first, n);
    else
      light_moving(&with, vert, corners, n);
  } else if (!as_is)
    for (int i = 0; i < n; i++) {
      const u8 *s = b ? b->own[first + i] : vert[i].c;
      u8 *c = to + i * step;
      for (int j = 0; j < 3; j++) c[j] = (u8)((float)s[j] * own + 0.5f);
      c[3] = (u8)((float)s[3] * alpha + 0.5f);
    }
  static m44 matrix;
  static float was[32];
  float is[32];
  memcpy(is, value[uVP], sizeof(m44));
  memcpy(is + 16, value[uW], sizeof(m44));
  if (memcmp(was, is, sizeof is)) {
    memcpy(was, is, sizeof is);
    matrix = m44_mul((const m44 *)is, (const m44 *)(is + 16));
  }

  if (skin) skin_attributes(b);
  int at = skin ? 0 : attributes(b, as_is, first);
  const u8 look = LOOK(texture);
  if (cut >= 0.1f)
    draw(look & HOLES ? holes : solid, matrix.m, mode, at,
         n); /* solid things. Without holes the chip can sort them before it
                paints. */
  else if (cut > 0 &&
           look & CLEAR) { /* translucent, with parts that are not there: those
                              must not hide anything. First the picture, then
                              the depth of what is opaque enough. */
    glDepthMask(GL_FALSE);
    draw(solid, matrix.m, mode, at, n);
    if (depth_kept) {
      glDepthMask(GL_TRUE);
      at = one_tone(&all, (float[]){1, 1, 1}, 1);
      glBlendFunc(GL_ZERO, GL_ONE);
      draw(holes, matrix.m, mode, at, n);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
  } else
    draw(solid, matrix.m, mode, at, n);
  if (over[3] > 0) { /* the tint is added where the pixels of this very thing
                        are in front */
    const bool blended = cut < 0.1f;
    at = one_tone(&all, over, over[3] * alpha);
    glBindTexture(GL_TEXTURE_2D, white);
    glDepthFunc(GL_EQUAL);
    if (!blended) glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    draw(solid, matrix.m, mode, at, n);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!blended) glDisable(GL_BLEND);
    glDepthFunc(GL_LEQUAL);
    glBindTexture(GL_TEXTURE_2D, texture);
  }
}

static const float *flat_matrix(void) {
  static float m[16];
  m[0] = 2 / value[uScreen][0];
  m[5] = -2 / value[uScreen][1];
  m[12] = -1;
  m[13] = 1;
  m[15] = 1;
  return m;
}
static void draw_flat(GLenum mode, int first, int n) {
  const FlatCorner *f = (const FlatCorner *)bound->data + first;
  Corner *c = room(n);
  for (int i = 0; i < n; i++) {
    c[i].p = (Place){f[i].x, f[i].y, 0, f[i].u, f[i].v};
    memcpy(c[i].c, f[i].c, 4);
  }
  attributes(NULL, false, 0);
  draw(&paint, flat_matrix(), mode, 0, n);
}

/* One direction of a Gaussian blur: the picture is added up from copies of
   itself, each moved a little. What was there before is darkened first, by as
   much as the alpha of the corners says. The weights are whole numbers with a
   fixed sum, so that no light gets lost. */
static void draw_blur(GLenum mode, int first, int n) {
  enum { LAYERS = 13 };
  const FlatCorner *f = (const FlatCorner *)bound->data + first;
  const float alpha = (float)f->c[3] / 255;
  Corner *c = room(n);
  for (int i = 0; i < n; i++)
    c[i].p = (Place){f[i].x, f[i].y, 0, f[i].u, f[i].v};
  glBindTexture(GL_TEXTURE_2D, white);
  one_colour(c->c, sizeof *c, n, (float[]){0, 0, 0}, alpha);
  attributes(NULL, false, 0);
  draw(&paint, flat_matrix(), mode, 0, n);
  glBindTexture(GL_TEXTURE_2D, texture);
  glBlendFunc(GL_ONE, GL_ONE);
  float sum = 0, part = 0;
  for (int k = 0; k < LAYERS; k++)
    sum += expf(-0.125f * (float)((k - LAYERS / 2) * (k - LAYERS / 2)));
  for (int k = 0, done = 0; k < LAYERS; k++) {
    const float at = (float)(k - LAYERS / 2) * 0.5f;
    part += expf(-0.5f * at * at);
    const int w = (int)(part / sum * alpha * 255 + 0.5f) - done;
    if (w <= 0) continue;
    done += w;
    const float x = value[uStep][0] * value[uSigma][0] * at,
                y = value[uStep][1] * value[uSigma][0] * at;
    Corner *l = corners;
    for (int i = 0; i < n; i++) {
      l[i].p.u += x;
      l[i].p.v += y;
      memset(l[i].c, w, 4);
    }
    attributes(NULL, false, 0);
    draw(&paint, flat_matrix(), mode, 0, n);
    for (int i = 0; i < n; i++) {
      l[i].p.u -= x;
      l[i].p.v -= y;
    }
  }
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
static void draw_arrays(GLenum mode, GLint first, GLsizei n) {
  if (n < 1) return;
  switch (in_use) {
    case SCENE:
      draw_scene(mode, first, n, false);
      break;
    case FLAT:
      draw_flat(mode, first, n);
      break;
    case BLUR:
      draw_blur(mode, first, n);
      break;
    default:
      break;
  }
}
static void draw_elements(GLenum mode, GLuint start, GLuint end, GLsizei count,
                          GLenum type, const void *at,
                          GLint base) { /* the n points from "base" on; only
                                           scenes and skins draw like this */
  (void)start;
  (void)type;
  if (count < 1 || (in_use != SCENE && in_use != SKIN)) return;
  elements = count;
  element = at;
  draw_scene(mode, base, (int)end + 1, in_use == SKIN);
  elements = 0;
}

/* ---- the rest ---- */

void gen_timers(GLsizei n, GLuint *id);
void begin_timer(GLenum what, GLuint id);
void end_timer(GLenum what);
void timer_done(GLuint id, GLenum what, GLint *yes);
void timer_result(GLuint id, GLenum what, GLuint64 *ns);

static void clear(GLbitfield what) {
  glClear(what);
  measure_drawn();
}
/* GL_MULTISAMPLE: there is none */
static void enable(GLenum what) {
  if (what != 0x809d) glEnable(what);
}
static void disable(GLenum what) {
  if (what != 0x809d) glDisable(what);
}
static void gen_arrays(GLsizei n, GLuint *id) {
  while (n--) *id++ = 1;
}
static void bind_array(GLuint id) { (void)id; }
static void read_pixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format,
                        GLenum type,
                        void *to) { /* GL_RGB, for pictures of the screen */
  (void)format;
  u8 *p = malloc((size_t)w * (size_t)h * 4), *o = to;
  glFinish();
  glReadPixels(x, y, w, h, GL_RGBA, type, p);
  for (int i = 0; i < w * h; i++, o += 3) memcpy(o, p + i * 4, 3);
  free(p);
}

static const struct {
  const char *name;
  void *f;
} FUNCTIONS[] = {
    {"glCreateShader", create_shader},
    {"glShaderSource", shader_source},
    {"glCompileShader", compile_shader},
    {"glGetShaderiv", compiled},
    {"glGetShaderInfoLog", compile_log},
    {"glCreateProgram", create_program},
    {"glAttachShader", attach_shader},
    {"glLinkProgram", link_nothing},
    {"glGetProgramiv", it_worked},
    {"glGetProgramInfoLog", no_log},
    {"glUseProgram", use_program},
    {"glBindAttribLocation", bind_attribute},
    {"glGetUniformLocation", value_place},
    {"glUniform1i", set_1i},
    {"glUniform1f", set_1f},
    {"glUniform2f", set_2f},
    {"glUniform3f", set_3f},
    {"glUniform4f", set_4f},
    {"glUniform4fv", set_4fv},
    {"glUniformMatrix4fv", set_matrix},
    {"glGenBuffers", gen_buffers},
    {"glDeleteBuffers", delete_buffers},
    {"glBindBuffer", bind_buffer},
    {"glBufferData", buffer_data},
    {"glBufferSubData", glBufferSubData},
    {"glGenVertexArrays", gen_arrays},
    {"glBindVertexArray", bind_array},
    {"glEnableVertexAttribArray", attribute_switch},
    {"glDisableVertexAttribArray", attribute_switch},
    {"glVertexAttribPointer", attribute_place},
    {"glDrawArrays", draw_arrays},
    {"glDrawRangeElementsBaseVertex", draw_elements},
    {"glBindTexture", bind_texture},
    {"glTexImage2D", tex_image},
    {"glTexSubImage2D", tex_part},
    {"glGenerateMipmap", generate_mipmap},
    {"glDepthMask", depth_mask},
    {"glEnable", enable},
    {"glDisable", disable},
    {"glReadPixels", read_pixels},
    {"glGenQueries", gen_timers},
    {"glBeginQuery", begin_timer},
    {"glEndQuery", end_timer},
    {"glGetQueryObjectiv", timer_done},
    {"glGetQueryObjectui64v", timer_result}, /* measure.c */
    {"glClear", clear},
    {"glBindFramebuffer", bind_framebuffer},
    {"glViewport", viewport},
    {"glRenderbufferStorage", renderbuffer_storage},
#define SAME(f) {#f, f}
    SAME(glGenFramebuffers),
    SAME(glFramebufferTexture2D),
    SAME(glCheckFramebufferStatus),
    SAME(glDeleteFramebuffers),
    SAME(glGenRenderbuffers),
    SAME(glBindRenderbuffer),
    SAME(glFramebufferRenderbuffer),
    SAME(glDeleteRenderbuffers),
    SAME(glClearColor),
    SAME(glScissor),
    SAME(glBlendFunc),
    SAME(glPolygonOffset),
    SAME(glDepthFunc),
    SAME(glCullFace),
    SAME(glGenTextures),
    SAME(glDeleteTextures),
    SAME(glTexParameteri),
    SAME(glPixelStorei),
    SAME(glGetString),
    SAME(glGetError),
    SAME(glGetIntegerv),
#undef SAME
};
void *gl_function(const char *name) {
  for (int i = 0; i < COUNT(FUNCTIONS); i++)
    if (!strcmp(FUNCTIONS[i].name, name)) return FUNCTIONS[i].f;
  wf_log("vita: there is no %s", name);
  return NULL;
}
void gl_start(void) {
  paint = link_program(MOVE, sizeof MOVE, PAINT, sizeof PAINT, POS, CORNER,
                       COUNT(CORNER));
  cut_out = link_program(MOVE, sizeof MOVE, CUT_OUT, sizeof CUT_OUT, POS,
                         CORNER, COUNT(CORNER));
  for (GLuint i = 0; i < SKIN_AT + COUNT(SKIN_CORNER); i++)
    glEnableVertexAttribArray(i);
  glGenTextures(1, &white);
  glBindTexture(GL_TEXTURE_2D, white);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               (u8[]){255, 255, 255, 255});
}
