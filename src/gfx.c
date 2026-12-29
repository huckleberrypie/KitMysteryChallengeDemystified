#include "gfx.h"
#include "dstex.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"

/* clang-format off */
#define GLS(X) \
  X(PFNGLCREATESHADERPROC, CreateShader) \
  X(PFNGLSHADERSOURCEPROC, ShaderSource) \
  X(PFNGLCOMPILESHADERPROC, CompileShader) \
  X(PFNGLGETSHADERIVPROC, GetShaderiv) \
  X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) \
  X(PFNGLCREATEPROGRAMPROC, CreateProgram) \
  X(PFNGLATTACHSHADERPROC, AttachShader) \
  X(PFNGLLINKPROGRAMPROC, LinkProgram) \
  X(PFNGLGETPROGRAMIVPROC, GetProgramiv) \
  X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) \
  X(PFNGLUSEPROGRAMPROC, UseProgram) \
  X(PFNGLBINDATTRIBLOCATIONPROC, BindAttribLocation) \
  X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) \
  X(PFNGLUNIFORM1IPROC, Uniform1i) \
  X(PFNGLUNIFORM1FPROC, Uniform1f) \
  X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, DisableVertexAttribArray) \
  X(PFNGLUNIFORM2FPROC, Uniform2f) \
  X(PFNGLUNIFORM3FPROC, Uniform3f) \
  X(PFNGLUNIFORM4FPROC, Uniform4f) \
  X(PFNGLUNIFORM4FVPROC, Uniform4fv) \
  X(PFNGLUNIFORMMATRIX4FVPROC, UniformMatrix4fv) \
  X(PFNGLGENBUFFERSPROC, GenBuffers) \
  X(PFNGLBINDBUFFERPROC, BindBuffer) \
  X(PFNGLBUFFERDATAPROC, BufferData) \
  X(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays) \
  X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) \
  X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray) \
  X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer) \
  X(PFNGLDRAWRANGEELEMENTSBASEVERTEXPROC, DrawRangeElementsBaseVertex) \
  X(PFNGLGENERATEMIPMAPPROC, GenerateMipmap) \
  X(PFNGLDELETEBUFFERSPROC, DeleteBuffers) \
  X(PFNGLBUFFERSUBDATAPROC, BufferSubData) \
  X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) \
  X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) \
  X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) \
  X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus) \
  X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers) \
  X(PFNGLGENRENDERBUFFERSPROC, GenRenderbuffers) \
  X(PFNGLBINDRENDERBUFFERPROC, BindRenderbuffer) \
  X(PFNGLRENDERBUFFERSTORAGEPROC, RenderbufferStorage) \
  X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, FramebufferRenderbuffer) \
  X(PFNGLDELETERENDERBUFFERSPROC, DeleteRenderbuffers) \
  X(PFNGLGENQUERIESPROC, GenQueries) \
  X(PFNGLBEGINQUERYPROC, BeginQuery) \
  X(PFNGLENDQUERYPROC, EndQuery) \
  X(PFNGLGETQUERYOBJECTIVPROC, GetQueryObjectiv) \
  X(PFNGLGETQUERYOBJECTUI64VPROC, GetQueryObjectui64v)
#define GL1(X) \
  X(void, Clear, (GLbitfield)) \
  X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
  X(void, Enable, (GLenum)) \
  X(void, Disable, (GLenum)) \
  X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
  X(void, BlendFunc, (GLenum, GLenum)) \
  X(void, PolygonOffset, (GLfloat, GLfloat)) \
  X(void, DepthMask, (GLboolean)) \
  X(void, DepthFunc, (GLenum)) \
  X(void, CullFace, (GLenum)) \
  X(void, GenTextures, (GLsizei, GLuint *)) \
  X(void, DeleteTextures, (GLsizei, const GLuint *)) \
  X(void, BindTexture, (GLenum, GLuint)) \
  X(void, TexParameteri, (GLenum, GLenum, GLint)) \
  X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
  X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
  X(void, PixelStorei, (GLenum, GLint)) \
  X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
  X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
  X(const GLubyte *, GetString, (GLenum)) \
  X(GLenum, GetError, (void)) \
  X(void, GetIntegerv, (GLenum, GLint *))
/* clang-format on */
#define X(t, n) static t n;
GLS(X)
#undef X
#define X(r, n, a) static r(APIENTRY *n) a;
GL1(X)
#undef X

int gfx_draws, gfx_tris, gfx_ntex;
size_t gfx_tex_bytes, gfx_buf_bytes;
bool gfx_cpu_skins;
static GLuint prog2, prog_blur, prog_fxaa, vao, vbo_dyn, vbo_2d, white, atlas;
static GLint uScreen, uAtlas, uBlurScreen, uStep, uSigma, uFxaaScreen,
    uFxaaStep;
/* The programs for 3D: one for everything that comes with its points, and one
 * that moves the points of a skin by itself. */
enum { PLAIN, SKINS };
enum { uVP, uW, uL, uDif, uAmb, uMode, uOver, uCut, uAlpha, uBones, NVALUES };
static struct {
  GLuint id;
  GLint at[NVALUES];
} prog[2];
static bool smooth_filter;
static Cam cam;

static const char *VS3 =
    "#version 330 core\n"
    "in vec3 aP; in vec3 aN; in vec2 aT; in vec4 aC;\n"
    "uniform mat4 uVP, uW; uniform vec3 uL, uDif, uAmb; uniform int uMode;\n"
    "out vec4 vC; out vec2 vT;\n"
    "void main() {\n"
    "  gl_Position = uVP * (uW * vec4(aP, 1.0)); vT = aT;\n"
    "  if (uMode == 1) vC = aC; else vC = vec4(clamp(uDif * max(0.0, dot(aN, uL)) + uAmb, 0.0, 1.0), 1.0);\n"
    "}\n";
/* What scene_skin() does. uBones: three rows of the matrix for each bone. A
 * point is the sum of what its bones make of it, and so is its normal. */
static const char *VS_SKIN =
    "#version 330 core\n"
    "in vec4 aP0, aP1, aP2, aP3, aN0, aN1, aN2, aN3, aB; in vec2 aT;\n"
    "uniform mat4 uVP, uW; uniform vec3 uL, uDif, uAmb; uniform vec4 uBones[120];\n"
    "out vec4 vC; out vec2 vT;\n"
    "vec2 row(ivec4 b) {\n" /* one coordinate of the point and of its normal */
    "  vec4 r0 = uBones[b.x], r1 = uBones[b.y], r2 = uBones[b.z], r3 = uBones[b.w];\n"
    "  return vec2(dot(r0, aP0) + dot(r1, aP1) + dot(r2, aP2) + dot(r3, aP3), dot(r0.xyz, aN0.xyz) + dot(r1.xyz, aN1.xyz) + dot(r2.xyz, aN2.xyz) + dot(r3.xyz, aN3.xyz));\n"
    "}\n"
    "void main() {\n"
    "  ivec4 b = ivec4(aB * 255.0 + 0.5) * 3; vec2 x = row(b), y = row(b + 1), z = row(b + 2); vec3 n = vec3(x.y, y.y, z.y);\n"
    "  gl_Position = uVP * (uW * vec4(x.x, y.x, z.x, 1.0)); vT = aT;\n"
    "  vC = vec4(clamp(uDif * max(0.0, dot(n, uL)) / max(length(n), 0.000001) + uAmb, 0.0, 1.0), 1.0);\n"
    "}\n";
static const char *FS3 =
    "#version 330 core\n"
    "in vec4 vC; in vec2 vT; uniform sampler2D uT; uniform vec4 uOver; uniform float uCut, uAlpha; out vec4 o;\n"
    "void main() {\n"
    "  vec4 c = texture(uT, vT) * vC; if (c.a <= uCut) discard;\n"
    "  o = vec4(mix(c.rgb, uOver.rgb, uOver.a), c.a * uAlpha);\n"
    "}\n";
static const char *VS2 =
    "#version 330 core\n"
    "in vec2 aP; in vec2 aT; in vec4 aC; uniform vec2 uScreen; out vec2 vT; out vec4 vC;\n"
    "void main() { gl_Position = vec4(aP.x / uScreen.x * 2.0 - 1.0, 1.0 - aP.y / uScreen.y * 2.0, 0.0, 1.0); vT = aT; vC = aC; }\n";
