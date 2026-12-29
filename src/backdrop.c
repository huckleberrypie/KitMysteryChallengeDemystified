/* The place behind the menus. Menus always stand in a real place of the game: a
   model that the screen file names, or the area that Kit has just left. */
#include "ui.h"
#include <SDL3/SDL.h>

/* model: empty for a captured area */
static struct {
  Scene s;
  bool on;
  char model[96];
  v3 eye, at, eye_to, at_to;
  float proj[16];
  Col clear;
  double t;
  Cam cam;
  float blur, blur_to;
} bd;

void backdrop_shot(v3 eye, v3 at, bool cut) {
  bd.eye_to = eye;
  bd.at_to = at;
  if (cut) {
    bd.eye = eye;
    bd.at = at;
  }
}
void backdrop_blur(float to, bool cut) {
  bd.blur_to = to;
  if (cut) bd.blur = to;
}
void backdrop_capture(void) {
  if (bd.on) scene_free(&bd.s);
  backdrop_blur(0, true);
  bd.s = G.scene;
  memset(&G.scene, 0, sizeof G.scene);
  bd.on = true;
  bd.model[0] = 0;
  memcpy(bd.proj, G.proj, sizeof bd.proj);
  bd.clear = G.clear;
  bd.t = G.time;
  backdrop_shot(G.cam.m.t, sub(G.cam.m.t, mul(G.cam.m.z, 4)), true);
}
void backdrop_place(const char *model, const char *camera, const char *hide,
                    v3 eye, v3 at) {
  if (bd.on && !strcmp(bd.model, model)) return;
  const char *f = strrchr(model, '/');
  char dir[96];
  if (!f) {
    wf_log("warning: backdrop %s: write folder/file.dss", model);
    return;
  }
  snprintf(dir, sizeof dir, "%.*s", (int)(f - model), model);
  const Model *m = dss_load(dir, f + 1);
  if (!m) return;
  if (bd.on) scene_free(&bd.s);
  scene_init(&bd.s, m);
  bd.on = true;
  snprintf(bd.model, sizeof bd.model, "%s", model);
  bd.clear = (Col){0.02f, 0.015f, 0.01f, 1};
  bd.t = 0;
  size_t l = strlen(hide);
  if (l)
    for (int i = 0; i < m->nrender; i++)
      if (!strncmp(m->nodes[m->render[i]].name, hide, l))
        scene_mark(&bd.s, m->render[i], 0, NF_DRAW);
  int c = dss_find(m, camera);
  if (c)
    memcpy(bd.proj, m->nodes[c].proj, sizeof bd.proj);
  else
    wf_log("warning: backdrop %s has no camera %s", model, camera);
  backdrop_shot(eye, at, true);
  bd.blur = -1;
  gfx_sweep();
}
void backdrop_drop(void) {
  if (bd.on) scene_free(&bd.s);
  bd.on = false;
  gfx_blur_free();
}
void backdrop_draw(int w, int h, float dt) {
  if (!bd.on) {
    gfx_begin(w, h, (Col){0.03f, 0.02f, 0.015f, 1});
    return;
  }
  float k = 1 - expf(-dt * 2.4f);
  bd.eye = mix(bd.eye, bd.eye_to, k);
  bd.at = mix(bd.at, bd.at_to, k);
  bd.t += dt;
  if (bd.blur < 0) bd.blur = bd.blur_to; /* the place has just been loaded */
  bd.blur = bd.blur_to + (bd.blur - bd.blur_to) * (1 - k);
  if (bd.blur < 0.5f && bd.blur_to <= 0) {
    bd.blur = 0;
    gfx_blur_free();
  }
  v3 e = bd.eye;
  /* breathes a little */
  if (bd.model[0]) {
    e.x += sinf((float)bd.t * 0.23f) * 0.05f;
    e.z += sinf((float)bd.t * 0.31f) * 0.03f;
  }
  m34 m;
  m.t = e;
  m.z = norm(sub(e, bd.at));
  m.x = norm(cross(V3(0, 0, 1), m.z));
  m.y = cross(m.z, m.x);
  gfx_camera(&bd.cam, &m, bd.proj, (float)w / (float)h, 0);
  gfx_set_camera(&bd.cam);
  bd.s.cam_right = m.x;
  bd.s.cam_up = m.y;
  bd.s.cam_back = m.z;
  m34 id = m_id();
  scene_eval(&bd.s, bd.t);
  const float veil = clampf(
      bd.blur / 6, 0,
      1); /* a little blur is the sharp picture with a blurred one over it */
  const bool soft = bd.blur > 0 && gfx_blur_begin(w, h, bd.clear);
  if (soft) {
    gfx_scene(&bd.s, &id, NULL, 0, NULL, 1);
    gfx_flush3d();
    gfx_blur_end(fmaxf(bd.blur, 6) / UI_HIGH);
  }
  gfx_begin(w, h, bd.clear);
  if (!soft || veil < 1) {
    gfx_scene(&bd.s, &id, NULL, 0, NULL, 1);
    gfx_flush3d();
  }
  if (soft) gfx_blur_lay(w, h, veil);
}
