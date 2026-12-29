/* Renderer. OpenGL 3.3 core is private to gfx.c, so another backend only has to
 * replace that file. */
#ifndef GFX_H
#define GFX_H
#include "dss.h"

typedef struct {
  m44 proj, view, vp;
  v3 eye, right, up, back;
  float px, py, znear, zfar;
} Cam;
/* of every skin vertex, scene space. pos NULL: the graphics chip moves them,
 * with these bones, or with those of the scene if they are NULL too */
typedef struct {
  int node;
  v3 *pos, *nrm;
  const m34 *bones;
} SkinPose;
typedef struct {
  float r, g, b, a;
} Col;
/* exact: see gfx_texture_exact */
typedef struct {
  u32 id;
  int w, h;
  bool exact;
} Tex;

bool gfx_init(void *(*getproc)(const char *));
enum { AA_OFF, AA_FXAA, AA_MSAA };
void gfx_antialias(int mode);
void gfx_begin(int w, int h, Col clear);
void gfx_camera(Cam *c, const m34 *world, const float proj[16], float aspect,
                float nearest); /* world matrix of a camera node; nearest: the
                                   near plane at most, 0 leaves it as it is */
void gfx_set_camera(const Cam *c);
bool gfx_in_view(const m34 *w, v3 lo,
                 v3 hi); /* false if the box, placed by w, is completely outside
                            of what the camera shows */
/* overlay: one colour per node (alpha = strength), or NULL. The translucent
 * parts are queued for gfx_flush3d. */
void gfx_scene(const Scene *s, const m34 *root, const SkinPose *poses,
               int nposes, const Col *overlay, float alpha);
bool gfx_moves(
    const Model *m,
    const Node *skin); /* whether the graphics chip can move this one, so that
                          nobody has to work out its points */
extern bool gfx_cpu_skins; /* set before gfx_init: it is never asked to */
void gfx_decal(Tex t, const Vert *v,
               int n); /* a picture on the ground; queued as well */
bool gfx_see_through(const Model *m, const Node *mat);
bool gfx_solid(const Model *m, const Node *mat); /* neither translucent nor full
                                                    of holes, such as leaves */
void gfx_flush3d(void);
void gfx_wire_box(const m34 *m, v3 lo, v3 hi, Col c);
void gfx_line(v3 a, v3 b, Col c);
void gfx_filter(bool smooth);
Tex gfx_texture(const u8 *rgba, int w, int h, bool smooth);
Tex gfx_texture_exact(const u8 *rgba, int w,
                      int h); /* for pictures that are shown pixel by pixel:
                                 without smaller versions */
void gfx_texture_free(Tex t); /* not between a draw with it and gfx_2d_end */
/* What is drawn between begin and end goes into a small picture, and is
 * blurred. All this has to happen before gfx_begin(). soft: how far, as a part
 * of the height. False if this system cannot do it. */
bool gfx_blur_begin(int w, int h, Col clear);
void gfx_blur_end(float soft);
void gfx_blur_lay(int w, int h,
                  float alpha); /* over the window; 1 hides what was there */
void gfx_blur_free(void);
u8 *dstex_decode(const char *path, int *w, int *h,
                 bool *translucent); /* a file of the game */
u8 *dstex_pixels(u8 *file, size_t n, int *w, int *h,
                 bool *translucent); /* frees the file, which may be NULL */

/* Between gfx_2d_begin and gfx_2d_end: what is drawn in 3D goes into this part
 * of the window, in pixels from the top left corner. */
void gfx_view_begin(float x0, float y0, float x1, float y1);
void gfx_view_end(void);

/* 2D, in pixels from the top left corner */
void gfx_2d_begin(int w, int h);
void gfx_quad(float x0, float y0, float x1, float y1, Col c);
void gfx_quad4(float x0, float y0, float x1, float y1, Col tl, Col tr, Col br,
               Col bl);
void gfx_tri2(float x0, float y0, float x1, float y1, float x2, float y2,
              Col c);
void gfx_image(Tex t, float x0, float y0, float x1, float y1, Col c);
void gfx_glyph(float x0, float y0, float x1, float y1, float u0, float v0,
               float u1, float v1, Col c);
void gfx_atlas_update(int x, int y, int w, int h,
                      const u8 *a8); /* 2048 x 2048 glyph atlas */
void gfx_atlas_clear(void);
void gfx_scissor(float x0, float y0, float x1,
                 float y1); /* x1 <= x0 turns it off */
bool gfx_shows(
    float y0,
    float y1); /* whether something between these heights can be seen */
void gfx_2d_end(void);
bool gfx_screenshot(const char *path, int w, int h);
/* For numbers that change a few times a second only: what is drawn in 2D
 * between keep(true) and keep(false) is remembered, and gfx_2d_again() draws it
 * once more. False if it has to be made anew. */
void gfx_2d_keep(bool on);
bool gfx_2d_again(void);
/* How long the graphics chip works, for prof.c. From gfx_clock(part) on, all
 * work counts for that part. The answers come some frames later. */
enum {
  GPU_NOTHING = -1,
  GPU_SCENE,
  GPU_BLUR,
  GPU_SMOOTHING,
  GPU_INTERFACE,
  GPU_PROFILER,
  GPU_PARTS
};
void gfx_clocks(bool on,
                bool whole_window); /* whole_window: see System in ui.h; all but
                                       the blur counts for GPU_SCENE then */
void gfx_clock(int part);           /* GPU_NOTHING at the end of a frame */
int gfx_clock_answer(float *ms,
                     u32 *ago); /* the part, or -1 if there is no answer yet;
                                   ago: 1 for the frame that has just ended */
void gfx_sweep(void);   /* frees the models that no scene shows, with their
                           textures and vertices */
void gfx_forget(void);  /* the same, but gfx_keep does not count */
extern size_t gfx_keep; /* they stay as long as all models, textures and
                           vertices together need no more than this many bytes;
                           the ones that were left first go first */
extern int gfx_draws, gfx_tris, gfx_ntex;
extern size_t gfx_tex_bytes,
    gfx_buf_bytes; /* of the last frame; all that exist now */
#endif