static const char *FS2 =
    "#version 330 core\n"
    "in vec2 vT; in vec4 vC; uniform sampler2D uT; uniform int uAtlas; out vec4 o;\n"
    "void main() { vec4 t = texture(uT, vT); o = uAtlas == 1 ? vec4(vC.rgb, vC.a * t.r) : vC * t; }\n";

/* One direction of a Gaussian blur. uStep: one pixel; uSigma: in pixels */
static const char *FS_BLUR =
    "#version 330 core\n"
    "in vec2 vT; in vec4 vC; uniform sampler2D uT; uniform vec2 uStep; uniform float uSigma; out vec4 o;\n"
    "void main() {\n"
    "  vec3 c = vec3(0.0); float n = 0.0;\n"
    "  for (int i = -12; i <= 12; i++) { float x = float(i) * 0.25, w = exp(-0.5 * x * x); c += w * texture(uT, vT + uStep * uSigma * x).rgb; n += w; }\n"
    "  o = vec4(c / n, 1.0) * vC;\n"
    "}\n";

/* FXAA smooths the finished picture: it looks for steps of brightness, follows
   each one to both of its ends and shifts the pixels beside it towards the
   other side, by as much as a slanted line would cover there. Written for this
   client after the description by Timothy Lottes (NVIDIA, 2009). Unlike the
   samples of MSAA, it also reaches the outlines inside textures, such as leaves
   and fences. */
static const char *FS_FXAA =
    "#version 330 core\n"
    "in vec2 vT; in vec4 vC; uniform sampler2D uT; uniform vec2 uStep; out vec4 o;\n"
    "float luma(vec3 c) { return sqrt(dot(c, vec3(0.299, 0.587, 0.114))); }\n"
    "float at(vec2 p) { return luma(textureLod(uT, p, 0.0).rgb); }\n"
    "float near(float x, float y) { return at(vT + uStep * vec2(x, y)); }\n"
    "void main() {\n"
    "  vec3 c = textureLod(uT, vT, 0.0).rgb; o = vec4(c, 1.0);\n"
    "  float m = luma(c), n = near(0.0, 1.0), s = near(0.0, -1.0), e = near(1.0, 0.0), w = near(-1.0, 0.0);\n"
    "  float lo = min(m, min(min(n, s), min(e, w))), hi = max(m, max(max(n, s), max(e, w))), range = hi - lo;\n"
    "  if (range < max(0.04, hi * 0.125)) return;\n"
    "  float ne = near(1.0, 1.0), nw = near(-1.0, 1.0), se = near(1.0, -1.0), sw = near(-1.0, -1.0);\n"
    "  float flat_ = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e);\n"
    "  float steep = abs(nw + ne - 2.0 * n) + 2.0 * abs(e + w - 2.0 * m) + abs(sw + se - 2.0 * s);\n"
    "  bool h = flat_ >= steep; float a = h ? s : w, b = h ? n : e, da = abs(a - m), db = abs(b - m);\n" /* the two neighbours across the edge */
    "  float across = h ? uStep.y : uStep.x; if (da >= db) across = -across;\n"
    "  float mid = 0.5 * (m + (da >= db ? a : b)), limit = 0.25 * max(da, db);\n" /* brightness on the edge itself */
    "  vec2 p = vT + (h ? vec2(0.0, across) : vec2(across, 0.0)) * 0.5, d = h ? vec2(uStep.x, 0.0) : vec2(0.0, uStep.y), p1 = p, p2 = p;\n"
    "  float l1 = 0.0, l2 = 0.0; bool end1 = false, end2 = false;\n"
    "  for (int i = 0; i < 12 && !(end1 && end2); i++) {\n"
    "    float go = i < 5 ? 1.0 : i < 9 ? 2.0 : 6.0;\n"
    "    if (!end1) { p1 -= d * go; l1 = at(p1) - mid; end1 = abs(l1) >= limit; }\n"
    "    if (!end2) { p2 += d * go; l2 = at(p2) - mid; end2 = abs(l2) >= limit; }\n"
    "  }\n"
    "  float d1 = h ? vT.x - p1.x : vT.y - p1.y, d2 = h ? p2.x - vT.x : p2.y - vT.y, l = d1 < d2 ? l1 : l2;\n"
    "  float shift = (l < 0.0) != (m < mid) ? 0.5 - min(d1, d2) / (d1 + d2) : 0.0;\n"
    "  float soft = clamp(abs((2.0 * (n + s + e + w) + ne + nw + se + sw) / 12.0 - m) / range, 0.0, 1.0); soft = soft * soft * (3.0 - 2.0 * soft);\n" /* single pixels and thin lines */
    "  shift = max(shift, soft * soft * 0.6);\n"
    "  o = vec4(textureLod(uT, vT + (h ? vec2(0.0, across) : vec2(across, 0.0)) * shift, 0.0).rgb, 1.0);\n"
    "}\n";

static GLuint shader(GLenum type, const char *src, bool must) {
  GLuint s = CreateShader(type);
  GLint ok;
  char log[1024] = "";
  ShaderSource(s, 1, &src, NULL);
  CompileShader(s);
  GetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    GetShaderInfoLog(s, sizeof log, NULL, log);
    if (must) wf_fatal("shader: %s", log);
    wf_log("shader: %s", log);
    return 0;
  }
  return s;
}
static GLuint program_of(GLuint vs, GLuint fs, const char **attr, int n) {
  GLuint p = CreateProgram();
  GLint ok;
  char log[1024];
  AttachShader(p, vs);
  AttachShader(p, fs);
  for (int i = 0; i < n; i++) BindAttribLocation(p, (GLuint)i, attr[i]);
  LinkProgram(p);
  GetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    GetProgramInfoLog(p, sizeof log, NULL, log);
    wf_fatal("program: %s", log);
  }
  return p;
}
static GLuint program(const char *vs, const char *fs, const char **attr,
                      int n) {
  return program_of(shader(GL_VERTEX_SHADER, vs, true),
                    shader(GL_FRAGMENT_SHADER, fs, true), attr, n);
}

bool gfx_init(void *(*gp)(const char *)) {
#define X(t, n) \
  if (!(n = (t)gp("gl" #n))) return false;
  GLS(X)
#undef X
#define X(r, n, a) \
  if (!(n = (r(APIENTRY *) a)gp("gl" #n))) return false;
  GL1(X)
#undef X
  wf_log("renderer: %s, OpenGL %s", (const char *)GetString(GL_RENDERER),
         (const char *)GetString(GL_VERSION));
  prog[PLAIN].id =
      program(VS3, FS3, (const char *[]){"aP", "aN", "aT", "aC"}, 4);
  const GLuint moves =
      gfx_cpu_skins ? 0 : shader(GL_VERTEX_SHADER, VS_SKIN, false);
  if (moves)
    prog[SKINS].id =
        program_of(moves, shader(GL_FRAGMENT_SHADER, FS3, true),
                   (const char *[]){"aP0", "aP1", "aP2", "aP3", "aN0", "aN1",
                                    "aN2", "aN3", "aB", "aT"},
                   10);
  wf_log("people and animals are moved by the %s",
         moves ? "graphics chip" : "processor");
  prog2 = program(VS2, FS2, (const char *[]){"aP", "aT", "aC"}, 3);
  prog_blur = program(VS2, FS_BLUR, (const char *[]){"aP", "aT", "aC"}, 3);
  prog_fxaa = program(VS2, FS_FXAA, (const char *[]){"aP", "aT", "aC"}, 3);
#define U(v, p, n) v = GetUniformLocation(p, n)
  static const char *const VALUES[] = {"uVP",    "uW",    "uL",    "uDif",
                                       "uAmb",   "uMode", "uOver", "uCut",
                                       "uAlpha", "uBones"};
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < NVALUES; i++)
      prog[k].at[i] =
          prog[k].id ? GetUniformLocation(prog[k].id, VALUES[i]) : -1;
  U(uScreen, prog2, "uScreen");
  U(uAtlas, prog2, "uAtlas");
  U(uBlurScreen, prog_blur, "uScreen");
  U(uStep, prog_blur, "uStep");
  U(uSigma, prog_blur, "uSigma");
  U(uFxaaScreen, prog_fxaa, "uScreen");
  U(uFxaaStep, prog_fxaa, "uStep");
  GenVertexArrays(1, &vao);
  BindVertexArray(vao);
  for (GLuint i = 0; i < 4; i++) EnableVertexAttribArray(i);
  GenBuffers(1, &vbo_dyn);
  GenBuffers(1, &vbo_2d);
  PixelStorei(GL_UNPACK_ALIGNMENT, 1);
  PixelStorei(GL_PACK_ALIGNMENT, 1);
  u8 w[4] = {255, 255, 255, 255};
  white = gfx_texture(w, 1, 1, false).id;
  GenTextures(1, &atlas);
  gfx_atlas_clear();
  gfx_ntex++;
  gfx_tex_bytes += 2048 * 2048;
  return true;
}
static u32 atlas_age;
void gfx_atlas_clear(void) {
  atlas_age++;
  u8 *z = calloc(2048, 2048);
  BindTexture(GL_TEXTURE_2D, atlas);
  TexImage2D(GL_TEXTURE_2D, 0, GL_R8, 2048, 2048, 0, GL_RED, GL_UNSIGNED_BYTE,
             z);
  free(z);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
void gfx_atlas_update(int x, int y, int w, int h, const u8 *a) {
  gfx_2d_end();
  BindTexture(GL_TEXTURE_2D, atlas);
  TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RED, GL_UNSIGNED_BYTE, a);
}

/* a third more with mipmaps */
static size_t tex_size(Tex t) {
  return (size_t)t.w * (size_t)t.h * 4 * (t.exact ? 3 : 4) / 3;
}
Tex gfx_texture(const u8 *rgba, int w, int h, bool smooth) {
  Tex t = {0, w, h};
  gfx_ntex++;
  gfx_tex_bytes += tex_size(t);
  GenTextures(1, &t.id);
  BindTexture(GL_TEXTURE_2D, t.id);
  TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
             rgba);
  GenerateMipmap(GL_TEXTURE_2D);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                smooth ? GL_LINEAR : GL_NEAREST);
  return t;
}

static GLuint plain_texture(
    int w, int h, const u8 *rgba) { /* without smaller versions. NULL: empty */
  GLuint t;
  GenTextures(1, &t);
  BindTexture(GL_TEXTURE_2D, t);
  TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
             rgba);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return t;
}

Tex gfx_texture_exact(const u8 *rgba, int w, int h) {
  const Tex t = {plain_texture(w, h, rgba), w, h, true};
  gfx_ntex++;
  gfx_tex_bytes += tex_size(t);
  return t;
}
void gfx_texture_free(Tex t) {
  if (!t.id) return;
  DeleteTextures(1, &t.id);
  gfx_ntex--;
  gfx_tex_bytes -= tex_size(t);
}

u8 *dstex_decode(const char *path, int *w, int *h, bool *trans) {
  size_t n = 0;
  u8 *d = vfs_read(path, &n);
  return dstex_pixels(d, n, w, h, trans);
}
u8 *dstex_pixels(u8 *d, size_t n, int *w, int *h, bool *trans) {
  Dstex t;
  u8 *o = dstex_read(d, n, &t);
  SDL_free(d);
  *trans = o && dstex_soft(t.format);
  if (!o) return NULL;
  *w = t.w;
  *h = t.h;
  /* Give transparent texels the colour of a neighbour, so filtering does not
   * pull in palette entry 0. */
  u8 *q = o;
  for (int y = 0; y < t.h; y++)
    for (int x = 0; x < t.w; x++, q += 4) {
      if (q[3]) continue;
      static const struct {
        int x, y;
      } nb[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
      for (int k = 0; k < 4; k++) {
        int X = x + nb[k].x, Y = y + nb[k].y;
        if (X < 0 || Y < 0 || X >= t.w || Y >= t.h) continue;
        const u8 *s = o + (Y * t.w + X) * 4;
        if (s[3]) {
          memcpy(q, s, 3);
          break;
        }
      }
    }
  return o;
}
size_t gfx_keep;
static bool room_left(void) {
  return dss_bytes + gfx_tex_bytes + gfx_buf_bytes <= gfx_keep;
}
/* The textures of the models. A material finds its texture by name when it is
   drawn for the first time and keeps the number (texid, from 1); the texture
   goes when the last material that uses it goes. */
/* holes: leaves, fences and the like */
typedef struct {
  char key[160];
  Tex t;
  bool trans, holes;
  int users;
} TexEnt;
static TexEnt *tex;
static int ntex;
static const TexEnt *tex_of(const Model *m, Node *mat) {
  if (mat->texid) return &tex[mat->texid - 1];
  if (gfx_keep && !room_left())
    gfx_sweep(); /* a large place needs the room of those that were left */
  char key[160];
  const char *dot = strrchr(mat->tex, '.');
  snprintf(key, sizeof key, "%s/%s%s", m->dir, mat->tex, dot ? "" : ".dstex");
  int at = ntex;
  for (int i = 0; i < ntex; i++) {
    if (!tex[i].users)
      at = i;
    else if (!SDL_strcasecmp(tex[i].key, key)) {
      tex[i].users++;
      mat->texid = i + 1;
      return &tex[i];
    }
  }
  if (at == ntex) tex = realloc(tex, sizeof *tex * (size_t)++ntex);
  TexEnt *e = &tex[at];
  memset(e, 0, sizeof *e);
  snprintf(e->key, sizeof e->key, "%s", key);
  e->users = 1;
  mat->texid = at + 1;
  int w = 0, h = 0;
  u8 *p = dstex_decode(key, &w, &h, &e->trans);
  if (p) {
    int k = 0;
    for (int i = 0; i < w * h; i++) k += p[i * 4 + 3] < 128;
    e->holes = k * 32 > w * h;
    e->t = gfx_texture(p, w, h, smooth_filter);
    free(p);
  } else {
    wf_log("warning: texture %s not found or damaged", key);
    u8 m[4] = {255, 0, 255, 255};
    e->t = gfx_texture(m, 1, 1, false);
  }
  return e;
}
static size_t index_bytes(const Model *m) {
  return sizeof(u16) * (size_t)m->nindex * (m->nchip ? 2 : 1);
}
static void model_gone(Model *m) {
  if (m->vbo) {
    DeleteBuffers(1, &m->vbo);
    gfx_buf_bytes -= sizeof(Vert) * (size_t)m->nstatic;
  }
  if (m->ibo && !m->like) {
    DeleteBuffers(1, &m->ibo);
    gfx_buf_bytes -= index_bytes(m);
  }
  if (m->sbo && !m->like) {
    DeleteBuffers(1, &m->sbo);
    gfx_buf_bytes -= sizeof(SkinVert) * (size_t)m->nchip;
  }
  for (int i = 1; i <= m->n; i++)
    if (m->nodes[i].texid) {
      TexEnt *e = &tex[m->nodes[i].texid - 1];
      if (!--e->users) gfx_texture_free(e->t);
    }
}
void gfx_sweep(void) { dss_sweep(model_gone, gfx_keep ? room_left : NULL); }
void gfx_forget(void) { dss_sweep(model_gone, NULL); }
void gfx_filter(bool s) {
  smooth_filter = s;
  for (int i = 0; i < ntex; i++)
    if (tex[i].users) {
      BindTexture(GL_TEXTURE_2D, tex[i].t.id);
      TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    s ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR);
      TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                    s ? GL_LINEAR : GL_NEAREST);
    }
}

/* ---- anti-aliasing of the scene ---- */

/* With FXAA the scene goes into a picture of its own first, and gfx_2d_begin
 * lays it into the window, so letters and menus stay sharp. */
static struct {
  GLuint fb, tex, depth;
  int w, h;
  bool open, broken;
} aa;
static int aa_mode = AA_MSAA;
static void aa_free(void) {
  if (!aa.w) return;
  DeleteFramebuffers(1, &aa.fb);
  DeleteTextures(1, &aa.tex);
  DeleteRenderbuffers(1, &aa.depth);
  gfx_ntex--;
  gfx_tex_bytes -= (size_t)aa.w * (size_t)aa.h * 8;
  aa.w = 0;
}
static bool aa_ready(int w, int h) {
  if (aa.broken || (aa.w == w && aa.h == h)) return !aa.broken;
  aa_free();
  aa.w = w;
  aa.h = h;
  gfx_ntex++;
  gfx_tex_bytes += (size_t)w * (size_t)h * 8;
  aa.tex = plain_texture(w, h, NULL);
  GenRenderbuffers(1, &aa.depth);
  BindRenderbuffer(GL_RENDERBUFFER, aa.depth);
  RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
  GenFramebuffers(1, &aa.fb);
  BindFramebuffer(GL_FRAMEBUFFER, aa.fb);
  FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                       aa.tex, 0);
  FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                          aa.depth);
  if (CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    wf_log("warning: no FXAA, this graphics driver cannot draw into a picture");
    aa.broken = true;
    aa_free();
  }
  BindFramebuffer(GL_FRAMEBUFFER, 0);
  return !aa.broken;
}
/* where the scene goes */
static GLuint window_fb(void) { return aa.open ? aa.fb : 0; }
void gfx_antialias(int mode) {
  GLint n = 0;
  GetIntegerv(GL_SAMPLES, &n);
  if (mode == AA_MSAA && n < 2) {
    wf_log("no MSAA on this system, FXAA is used");
    mode = AA_FXAA;
  }
  aa_mode = mode;
  if (mode != AA_FXAA) aa_free();
}

/* ---- 3D ---- */

void gfx_begin(int w, int h, Col c) {
  gfx_clock(GPU_SCENE);
  aa.open = aa_mode == AA_FXAA && aa_ready(w, h);
  BindFramebuffer(GL_FRAMEBUFFER, window_fb());
  if (aa_mode == AA_MSAA)
    Enable(GL_MULTISAMPLE);
  else
    Disable(GL_MULTISAMPLE);
  Viewport(0, 0, w, h);
  Disable(GL_SCISSOR_TEST);
  DepthMask(GL_TRUE);
  ClearColor(c.r, c.g, c.b, 1);
  Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
void gfx_camera(Cam *c, const m34 *w, const float p[16], float aspect,
                float nearest) {
  /* The shipped projection is 4:3. Keep its vertical field of view; on narrow
   * windows keep the horizontal one. */
  float py = p[5] > 0 ? p[5] : 1.7f, px = py / aspect, zn = 0.1f, zf = 200;
  if (aspect < 4.f / 3.f) {
    px = p[0] > 0 ? p[0] : py * 0.75f;
    py = px * aspect;
  }
  if (p[11] < 0 && fabsf(p[10] - 1) > 1e-4f && fabsf(p[10] + 1) > 1e-4f) {
    zn = p[14] / (p[10] - 1);
    zf = p[14] / (p[10] + 1);
  }
  if (!(zn > 0.001f)) zn = 0.1f;
  if (nearest > 0 && zn > nearest) zn = nearest;
  if (!(zf > zn + 1)) zf = 200;
  c->eye = w->t;
  c->right = norm(w->x);
  c->up = norm(w->y);
  c->back = norm(w->z);
  c->px = px;
  c->py = py;
  c->znear = zn;
  c->zfar = zf;
  m34 inv = {{c->right.x, c->up.x, c->back.x},
             {c->right.y, c->up.y, c->back.y},
             {c->right.z, c->up.z, c->back.z},
             {0, 0, 0}};
  inv.t = mul(m_dir(&inv, c->eye), -1);
  c->view = m44_from(&inv);
  c->proj = (m44){{px, 0, 0, 0, 0, py, 0, 0, 0, 0, (zf + zn) / (zn - zf), -1, 0,
                   0, 2 * zf * zn / (zn - zf), 0}};
  c->vp = m44_mul(&c->proj, &c->view);
}
/* The view ends at six planes: left and right, bottom and top, near and far.
 * Their normals point inwards. */
static struct {
  v3 n;
  float d;
} edges[6];
void gfx_set_camera(const Cam *c) {
  cam = *c;
  const float *m = cam.vp.m;
  for (int i = 0; i < 6; i++) {
    const int k = i / 2;
    const float s = i & 1 ? -1.f : 1.f;
    edges[i].n = V3(m[3] + s * m[k], m[7] + s * m[4 + k], m[11] + s * m[8 + k]);
    edges[i].d = m[15] + s * m[12 + k];
  }
}
bool gfx_in_view(const m34 *w, v3 lo, v3 hi) {
  const v3 c = m_pt(w, mul(add(lo, hi), 0.5f)), h = mul(sub(hi, lo), 0.5f);
  for (int i = 0; i < 6; i++) {
    const v3 n = edges[i].n;
    if (dot(n, c) + edges[i].d + fabsf(dot(n, w->x)) * h.x +
            fabsf(dot(n, w->y)) * h.y + fabsf(dot(n, w->z)) * h.z <
        -0.001f)
      return false;
  }
  return true;
}

static void attrs3(size_t base) {
#define A(i, n, t, nm, f)                        \
  VertexAttribPointer(i, n, t, nm, sizeof(Vert), \
                      (const void *)(base + offsetof(Vert, f)))
  A(0, 3, GL_FLOAT, GL_FALSE, p);
  A(1, 3, GL_FLOAT, GL_FALSE, n);
  A(2, 2, GL_FLOAT, GL_FALSE, u);
  A(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, c);
#undef A
}
static void attrs_skin(void) {
#define A(i, n, t, nm, f)                            \
  VertexAttribPointer(i, n, t, nm, sizeof(SkinVert), \
                      (const void *)offsetof(SkinVert, f))
  for (GLuint i = 0; i < SKIN_HOLDS; i++) {
    A(i, 4, GL_FLOAT, GL_FALSE, at[i]);
    A(SKIN_HOLDS + i, 4, GL_SHORT, GL_TRUE, n[i]);
  }
  A(8, 4, GL_UNSIGNED_BYTE, GL_TRUE, bone);
  A(9, 2, GL_FLOAT, GL_FALSE, u);
#undef A
}
/* The skins that the graphics chip can move by itself: their points go to it
   once. After the index lists that count from the first point of each group, as
   those want them that the processor moves, there are the same lists again, and
   they count from the first point of all. */
static void upload_skins(Model *m) {
  int n = 0;
  if (!prog[SKINS].id) return;
  for (int i = 1; i <= m->n; i++) {
    Node *k = &m->nodes[i];
    if (k->ncorner && n + k->nvert <= 65535 && dss_chip_skin(k)) {
      k->chip = n + 1;
      n += k->nvert;
    }
  }
  if (!n) return;
  SkinVert *v = malloc(sizeof *v * (size_t)n);
  Scene s;
  scene_init(&s, m);
  for (int i = 1; i <= m->n; i++)
    if (m->nodes[i].chip)
      scene_skin_points(&s, &m->nodes[i], v + m->nodes[i].chip - 1);
  /* Not as GL_ARRAY_BUFFER, where Verts go: to a place that says nothing about
   * what they are */
  GenBuffers(1, &m->sbo);
  BindBuffer(GL_COPY_WRITE_BUFFER, m->sbo);
  BufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)(sizeof *v * (size_t)n), v,
             GL_STATIC_DRAW);
  BindBuffer(GL_COPY_WRITE_BUFFER, 0);
  scene_free(&s);
  free(v);
  m->nchip = n;
  gfx_buf_bytes += sizeof *v * (size_t)n;
}
static void upload(Model *m) {
  int n = 0;
  Vert *v = NULL;
  for (int i = 1; i <= m->n; i++)
    if (m->nodes[i].nvert && m->nodes[i].type != 0x74) {
      m->nodes[i].vbase = n;
      n += m->nodes[i].nvert;
    }
  v = malloc(sizeof *v * (size_t)(n + 1));
  for (int i = 1; i <= m->n; i++)
    if (m->nodes[i].nvert && m->nodes[i].type != 0x74)
      memcpy(v + m->nodes[i].vbase, m->nodes[i].verts,
             sizeof *v * (size_t)m->nodes[i].nvert);
  GenBuffers(1, &m->vbo);
  BindBuffer(GL_ARRAY_BUFFER, m->vbo);
  BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof *v * (size_t)n), v,
             GL_STATIC_DRAW);
  m->nstatic = n;
  gfx_buf_bytes += sizeof *v * (size_t)n;
  free(v);

  if (m->like) { /* the clip that has the mesh for this one has it here too */
    Model *o = m->like;
    if (!o->vbo) upload(o);
    m->ibo = o->ibo;
    m->sbo = o->sbo;
    m->nindex = o->nindex;
    m->nchip = o->nchip;
    for (int i = 0, k = 0;
         (i = dss_next_skin(m, i)) && (k = dss_next_skin(o, k));) {
      m->nodes[i].vbase = o->nodes[k].vbase;
      m->nodes[i].chip = o->nodes[k].chip;
    }
    return;
  }
  u16 *x = NULL;
  n = 0;
  for (int i = 1; i <= m->n; i++) n += m->nodes[i].ncorner;
  if (!n) return;
  m->nindex = n;
  upload_skins(m);
  x = malloc(index_bytes(m));
  n = 0;
  gfx_buf_bytes += index_bytes(m);
  for (int i = 1; i <= m->n; i++) {
    Node *k = &m->nodes[i];
    if (!k->ncorner) continue;
    k->vbase = n;
    memcpy(x + n, k->index, sizeof *x * (size_t)k->ncorner);
    n += k->ncorner;
    if (!m->nchip) continue;
    u16 *y = x + m->nindex + k->vbase;
    for (int g = 0; g < k->ngroup; g++) {
      const Group *gr = &k->groups[g];
      for (int c = gr->first; c < gr->first + gr->count; c++)
        y[c] = (u16)(k->chip ? k->index[c] + gr->at + k->chip - 1 : 0);
    }
  }
  BindVertexArray(vao);
  GenBuffers(1, &m->ibo);
  BindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->ibo);
  BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)index_bytes(m), x,
             GL_STATIC_DRAW);
  free(x);
}
bool gfx_moves(const Model *m, const Node *skin) {
  if (!m->vbo) upload((Model *)m);
  return skin->chip;
}

/* bones: the first one in "rows"; nbones 0: not a skin that the chip moves */
typedef struct {
  u32 vbo, ibo;
  int first, count, at, points, bones, nbones;
  GLuint tex;
  m44 w;
  v3 light, dif, amb;
  int mode;
  Col over;
  float alpha, depth;
  bool decal;
} Draw;
static Draw *queue;
static int nqueue, capqueue;
static Vert *dyn;
static int ndyn, capdyn;
static Draw *queued(const Draw *d) {
  if (nqueue == capqueue) {
    capqueue = capqueue ? capqueue * 2 : 1024;
    queue = realloc(queue, sizeof *queue * (size_t)capqueue);
  }
  queue[nqueue] = *d;
  return &queue[nqueue++];
}
static float (*rows)[3][4];
static int nrows, caprows; /* the bones of all skins of this frame, as the
                              shader wants them */
static void more_dyn(int n) {
  if (ndyn + n > capdyn) {
    capdyn = (ndyn + n) * 2;
    dyn = realloc(dyn, sizeof *dyn * (size_t)capdyn);
  }
}

static v3 bgr(u32 c) {
  return V3((float)(c & 31) / 31.f, (float)((c >> 5) & 31) / 31.f,
            (float)((c >> 10) & 31) / 31.f);
}

static GLuint bound_vbo, bound_ibo;
static int bound_bones;
static const GLint *at3;
static float cut3, alpha3; /* at3: where the program in use has its values */
static void use3(int which) {
  if (at3 == prog[which].at) return;
  at3 = prog[which].at;
  UseProgram(prog[which].id);
  bound_vbo = 0;
  bound_bones = -1;
  UniformMatrix4fv(at3[uVP], 1, GL_FALSE, cam.vp.m);
  Uniform1f(at3[uCut], cut3);
  Uniform1f(at3[uAlpha], alpha3);
  for (GLuint i = 4; i < 10; i++)
    if (which == SKINS)
      EnableVertexAttribArray(i);
    else
      DisableVertexAttribArray(i);
}
static void cut_alpha(float cut, float alpha) {
  if (cut != cut3) Uniform1f(at3[uCut], cut3 = cut);
  if (alpha != alpha3) Uniform1f(at3[uAlpha], alpha3 = alpha);
}
static void submit(const Draw *d) {
  use3(d->nbones ? SKINS : PLAIN);
  GLuint b = d->vbo ? d->vbo : vbo_dyn;
  if (b != bound_vbo) {
    BindBuffer(GL_ARRAY_BUFFER, b);
    if (d->nbones)
      attrs_skin();
    else
      attrs3(0);
    bound_vbo = b;
  }
  if (d->nbones && d->bones != bound_bones) {
    Uniform4fv(at3[uBones], d->nbones * 3, rows[d->bones][0]);
    bound_bones = d->bones;
  }
  BindTexture(GL_TEXTURE_2D, d->tex);
  UniformMatrix4fv(at3[uW], 1, GL_FALSE, d->w.m);
  Uniform3f(at3[uL], d->light.x, d->light.y, d->light.z);
  Uniform3f(at3[uDif], d->dif.x, d->dif.y, d->dif.z);
  Uniform3f(at3[uAmb], d->amb.x, d->amb.y, d->amb.z);
  Uniform1i(at3[uMode], d->mode);
  Uniform4f(at3[uOver], d->over.r, d->over.g, d->over.b, d->over.a);
  if (d->ibo) { /* first is a place in the index list, and at the first of the
                   points that it counts from */
    if (d->ibo != bound_ibo) {
      BindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->ibo);
      bound_ibo = d->ibo;
    }
    DrawRangeElementsBaseVertex(
        GL_TRIANGLES, 0, (GLuint)d->points - 1, d->count, GL_UNSIGNED_SHORT,
        (void *)(sizeof(u16) * (size_t)d->first), d->at);
  } else
    DrawArrays(GL_TRIANGLES, d->first, d->count);
  gfx_draws++;
  gfx_tris += d->count / 3;
}

/* Draws are queued, so that translucent surfaces can go last, from back to
   front. What lies outside the view is not drawn, but it does ask for its
   textures: they should be loaded while a place opens, not when the camera
   turns to them. */
void gfx_scene(const Scene *s, const m34 *root, const SkinPose *poses,
               int nposes, const Col *overlay, float alpha) {
  Model *m = (Model *)s->model;
  if (!m->vbo) upload(m);
  for (int r = 0; r < m->nrender; r++) {
    int id = m->render[r];
    const Node *n = &m->nodes[id], *sh = &m->nodes[n->shape];
    if (!(s->vis[id] & NF_DRAW)) continue;
    if (sh->type == 0x75) {
      int f = (int)(s->time * sh->mfps);
      if (f < 0 || f >= sh->nitem) continue;
      sh = &m->nodes[sh->item[f]];
    }
    if (!sh->nvert) continue;
    Draw d = {0};
    m34 w;
    int base = ndyn;
    v3 mid;
    bool seen;
    if (sh->type == 0x74) {
      const SkinPose *sp = NULL;
      for (int i = 0; i < nposes; i++)
        if (poses[i].node == id) sp = &poses[i];
      if (!poses) continue;
      seen = sp != NULL;
      const bool moves = seen && !sp->pos;
      if (seen && !moves) more_dyn(sh->nvert);
      if (moves) {
        if (nrows + sh->nbone > caprows) {
          caprows = (nrows + sh->nbone) * 2;
          rows = realloc(rows, sizeof *rows * (size_t)caprows);
        }
        d.vbo = m->sbo;
        d.bones = nrows;
        d.nbones = sh->nbone;
        for (int i = 0; i < sh->nbone; i++) {
          const m34 *o =
              sp->bones ? &sp->bones[i] : &s->world[sh->bones[i].bone];
          const float r[3][4] = {{o->x.x, o->y.x, o->z.x, o->t.x},
                                 {o->x.y, o->y.y, o->z.y, o->t.y},
                                 {o->x.z, o->y.z, o->z.z, o->t.z}};
          memcpy(rows[nrows++], r, sizeof r);
        }
      } else
        for (int i = 0; seen && i < sh->nvert; i++) {
          Vert *v = &dyn[ndyn++];
          const int k = sh->point[i];
          *v = sh->verts[i];
          v->p = sp->pos[k];
          v->n = sp->nrm[k];
        }
      w = *root;
      mid = V3(0, 0, 1);
      d.ibo = m->ibo;
    } else {
      w = m_mul(root, &s->world[id]);
      seen = gfx_in_view(&w, sh->lo, sh->hi);
      d.vbo = m->vbo;
      base = sh->vbase;
      mid = mul(add(sh->lo, sh->hi), 0.5f);
    }
    if (!seen) {
      for (int g = 0; g < sh->ngroup; g++) {
        const Node *mt = dss_material(m, n->mat, sh->groups[g].mat, s->time);
        if (mt->type == 0x92 && sh->groups[g].count)
          tex_of(m, &m->nodes[mt - m->nodes]);
      }
      continue;
    }
    d.w = m44_from(&w);
    d.alpha = alpha;
    if (overlay) d.over = overlay[id];
    v3 l = V3(dot(w.x, cam.back), dot(w.y, cam.back), dot(w.z, cam.back));
    l = V3(clampf(l.x, -1, 1), clampf(l.y, -1, 1), clampf(l.z, -1, 1));
    v3 t = m_dir(&w, l);
    d.light = V3(dot(w.x, t), dot(w.y, t), dot(w.z, t));
    d.depth = dot(sub(m_pt(&w, mid), cam.eye), cam.back);
    for (int g = 0; g < sh->ngroup; g++) {
      const Group *gr = &sh->groups[g];
      const Node *mt = dss_material(m, n->mat, gr->mat, s->time);
      bool trans = alpha < 1;
      if (!gr->count) continue;
      d.first = base + gr->first;
      d.count = gr->count;
      d.mode = 0;
      if (d.nbones) {
        d.first = m->nindex + sh->vbase + gr->first;
        d.at = 0;
        d.points = m->nchip;
      } else if (d.ibo) {
        d.first = sh->vbase + gr->first;
        d.at = base + gr->at;
        d.points = gr->points;
      }
      if (mt->type == 0x92) {
        const TexEnt *e = tex_of(m, &m->nodes[mt - m->nodes]);
        d.tex = e->t.id;
        trans |= e->trans;
        d.dif = bgr(mt->difamb);
        d.amb = bgr(mt->difamb >> 16);
        if (sh->type == 0x70) d.mode = 1;
      } else {
        static const u16 debug[8] = {0x7fff, 0x001f, 0x03e0, 0x7c00,
                                     0x03ff, 0x7c1f, 0x7fe0, 0x3def};
        d.tex = white;
        d.amb = V3(0, 0, 0);
        d.dif = bgr(mt->type == 0x91 ? mt->colour : debug[mt - m->nodes & 7]);
      }
      Draw *q = queued(&d);
      if (!trans) q->depth = -1e9f;
    }
  }
}
/* A flat picture on the ground, such as a shadow: triangles in world space that
 * lie on surfaces of the scene. Their colours tint it. */
static int last_decal = -1; /* its place in the queue */
void gfx_decal(Tex t, const Vert *v, int n) {
  if (!t.id || n < 3) return;
  m34 id = m_id();
  more_dyn(n);
  memcpy(dyn + ndyn, v, sizeof *v * (size_t)n);
  /* the same picture again: one draw for both */
  if (last_decal >= 0 && queue[last_decal].tex == t.id &&
      queue[last_decal].first + queue[last_decal].count == ndyn) {
    queue[last_decal].count += n;
    ndyn += n;
    return;
  }
  last_decal = nqueue;
  queued(&(Draw){.first = ndyn,
                 .count = n,
                 .tex = t.id,
                 .w = m44_from(&id),
                 .mode = 1,
                 .alpha = 1,
                 .decal = true});
  ndyn += n;
}
bool gfx_see_through(const Model *m, const Node *mat) {
  Model *x = (Model *)m;
  return mat->type == 0x92 && tex_of(m, &x->nodes[mat - m->nodes])->trans;
}
bool gfx_solid(const Model *m, const Node *mat) {
  Model *x = (Model *)m;
  if (mat->type != 0x92) return true;
  const TexEnt *e = tex_of(m, &x->nodes[mat - m->nodes]);
  return !e->trans && !e->holes;
}
static int by_depth(const void *a, const void *b) {
  const Draw *x = *(const Draw *const *)a, *y = *(const Draw *const *)b;
  return x->depth != y->depth ? (x->depth < y->depth ? -1 : 1)
                              : (x < y ? -1 : x > y);
}
void gfx_flush3d(void) {
  static Draw **ord;
  static int cap;
  int nt = 0, nd = 0;
  if (nqueue > cap) {
    cap = capqueue;
    ord = realloc(ord, sizeof *ord * (size_t)cap);
  }
  BindVertexArray(vao);
  EnableVertexAttribArray(3);
  at3 = NULL;
  cut3 = 0.4f;
  alpha3 = 1;
  use3(PLAIN);
  Enable(GL_DEPTH_TEST);
  DepthFunc(GL_LEQUAL);
  Enable(GL_CULL_FACE);
  CullFace(GL_BACK);
  Disable(GL_BLEND);
  DepthMask(GL_TRUE);
  BindBuffer(GL_ARRAY_BUFFER, vbo_dyn);
  BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof *dyn * (size_t)ndyn), dyn,
             GL_STREAM_DRAW);
  bound_vbo = bound_ibo = 0;
  for (int i = 0; i < nqueue; i++) {
    if (queue[i].decal)
      nd++;
    else if (queue[i].depth == -1e9f)
      submit(&queue[i]);
    else
      ord[nt++] = &queue[i];
  }
  if (nd) { /* after everything solid and before everything translucent; they
               hide nothing themselves */
    Enable(GL_BLEND);
    BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    cut_alpha(0, 1);
    DepthMask(GL_FALSE);
    Disable(GL_CULL_FACE);
    Enable(GL_POLYGON_OFFSET_FILL);
    PolygonOffset(-1, -2);
    for (int i = 0; i < nqueue; i++)
      if (queue[i].decal) {
        BindTexture(GL_TEXTURE_2D, queue[i].tex);
        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        submit(&queue[i]);
      }
    Disable(GL_POLYGON_OFFSET_FILL);
    Enable(GL_CULL_FACE);
    DepthMask(GL_TRUE);
  }
  if (nt) {
    qsort(ord, (size_t)nt, sizeof *ord, by_depth);
    Enable(GL_BLEND);
    BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (int i = 0; i < nt; i++) {
      cut_alpha(0.01f, ord[i]->alpha);
      submit(ord[i]);
    }
  }
  use3(PLAIN);
  nqueue = ndyn = nrows = 0;
  last_decal = -1;
}

void gfx_line(v3 a, v3 b, Col c) {
  Vert v[2];
  memset(v, 0, sizeof v);
  v[0].p = a;
  v[1].p = b;
  for (int i = 0; i < 2; i++) {
    v[i].c[0] = (u8)(c.r * 255);
    v[i].c[1] = (u8)(c.g * 255);
    v[i].c[2] = (u8)(c.b * 255);
    v[i].c[3] = 255;
  }
  m34 id = m_id();
  m44 w = m44_from(&id);
  BindVertexArray(vao);
  at3 = NULL;
  cut3 = 0.01f;
  alpha3 = 1;
  use3(PLAIN);
  EnableVertexAttribArray(3);
  BindBuffer(GL_ARRAY_BUFFER, vbo_dyn);
  BufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STREAM_DRAW);
  attrs3(0);
  Disable(GL_BLEND);
  BindTexture(GL_TEXTURE_2D, white);
  UniformMatrix4fv(at3[uW], 1, GL_FALSE, w.m);
  Uniform1i(at3[uMode], 1);
  Uniform4f(at3[uOver], 0, 0, 0, 0);
  DrawArrays(GL_LINES, 0, 2);
}
void gfx_wire_box(const m34 *m, v3 lo, v3 hi, Col c) {
  v3 p[8];
  for (int i = 0; i < 8; i++)
    p[i] = m_pt(
        m, V3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z));
  for (int i = 0; i < 8; i++)
    for (int b = 1; b < 8; b <<= 1)
      if (!(i & b)) gfx_line(p[i], p[i | b], c);
}

/* ---- 2D ---- */

typedef struct {
  float x, y, u, v;
  u8 c[4];
} V2;
static V2 *b2;
static int nb2, capb2, scr_w, scr_h;
static float seen_y0, seen_y1;
static GLuint t2;
static bool in2d;
static struct {
  V2 *v;
  int n, cap, nrun, w, h;
  struct {
    GLuint tex;
    int n;
  } run[48];
  u32 atlas;
  bool on;
} kept;

static void flush_as(GLenum from,
                     GLenum to) { /* the program and its values are set */
  BindVertexArray(vao);
  DisableVertexAttribArray(3);
  Disable(GL_DEPTH_TEST);
  Disable(GL_CULL_FACE);
  Enable(GL_BLEND);
  BlendFunc(from, to);
  BindBuffer(GL_ARRAY_BUFFER, vbo_2d);
  BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof *b2 * (size_t)nb2), b2,
             GL_STREAM_DRAW);
  VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V2),
                      (const void *)offsetof(V2, x));
  VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V2),
                      (const void *)offsetof(V2, u));
  VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V2),
                      (const void *)offsetof(V2, c));
  DrawArrays(GL_TRIANGLES, 0, nb2);
  gfx_draws++;
  nb2 = 0;
}
static void flush2(void) { flush_as(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
void gfx_2d_end(void) {
  if (!nb2) return;
  if (kept.on && kept.nrun < COUNT(kept.run)) {
    if (kept.n + nb2 > kept.cap) {
      kept.cap = (kept.n + nb2) * 3 / 2;
      kept.v = realloc(kept.v, sizeof *b2 * (size_t)kept.cap);
    }
    memcpy(kept.v + kept.n, b2, sizeof *b2 * (size_t)nb2);
    kept.n += nb2;
    kept.run[kept.nrun].tex = t2;
    kept.run[kept.nrun++].n = nb2;
  }
  UseProgram(prog2);
  Uniform2f(uScreen, (float)scr_w, (float)scr_h);
  Uniform1i(uAtlas, t2 == atlas);
  BindTexture(GL_TEXTURE_2D, t2);
  flush2();
}
static void push2(float x, float y, float u, float v, Col c) {
  if (nb2 == capb2) {
    capb2 = capb2 ? capb2 * 2 : 4096;
    b2 = realloc(b2, sizeof *b2 * (size_t)capb2);
  }
#define B(f) (u8)(clampf(f, 0, 1) * 255 + 0.5f)
  b2[nb2++] = (V2){x, y, u, v, {B(c.r), B(c.g), B(c.b), B(c.a)}};
#undef B
}
static void quad2(float x0, float y0, float x1, float y1, float u0, float v0,
                  float u1, float v1, Col a, Col b, Col c, Col d) {
  push2(x0, y0, u0, v0, a);
  push2(x1, y0, u1, v0, b);
  push2(x1, y1, u1, v1, c);
  push2(x0, y0, u0, v0, a);
  push2(x1, y1, u1, v1, c);
  push2(x0, y1, u0, v1, d);
}
void gfx_2d_begin(int w, int h) {
  scr_w = w;
  scr_h = h;
  seen_y0 = 0;
  seen_y1 = (float)h;
  in2d = true;
  nb2 = 0;
  t2 = white;
  if (aa.open) { /* the finished scene */
    gfx_clock(GPU_SMOOTHING);
    const Col one = {1, 1, 1, 1};
    aa.open = false;
    BindFramebuffer(GL_FRAMEBUFFER, 0);
    Viewport(0, 0, w, h);
    Disable(GL_SCISSOR_TEST);
    UseProgram(prog_fxaa);
    Uniform2f(uFxaaScreen, (float)w, (float)h);
    Uniform2f(uFxaaStep, 1 / (float)w, 1 / (float)h);
    BindTexture(GL_TEXTURE_2D, aa.tex);
    quad2(0, 0, (float)w, (float)h, 0, 1, 1, 0, one, one, one, one);
    flush2();
  }
  gfx_clock(GPU_INTERFACE);
  if (aa_mode != AA_OFF)
    Enable(GL_MULTISAMPLE); /* for models in the interface; the scene is done */
}
static void use2(GLuint t) {
  if (t != t2) {
    gfx_2d_end();
    t2 = t;
  }
}
void gfx_2d_keep(bool on) {
  gfx_2d_end();
  if (on) {
    kept.n = kept.nrun = 0;
    kept.w = scr_w;
    kept.h = scr_h;
    kept.atlas = atlas_age;
  }
  kept.on = on;
}
bool gfx_2d_again(void) {
  if (!kept.nrun || kept.nrun == COUNT(kept.run) || kept.w != scr_w ||
      kept.h != scr_h || kept.atlas != atlas_age)
    return false; /* the letters may be somewhere else now */
  const V2 *v = kept.v;
  for (int i = 0; i < kept.nrun; i++) {
    const int n = kept.run[i].n;
    use2(kept.run[i].tex);
    if (nb2 + n > capb2) {
      capb2 = nb2 + n;
      b2 = realloc(b2, sizeof *b2 * (size_t)capb2);
    }
    memcpy(b2 + nb2, v, sizeof *v * (size_t)n);
    nb2 += n;
    v += n;
  }
  return true;
}
void gfx_quad(float x0, float y0, float x1, float y1, Col c) {
  use2(white);
  quad2(x0, y0, x1, y1, 0, 0, 1, 1, c, c, c, c);
}
void gfx_quad4(float x0, float y0, float x1, float y1, Col a, Col b, Col c,
               Col d) {
  use2(white);
  quad2(x0, y0, x1, y1, 0, 0, 1, 1, a, b, c, d);
}
void gfx_tri2(float x0, float y0, float x1, float y1, float x2, float y2,
              Col c) {
  use2(white);
  push2(x0, y0, 0, 0, c);
  push2(x1, y1, 0, 0, c);
  push2(x2, y2, 0, 0, c);
}
void gfx_image(Tex t, float x0, float y0, float x1, float y1, Col c) {
  use2(t.id);
  quad2(x0, y0, x1, y1, 0, 0, 1, 1, c, c, c, c);
}
void gfx_glyph(float x0, float y0, float x1, float y1, float u0, float v0,
               float u1, float v1, Col c) {
  use2(atlas);
  quad2(x0, y0, x1, y1, u0, v0, u1, v1, c, c, c, c);
}
void gfx_scissor(float x0, float y0, float x1, float y1) {
  gfx_2d_end();
  seen_y0 = 0;
  seen_y1 = (float)scr_h;
  if (x1 <= x0) {
    Disable(GL_SCISSOR_TEST);
    return;
  }
  seen_y0 = y0;
  seen_y1 = y1;
  const int l = (int)floorf(x0), t = (int)floorf(y0), r = (int)ceilf(x1),
            b = (int)ceilf(y1); /* also the pixels that the edge only touches:
                                   they are smoothed */
  Enable(GL_SCISSOR_TEST);
  Scissor(l, scr_h - b, r - l, b - t);
}

bool gfx_shows(float y0, float y1) { return y1 > seen_y0 && y0 < seen_y1; }

/* ---- 3D inside the interface ---- */

void gfx_view_begin(float x0, float y0, float x1, float y1) {
  gfx_2d_end();
  const int x = (int)x0, y = scr_h - (int)y1, w = (int)(x1 - x0),
            h = (int)(y1 - y0);
  Viewport(x, y, w, h);
  Enable(GL_SCISSOR_TEST);
  Scissor(x, y, w, h);
  DepthMask(GL_TRUE);
  Clear(GL_DEPTH_BUFFER_BIT);
}
void gfx_view_end(void) {
  Disable(GL_SCISSOR_TEST);
  Viewport(0, 0, scr_w, scr_h);
}

/* ---- the clock of the graphics chip ---- */

/* The answer to a question must not be waited for, or the processor would stand
 * still until the picture is finished. So there are some questions on the way.
 */
static struct {
  GLuint id[64];
  struct {
    int part;
    u32 frame;
  } of[64];
  u32 asked, answered, frame;
  int part;
  bool on, whole;
} clk = {.part = GPU_NOTHING};
void gfx_clocks(bool on, bool whole_window) {
  if (on && !clk.id[0]) GenQueries(COUNT(clk.id), clk.id);
  clk.on = on;
  clk.whole = whole_window;
  clk.answered = clk.asked;
}
void gfx_clock(int part) {
  if (!clk.on) return;
  if (clk.whole && part > GPU_BLUR) part = GPU_SCENE;
  if (part != clk.part) {
    gfx_2d_end();
    if (clk.part >= 0) EndQuery(GL_TIME_ELAPSED);
    clk.part = GPU_NOTHING;
    const u32 i = clk.asked % COUNT(clk.id);
    if (part >= 0 && clk.asked - clk.answered < COUNT(clk.id)) {
      BeginQuery(GL_TIME_ELAPSED, clk.id[i]);
      clk.of[i].part = clk.part = part;
      clk.of[i].frame = clk.frame;
      clk.asked++;
    }
  }
  if (part < 0) clk.frame++;
}
int gfx_clock_answer(float *ms, u32 *ago) {
  if (clk.answered == clk.asked) return -1;
  const u32 i = clk.answered % COUNT(clk.id);
  GLint there = 0;
  GetQueryObjectiv(clk.id[i], GL_QUERY_RESULT_AVAILABLE, &there);
  if (!there) return -1;
  GLuint64 ns = 0;
  GetQueryObjectui64v(clk.id[i], GL_QUERY_RESULT, &ns);
  clk.answered++;
  *ms = (float)((double)ns * 1e-6);
  *ago = clk.frame - clk.of[i].frame;
  return clk.of[i].part;
}

/* ---- blur ---- */

/* A wide blur of all pixels of the window is far too much work for a small
   graphics chip. But nobody can see a detail behind it, so the scene is drawn
   with SCENE_H lines, made smaller by SHRINK, blurred there, and only then
   stretched over the window. Both changes of size blur a little too, which is
   known and left out of the rest. All this comes before gfx_begin(): chips that
   work in tiles, like those of phones, must not leave the window in the middle.
 */
enum { SCENE_H = 360, SHRINK = 4, SMALL_H = SCENE_H / SHRINK };
/* the scene, and two small pictures with the width w */
static struct {
  GLuint fb[3], tex[3], depth;
  int w;
  bool broken;
} bl;
static size_t blur_bytes(void) {
  return (size_t)bl.w * SMALL_H * (SHRINK * SHRINK * 8 + 2 * 4);
}
void gfx_blur_free(void) {
  if (!bl.w) return;
  DeleteFramebuffers(3, bl.fb);
  DeleteTextures(3, bl.tex);
  DeleteRenderbuffers(1, &bl.depth);
  gfx_ntex -= 3;
  gfx_tex_bytes -= blur_bytes();
  bl.w = 0;
}
bool gfx_blur_begin(int w, int h, Col c) {
  const int sw =
      clampi((int)((float)SMALL_H * (float)w / (float)h + 0.5f), 4, 512);
  if (bl.broken) return false;
  gfx_clock(GPU_BLUR);
  if (sw != bl.w) {
    gfx_blur_free();
    bl.w = sw;
    GenFramebuffers(3, bl.fb);
    GenRenderbuffers(1, &bl.depth);
    BindRenderbuffer(GL_RENDERBUFFER, bl.depth);
    RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, sw * SHRINK,
                        SCENE_H);
    gfx_ntex += 3;
    gfx_tex_bytes += blur_bytes();
    for (int i = 0; i < 3; i++) {
      bl.tex[i] = i ? plain_texture(sw, SMALL_H, NULL)
                    : plain_texture(sw * SHRINK, SCENE_H, NULL);
      BindFramebuffer(GL_FRAMEBUFFER, bl.fb[i]);
      FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           bl.tex[i], 0);
      if (!i)
        FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                GL_RENDERBUFFER, bl.depth);
      bl.broken |=
          CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
    }
    if (bl.broken) {
      wf_log(
          "warning: no blur, this graphics driver cannot draw into a picture");
      gfx_blur_free();
      return false;
    }
  }
  BindFramebuffer(GL_FRAMEBUFFER, bl.fb[0]);
  Viewport(0, 0, sw * SHRINK, SCENE_H);
  Disable(GL_SCISSOR_TEST);
  DepthMask(GL_TRUE);
  ClearColor(c.r, c.g, c.b, 1);
  Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  return true;
}
void gfx_blur_end(float soft) {
  const float sw = (float)bl.w, sh = SMALL_H, sigma = soft * SCENE_H;
  nb2 = 0;
  Viewport(0, 0, bl.w, SMALL_H);
  /* smaller: the mean of 4 x 4 pixels. Between two pixels the chip takes the
   * mean of both, so four looks are enough. */
  BindFramebuffer(GL_FRAMEBUFFER, bl.fb[1]);
  ClearColor(0, 0, 0, 1);
  Clear(GL_COLOR_BUFFER_BIT);
  UseProgram(prog2);
  Uniform2f(uScreen, sw, sh);
  Uniform1i(uAtlas, 0);
  BindTexture(GL_TEXTURE_2D, bl.tex[0]);
  for (int i = 0; i < 4; i++) {
    const float x = (i & 1 ? 1.f : -1.f) / (sw * SHRINK),
                y = (i & 2 ? 1.f : -1.f) / SCENE_H, w = (i ? 64 : 63) / 255.f;
    const Col c = {w, w, w, 1};
    quad2(0, 0, sw, sh, x, 1 + y, 1 + x, y, c, c, c, c);
  }
  flush_as(GL_ONE, GL_ONE);
  const float done = (SHRINK * SHRINK - 1) / 12.f + SHRINK * SHRINK / 6.f,
              left =
                  sqrtf(fmaxf(sigma * sigma - done, 0)) /
                  SHRINK; /* what making it smaller and larger blurs already */
  for (int i = 0; i < 2; i++) { /* sideways, then up and down */
    const Col one = {1, 1, 1, 1};
    BindFramebuffer(GL_FRAMEBUFFER, bl.fb[2 - i]);
    UseProgram(prog_blur);
    Uniform2f(uBlurScreen, sw, sh);
    Uniform2f(uStep, i ? 0 : 1 / sw, i ? 1 / sh : 0);
    Uniform1f(uSigma, left);
    BindTexture(GL_TEXTURE_2D, bl.tex[1 + i]);
    quad2(0, 0, sw, sh, 0, 1, 1, 0, one, one, one, one);
    flush2();
  }
}
void gfx_blur_lay(int w, int h, float alpha) {
  const Col c = {1, 1, 1, alpha};
  if (!clk.whole) gfx_clock(GPU_BLUR);
  nb2 = 0;
  UseProgram(prog2);
  Uniform2f(uScreen, (float)w, (float)h);
  Uniform1i(uAtlas, 0);
  BindTexture(GL_TEXTURE_2D, bl.tex[1]);
  quad2(0, 0, (float)w, (float)h, 0, 1, 1, 0, c, c, c, c);
  flush2();
}

static void png_out(void *ctx, void *data, int n) {
  SDL_WriteIO(ctx, data, (size_t)n);
}
bool gfx_screenshot(const char *path, int w, int h) {
  u8 *p = malloc((size_t)w * (size_t)h * 3),
     *q = malloc((size_t)w * (size_t)h * 3);
  ReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, p);
  for (int y = 0; y < h; y++)
    memcpy(q + y * w * 3, p + (h - 1 - y) * w * 3, (size_t)w * 3);
  SDL_IOStream *io = SDL_IOFromFile(path, "wb");
  bool ok = io && stbi_write_png_to_func(png_out, io, w, h, 3, q, w * 3);
  if (io) SDL_CloseIO(io);
  free(p);
  free(q);
  return ok;
}
