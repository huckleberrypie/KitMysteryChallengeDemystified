/* The game's side of the interface: which screen answers for which movie, the
   layers over the running area, and the functions and data that the files in
   ui/ can use. How the screens look is not decided here. */
#include "ui.h"
#include "gui.h"
#include "console.h"
#include "mods.h"
#include "sound.h"
#include "achieve.h"
#include <SDL3/SDL.h>

Options opt = {.music = 4,
               .sound = 7,
               .smooth_sound = true,
               .text_speed = 1,
               .controls = MODERN_CLICKS,
               .mouse_speed = 5,
               .highlight = true,
               .vsync = true,
               .hints = true,
               .window_w = 1280,
               .window_h = 720,
               .antialias = AA_MSAA,
               .ui_scale = 100};
System sys = {.window = true, .mouse = true};
bool ui_quit, ui_keyboard, ui_restart;

static const char *const AREA_NAMES[] = {
    "Attic",
    "BackYard",
    "Bedroom_Charlies",
    "Bedroom_Nurses",
    "Bedroom_Parents",
    "Bedroom_Stirling",
    "ButcherShop",
    "Diningroom",
    "Downtown",
    "FrontYard",
    "GeneralStore",
    "Hallway",
    "HoboJungle",
    "Livingroom",
    "MrHugosBlock",
    "RogerStreet",
    "RuthieStreet",
    "School_Class",
    "School_Hall",
    "School_Outside",
    "School_Stage",
    "SleepingPorch",
    "Testroom",
    "Testroom2"}; /* in the scripts' spelling */
int area_count(void) { return COUNT(AREA_NAMES) + mods_areas(); }
const char *area_at(int i) {
  return i < COUNT(AREA_NAMES) ? AREA_NAMES[i]
                               : mods_area(i - COUNT(AREA_NAMES))->name;
}
int area_by_name(const char *n) {
  for (int i = 0; i < area_count(); i++)
    if (!SDL_strcasecmp(area_at(i), n)) return i;
  return -1;
}

/* layer[0] is the screen of the movie; during MainGame.sdf it is the HUD. Those
   above it were opened by the player: they pause the area, take all input and
   close again without the scripts noticing. */
static View *layer[6];
static char layer_id[6][32];
static int nlayer;
static char movie[64];
static bool in_game;
static struct {
  char area[64], entry[64], player[32], mystery[32];
  bool on;
} boot;
static char later[32], lost_area[64], lost_mods[300];
static bool lost_save; /* a screen to open over the next main menu; a place that
                          is not there, and the packages it may belong to */

#define NUM(k, v) (lua_pushnumber(L0, v), lua_setfield(L0, -2, k))
#define FLAG(k, v) (lua_pushboolean(L0, v), lua_setfield(L0, -2, k))

/* ---- requests of the screen files ---- */

/* The functions of the table ui only note what is wanted. It is done after the
   handler has returned, because finishing a movie resumes the game's scripts
   and closes the screen that is just running. */
typedef enum {
  R_FINISH,
  R_OPEN,
  R_CLOSE,
  R_LEAVE,
  R_BACK,
  R_CALL,
  R_VISIT,
  R_FOCUS,
  R_QUIT,
  R_HOME,
  R_MODS
} Want;
typedef struct {
  Want what;
  bool nil;
  char a[256], b[64];
  int n;
} Request;
static char
    new_mods[MODS * 32]; /* for R_MODS, which is too long for a request */
static Request todo[16];
static int ntodo;

static int want(lua_State *L, Want w) {
  if (ntodo == COUNT(todo))
    return luaL_error(L, "too many ui requests at once");
  Request *r = &todo[ntodo++];
  *r = (Request){.what = w, .nil = lua_isnoneornil(L, 1)};
  const char *a = lua_tostring(L, 1), *b = lua_tostring(L, 2);
  snprintf(r->a, sizeof r->a, "%s", a ? a : "");
  snprintf(r->b, sizeof r->b, "%s", b ? b : "");
  r->n = (int)lua_tonumber(L, 3);
  return 0;
}
static int u_finish(lua_State *L) { return want(L, R_FINISH); }
static int u_open(lua_State *L) {
  const char *id = luaL_checkstring(L, 1);
  if (!gui_has(id)) return luaL_error(L, "there is no screen \"%s\"", id);
  return want(L, R_OPEN);
}
static int u_close(lua_State *L) { return want(L, R_CLOSE); }
static int u_leave(lua_State *L) { return want(L, R_LEAVE); }
static int u_back(lua_State *L) { return want(L, R_BACK); }
static int u_call(lua_State *L) {
  luaL_checkstring(L, 1);
  return want(L, R_CALL);
}
static int u_visit(lua_State *L) {
  luaL_checkstring(L, 1);
  return want(L, R_VISIT);
}
static int u_focus(lua_State *L) {
  luaL_checkstring(L, 1);
  return want(L, R_FOCUS);
}
static int u_quit(lua_State *L) { return want(L, R_QUIT); }
static int u_go_home(lua_State *L) { return want(L, R_HOME); }
static int u_use_mods(lua_State *L) {
  snprintf(new_mods, sizeof new_mods, "%s", luaL_checkstring(L, 1));
  return want(L, R_MODS);
}

static void close_top(void) {
  if (nlayer > 1) gui_close(layer[--nlayer]);
  if (nlayer < 2) G.paused = false;
}
static void close_layers(void) {
  while (nlayer > 1) close_top();
}
static void open_layer(const char *id) {
  if (!nlayer || nlayer == COUNT(layer)) return;
  View *v = gui_open(id);
  if (!v) {
    wf_log("warning: there is no screen %s", id);
    return;
  }
  snprintf(layer_id[nlayer], sizeof layer_id[0], "%s", id);
  layer[nlayer++] = v;
  if (in_game) G.paused = true;
}
static void finish(const char *next) { /* the movie is over; main.lua goes on */
  if (next) lv_set_str("StateNext", next);
  while (nlayer) gui_close(layer[--nlayer]);
  lv_set_num("ExitFlash", 1);
  movie[0] = 0;
  G.paused = false;
  script_wake(W_SCREEN);
}
static bool in_control(void) { return G.phase == PH_RUN && !t_cb.active; }
static void set_mystery(const char *m) {
  if (mods_case_find(m))
    lv_set_str("Number_Mystery", m);
  else
    lv_set_num("Number_Mystery", clampi(SDL_atoi(m), 1, 6));
}
static void go_area(const char *a, const char *e, const char *m,
                    const char *p) {
  set_mystery(m ? m : lv_str("Number_Mystery"));
  lv_set_str("AreaNext", a);
  lv_set_str("EntryNext", e);
  if (p) lv_set_str("PlayerActor", p);
  G.have_saved = false;
  if (in_game) {
    close_layers();
    area_abort();
    lv_set_str("StateNext", "MainGame");
    lv_set_num("ExitFlash", 1);
  } else
    finish("MainGame");
}
void screen_goto(const char *a, const char *e, const char *m) {
  char b[64], c[64];
  snprintf(b, sizeof b, "%s", a);
  snprintf(c, sizeof c, "%s", e);
  go_area(b, c, m, NULL);
}

static void handle(const Request *r) {
  const char *next = r->nil ? NULL : r->a;
  switch (r->what) {
    case R_FINISH:
      if (!in_game) finish(next);
      break;
    case R_OPEN:
      open_layer(r->a);
      break;
    case R_CLOSE:
      close_top();
      break;
    case R_LEAVE:
      if (nlayer > 1)
        close_top();
      else if (!in_game)
        finish(next);
      break;
    case R_BACK:
      if (nlayer && !gui_back(layer[nlayer - 1]))
        handle(&(Request){.what = R_LEAVE, .nil = true});
      break;
    case R_CALL:
      close_layers();
      if (in_control()) script_eval(r->a);
      break; /* the game's own functions, so the area is saved and restored as
                in the original */
    case R_VISIT: {
      char m[8];
      snprintf(m, sizeof m, "%d", clampi(r->n, 1, 6));
      opt.visiting = true;
      go_area(r->a, r->b, m, NULL);
      break;
    }
    case R_FOCUS:
      if (nlayer) gui_focus(layer[nlayer - 1], r->a);
      break;
    case R_QUIT:
      ui_quit = true;
      break;
    case R_HOME: {
      const ModCase *c = mods_case_find(lv_str("Number_Mystery"));
      go_area(c ? c->area : "FrontYard", c ? c->entry : "Entry01", NULL, NULL);
      break;
    }
    case R_MODS:
      mods_choose(new_mods);
      settings_save();
      snprintf(later, sizeof later, "mods");
      ui_restart = true;
      break;
  }
}
/* a request can add others, ui.back() for example */
static void work(void) {
  for (int i = 0; i < ntodo; i++) {
    Request r = todo[i];
    handle(&r);
  }
  ntodo = 0;
}

/* ---- functions that answer at once ---- */

static int u_layered(lua_State *L) {
  lua_pushboolean(L, in_game);
  return 1;
}
static int u_log(lua_State *L) {
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  for (int i = 0; i < dialog_log_count(); i++) {
    luaL_addstring(&b, dialog_log_line(i));
    luaL_addstring(&b, "\n\n");
  }
  luaL_pushresult(&b);
  return 1;
}
static int u_capture(lua_State *L) { /* runs a function and returns the notes it
                                        would have shown */
  static char text[4096];
  luaL_checktype(L, 1, LUA_TFUNCTION);
  lua_settop(L, 1);
  dialog_capture(text, sizeof text);
  int r = lua_pcall(L, 0, 0, 0);
  dialog_capture(NULL, 0);
  if (r) return lua_error(L);
  lua_pushstring(L, text);
  return 1;
}
static int u_toast(lua_State *L) {
  toast(luaL_checkstring(L, 1));
  return 0;
}
/* a new case starts at its own place */
static int u_forget_place(lua_State *L) {
  (void)L;
  G.have_saved = false;
  return 0;
}
static int u_play_unsaved(lua_State *L) {
  (void)L;
  opt.unsaved = true;
  return 0;
}
static int u_save_path(lua_State *L) {
  lua_pushstring(
      L, slot_path(lua_isnoneornil(L, 1) ? -1 : (int)luaL_checknumber(L, 1)));
  return 1;
}
static int u_keyboard(lua_State *L) {
  if (lua_toboolean(L, 1)) ui_keyboard = true;
  lua_pushboolean(L, SDL_HasScreenKeyboardSupport());
  return 1;
}
/* a damaged one is as good as none */
static int u_picture(lua_State *L) {
  const char *f = luaL_checkstring(L, 1);
  char file[200];
  snprintf(file, sizeof file, "%.*s", (int)strcspn(f, "#"), f);
  Tex t =
      *file && (vfs_exists(file) || gui_there(file)) ? ui_image(f) : (Tex){0};
  lua_pushboolean(L, t.id != 0);
  lua_pushnumber(L, t.w);
  lua_pushnumber(L, t.h);
  return 3;
}
/* The mysteries of packages: how far one is, and forgetting it, so that it
 * begins anew */
static const ModCase *want_case(lua_State *L) {
  const ModCase *c = mods_case_find(luaL_checkstring(L, 1));
  if (!c) luaL_error(L, "there is no mystery %s", lua_tostring(L, 1));
  return c;
}
static int u_case_state(lua_State *L) {
  lua_pushstring(
      L, (const char *const[]){"new", "begun",
                               "solved"}[slot_state(want_case(L)->slot)]);
  return 1;
}
static int u_case_forget(lua_State *L) {
  slot_erase(want_case(L)->slot);
  return 0;
}
static int u_icon(lua_State *L) { /* the letter that stands for a picture */
  const char *src = luaL_checkstring(L, 1);
  static char known[64][80];
  static int n;
  bool seen = false;
  for (int i = 0; i < n && !seen; i++) seen = !strcmp(known[i], src);
  if (!seen) {
    if (!gui_there(src)) return luaL_error(L, "there is no picture %s", src);
    if (n < COUNT(known)) snprintf(known[n++], sizeof known[0], "%s", src);
  }
  u32 c = ui_symbol(src);
  char t[4] = {(char)(0xe0 | c >> 12), (char)(0x80 | (c >> 6 & 63)),
               (char)(0x80 | (c & 63)), 0};
  if (!c) return luaL_error(L, "too many pictures in texts");
  lua_pushlstring(L, t, 3);
  return 1;
}
static int u_resolutions(
    lua_State *L) { /* "1280 x 720" and so on for WINDOW ..., and which of them
                       is set, from 0 */
  int z[96][2],
      now = 0, n = window_sizes((int)luaL_checknumber(L, 1), z, COUNT(z), &now);
  lua_createtable(L, n, 0);
  for (int i = 0; i < n; i++) {
    lua_pushfstring(L, "%d x %d", z[i][0], z[i][1]);
    lua_rawseti(L, -2, i + 1);
  }
  lua_pushnumber(L, now);
  return 2;
}
/* All packages, first those that are switched on, in the player's order. used:
 * works; why: the reason if not; note: files that several packages have */
static int u_mods(lua_State *L) {
  lua_newtable(L);
  const Mod *m;
  for (int i = 0; (m = mods_at(i)); i++) {
    lua_newtable(L);
    const char *const k[] = {"id",      "name",  "version", "author",
                             "license", "about", "why",     "note"},
                      *const s[] = {m->id,      m->name,
                                    m->version, m->author,
                                    m->license, m->about,
                                    m->why,     m->notes ? m->notes : ""};
    for (int j = 0; j < COUNT(k); j++) {
      lua_pushstring(L, s[j]);
      lua_setfield(L, -2, k[j]);
    }
    lua_pushboolean(L, m->wanted);
    lua_setfield(L, -2, "on");
    lua_pushboolean(L, m->used);
    lua_setfield(L, -2, "used");
    lua_pushboolean(L, !m->bad[0]);
    lua_setfield(L, -2, "fine");
    lua_rawseti(L, -2, i + 1);
  }
  return 1;
}
static int u_mods_folder(lua_State *L) {
  lua_pushstring(L, mods_folder());
  return 1;
}
static int u_saving(lua_State *L) {
  opt.visiting = !lua_toboolean(L, 1);
  return 0;
}

/* The table opt: opt.vsync = true and so on. */
static const struct {
  const char *name;
  void *p;
  bool flag;
} OPTS[] = {{"music", &opt.music, 0},
            {"sound", &opt.sound, 0},
            {"text_speed", &opt.text_speed, 0},
            {"smooth_sound", &opt.smooth_sound, 1},
            {"smooth_tex", &opt.smooth_tex, 1},
            {"highlight", &opt.highlight, 1},
            {"fullscreen", &opt.fullscreen, 0},
            {"window_w", &opt.window_w, 0},
            {"window_h", &opt.window_h, 0},
            {"screen_w", &opt.screen_w, 0},
            {"screen_h", &opt.screen_h, 0},
            {"antialias", &opt.antialias, 0},
            {"ui_scale", &opt.ui_scale, 0},
            {"vsync", &opt.vsync, 1},
            {"fps", &opt.fps, 1},
            {"hints", &opt.hints, 1},
            {"controls", &opt.controls, 0},
            {"mouse_speed", &opt.mouse_speed, 0},
            {"profiler", &opt.profiler, 0}};
static int opt_find(lua_State *L) {
  const char *k = luaL_checkstring(L, 2);
  for (int i = 0; i < COUNT(OPTS); i++)
    if (!strcmp(OPTS[i].name, k)) return i;
  return luaL_error(L, "there is no option %s", k);
}
static int opt_get(lua_State *L) {
  int i = opt_find(L);
  if (OPTS[i].flag)
    lua_pushboolean(L, *(bool *)OPTS[i].p);
  else
    lua_pushnumber(L, *(int *)OPTS[i].p);
  return 1;
}
static int opt_set(lua_State *L) {
  int i = opt_find(L);
  if (OPTS[i].flag)
    *(bool *)OPTS[i].p = lua_toboolean(L, 3);
  else
    *(int *)OPTS[i].p = (int)luaL_checknumber(L, 3);
  if (OPTS[i].p == &opt.profiler) opt.given_profiler = 0;
  if (OPTS[i].p == &opt.music)
    lv_set_num("MusicVolume", opt.music);
  else if (OPTS[i].p == &opt.sound)
    lv_set_num("SampleVolume", opt.sound); /* the scripts save these two */
  settings_save();
  return 0;
}

/* The options are kept in settings.txt next to the save slots, one "name =
   value" in each line, which launchers can read and change
   (recomplauncher.json). Up to version 0.2.1 there was no "="; such files are
   read, too. The two volumes are not there: the scripts set them from their own
   saved variables. */
static const char SETTINGS[] = "settings.txt";
static char kept[1024 + MODS * 32];
static void settings_text(char *o, size_t cap) {
  size_t n = (size_t)snprintf(o, cap, "kit-settings 1\n");
  const int w = opt.window_w, h = opt.window_h, scale = opt.ui_scale;
  if (opt.given_scale && scale == opt.given_scale) opt.ui_scale = opt.own_scale;
  if (opt.given_w && w == opt.given_w && h == opt.given_h) {
    opt.window_w = opt.own_w;
    opt.window_h = opt.own_h;
  }
  for (int i = 0; i < COUNT(OPTS); i++)
    if (OPTS[i].p != &opt.music && OPTS[i].p != &opt.sound)
      n += (size_t)snprintf(
          o + n, cap - n, "%s = %d\n", OPTS[i].name,
          OPTS[i].flag ? *(bool *)OPTS[i].p : *(int *)OPTS[i].p);
  if (*mods_chosen()) snprintf(o + n, cap - n, "mods = %s\n", mods_chosen());
  opt.window_w = w;
  opt.window_h = h;
  opt.ui_scale = scale;
}
void settings_load(void) {
  size_t n;
  char *d = opt.nosave ? NULL : save_read(SETTINGS, &n), name[32];
  for (const char *s = d; s && *s; s += strcspn(s, "\n"), s += *s == '\n') {
    const size_t l = strcspn(s, " =\r\n");
    const char *of = s + l + strspn(s + l, " =");
    snprintf(name, sizeof name, "%.*s", (int)l, s);
    if (!strcmp(name, "mods")) {
      char ids[MODS * 32];
      snprintf(ids, sizeof ids, "%.*s", (int)strcspn(of, "\r\n"), of);
      mods_choose(ids);
      continue;
    }
    if (!SDL_isdigit((u8)*of)) continue;
    const int v = SDL_atoi(of);
    if (!strcmp(name, "classic"))
      opt.controls =
          v ? CLASSIC
            : MODERN_CLICKS; /* a file from before there were three kinds */
    for (int i = 0; i < COUNT(OPTS); i++)
      if (!strcmp(OPTS[i].name, name)) {
        if (OPTS[i].flag)
          *(bool *)OPTS[i].p = v != 0;
        else
          *(int *)OPTS[i].p = v;
      }
  }
  opt.text_speed = clampi(opt.text_speed, 0, 3);
  opt.controls = clampi(opt.controls, 0, 2);
  opt.mouse_speed = clampi(opt.mouse_speed, 1, 10);
  opt.antialias = clampi(opt.antialias, AA_OFF, AA_MSAA);
  opt.ui_scale = clampi(opt.ui_scale, 100, 200);
  opt.profiler = clampi(opt.profiler, PROF_OFF, PROF_BOTH);
  opt.fullscreen = clampi(opt.fullscreen, WINDOW, EXCLUSIVE);
  opt.window_w = clampi(opt.window_w, 320, 16384);
  opt.window_h = clampi(opt.window_h, 240, 16384);
  opt.screen_w = clampi(opt.screen_w, 0, 16384);
  opt.screen_h = clampi(opt.screen_h, 0, 16384);
  SDL_free(d);
  settings_text(kept, sizeof kept);
}
void settings_save(void) {
  char b[sizeof kept];
  settings_text(b, sizeof b);
  if (opt.nosave || !strcmp(b, kept)) return;
  if (save_write(SETTINGS, b, strlen(b))) snprintf(kept, sizeof kept, "%s", b);
}

/* What mod.xml says about places, outfits and mysteries, in the form of PLACES
   and CASES in widgets.xml and OUTFITS in trunk.xml. The host table is on top
   of the stack. A place of a package with a mystery is not offered in Free
   Play: without the mystery nothing happens there. */
static void put(const char *k, const char *v) {
  lua_pushstring(L0, v);
  lua_setfield(L0, -2, k);
}
static void publish_lists(void) {
  lua_getfield(L0, -1, "ui");
  lua_newtable(L0);
  for (int i = 0, k = 0; i < area_count(); i++)
    if (area_by_name(area_at(i)) == i) {
      lua_pushstring(L0, area_at(i));
      lua_rawseti(L0, -2, ++k);
    }
  lua_setfield(L0, -2, "areas");
  lua_newtable(L0);
  for (int i = 0; i < mods_areas(); i++) {
    const ModArea *a = mods_area(i);
    char k[64];
    SDL_strlcpy(k, a->name, sizeof k);
    SDL_strlwr(k);
    lua_newtable(L0);
    lua_pushstring(L0, a->title);
    lua_rawseti(L0, -2, 1);
    if (*a->map)
      lua_pushstring(L0, a->map);
    else
      lua_pushnumber(L0, 5);
    lua_rawseti(L0, -2, 2);
    const bool mystery = mods_case_find(a->mod->id) != NULL;
    bool ours = false;
    for (int j = 0; j < COUNT(AREA_NAMES); j++)
      ours |= !SDL_strcasecmp(AREA_NAMES[j], k);
    lua_pushboolean(L0, !mystery);
    lua_setfield(L0, -2, "free");
    lua_pushboolean(L0, mystery && !ours);
    lua_setfield(L0, -2, "secret");
    lua_setfield(L0, -2, k);
  }
  lua_setfield(L0, -2, "places");
  lua_newtable(L0);
  for (int i = 0; i < mods_outfits(); i++) {
    const ModOutfit *o = mods_outfit(i);
    lua_newtable(L0);
    lua_pushstring(L0, o->actor);
    lua_rawseti(L0, -2, 1);
    lua_pushstring(L0, o->name);
    lua_rawseti(L0, -2, 2);
    if (*o->flag) {
      lua_pushstring(L0, o->flag);
      lua_setfield(L0, -2, "flag");
    }
    lua_rawseti(L0, -2, i + 1);
  }
  lua_setfield(L0, -2, "outfits");
  lua_newtable(L0);
  for (int i = 0; i < mods_cases(); i++) {
    const ModCase *c = mods_case(i);
    lua_newtable(L0);
    put("id", c->mod->id);
    put("title", c->title);
    put("picture", c->picture);
    put("area", c->area);
    put("entry", c->entry);
    put("player", c->player);
    put("author", c->mod->author);
    put("about", c->mod->about);
    lua_pushnumber(L0, c->proofs);
    lua_setfield(L0, -2, "proofs");
    lua_pushnumber(L0, c->slot);
    lua_setfield(L0, -2, "slot");
    lua_newtable(L0);
    int k = 0;
    for (const XmlNode *p = c->node->child; p; p = p->next) {
      lua_newtable(L0);
      put("picture", xml_get(p, "picture", ""));
      put("text", xml_get(p, "text", ""));
      lua_rawseti(L0, -2, ++k);
    }
    lua_setfield(L0, -2, "pages");
    lua_rawseti(L0, -2, i + 1);
  }
  lua_setfield(L0, -2, "cases");
  lua_pop(L0, 1);
}
void screens_init(const char *dir) {
  if (!gui_init(dir))
    wf_fatal("The interface could not be loaded.\n%s", gui_error(false));
  static const luaL_Reg fn[] = {{"finish", u_finish},
                                {"open", u_open},
                                {"close", u_close},
                                {"leave", u_leave},
                                {"back", u_back},
                                {"call", u_call},
                                {"visit", u_visit},
                                {"focus", u_focus},
                                {"quit", u_quit},
                                {"layered", u_layered},
                                {"log", u_log},
                                {"capture", u_capture},
                                {"toast", u_toast},
                                {"saving", u_saving},
                                {"keyboard", u_keyboard},
                                {"icon", u_icon},
                                {"picture", u_picture},
                                {"resolutions", u_resolutions},
                                {"play_unsaved", u_play_unsaved},
                                {"mods", u_mods},
                                {"use_mods", u_use_mods},
                                {"mods_folder", u_mods_folder},
                                {"go_home", u_go_home},
                                {"save_path", u_save_path},
                                {"forget_place", u_forget_place},
                                {"case_state", u_case_state},
                                {"case_forget", u_case_forget}};
  gui_push_host(L0);
  lua_newtable(L0);
  for (int i = 0; i < COUNT(fn); i++) {
    lua_pushcfunction(L0, fn[i].func);
    lua_setfield(L0, -2, fn[i].name);
  }
  lua_setfield(L0, -2, "ui");
  publish_lists();
  lua_newtable(L0);
  lua_setfield(L0, -2, "pointer");
  lua_newtable(L0);
  lua_setfield(L0, -2, "stick");
  lua_newtable(L0);
  lua_newtable(L0);
  lua_pushcfunction(L0, opt_get);
  lua_setfield(L0, -2, "__index");
  lua_pushcfunction(L0, opt_set);
  lua_setfield(L0, -2, "__newindex");
  lua_setmetatable(L0, -2);
  lua_setfield(L0, -2, "opt");
  lua_newtable(L0);
  FLAG("window", sys.window);
  FLAG("mouse", sys.mouse);
  FLAG("corners", sys.corners);
  lua_setfield(L0, -2, "system");
  lua_pop(L0, 1);
  achieve_load();
}
/* F5. With packages the place where Kit is begins again too, with the models,
 * textures and scripts as they are on the disk now. */
bool screens_reload(void) {
  char e[420];
  if (mods_used() && !mods_refresh(e, sizeof e)) {
    wf_log("warning: %s", e);
    gui_problem(e);
    return false;
  }
  gfx_forget();
  if (sys.keep) vfs_ahead(); /* loose files may be others now */
  if (mods_used()) {
    gui_push_host(L0);
    publish_lists();
    lua_pop(L0, 1);
  }
  bool ok = gui_reload();
  ok &= sound_reload();
  script_songs();
  wf_log(ok ? "ui: read again" : "ui: kept as it was");
  if (!ok) return false;
  achieve_load();
  area_targets();
  toast(mods_used() ? "Packages read again" : "Interface read again");
  if (mods_used() && in_game) {
    close_layers();
    area_again();
  }
  return true;
}
/* Everything that belongs to the running game goes, so that it can begin again
 * with other packages. */
void screens_quit(void) {
  if (G.phase != PH_OFF) {
    area_abort();
    area_leave();
    G.phase = PH_OFF;
  }
  while (nlayer) gui_close(layer[--nlayer]);
  movie[0] = 0;
  in_game = false;
  ntodo = 0;
  G.paused = G.have_saved = false;
  dialog_clear();
  console_forget();
  prof_forget();
  achieve_forget();
  gui_quit();
  figures_sweep(0);
  figures_sweep(0);
  backdrop_drop();
  gfx_forget();
}
/* A place could not be loaded. The next main menu says so. */
void screen_lost(const char *area) {
  snprintf(lost_area, sizeof lost_area, "%s", area);
  snprintf(lost_mods, sizeof lost_mods, "%s",
           opt.visiting ? "" : save_mods_lost());
  lost_save = !opt.visiting;
  snprintf(later, sizeof later, "place-lost");
}

/* ---- the HUD's data ---- */

static void publish_input(
    bool tick) { /* pad: false, or the kind of controller that was used last.
                    Buttons and sticks belong to a tick. */
  gui_push_host(L0);
  if (In.pad || !sys.mouse)
    lua_pushstring(L0, pad_kind);
  else
    lua_pushboolean(L0, false);
  lua_setfield(L0, -2, "pad");
  lua_pushstring(L0, pad_kind);
  lua_setfield(L0, -2, "controller");
  if (tick) {
    lua_getfield(L0, -1, "pointer");
    FLAG("down", In.held || In.click);
    FLAG("pressed", In.click);
    lua_pop(L0, 1); /* where it is depends on the screen, see gui.c */
    float x = (float)(In.right - In.left) + In.ax,
          y = (float)(In.down - In.up) - In.ay,
          l = fmaxf(1, sqrtf(x * x + y * y));
    lua_getfield(L0, -1, "stick");
    NUM("x", x / l);
    NUM("y", y / l);
    NUM("look", In.look_x);
    FLAG("run", In.run);
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
}
static void publish(void) {
  gui_push_host(L0);
  dialog_publish(L0);
  lua_newtable(L0);
  FLAG("control", in_control() && nlayer < 2);
  FLAG("mouse", G.hover_pointed);
  FLAG("aim", in_control() && nlayer < 2 &&
                  (opt.controls == MODERN_BUTTONS || G.cam.close) &&
                  G.cam.first_person && !G.cam.attached);
  FLAG("closer", G.cam.close);
  FLAG("unsaved", opt.unsaved && !opt.visiting);
  FLAG("visiting", opt.visiting);
  FLAG("anywhere", opt.anywhere);
  NUM("fade", G.fade);
  lua_pushstring(L0, G.area);
  lua_setfield(L0, -2, "area");
  if (in_control() && nlayer < 2 && G.hover >= 0 &&
      G.hover < G.ntarget) { /* where the thing is that Kit can use now */
    const Target *t = &G.targets[G.hover];
    v3 d = sub(t->pos, G.view.eye);
    float z = -dot(d, G.view.back);
    if (z > 0.05f) {
      const float h = gui_high(nlayer ? layer[0] : NULL);
      NUM("x", (dot(d, G.view.right) * G.view.px / z * 0.5f + 0.5f) *
                   (float)ui_w * h / (float)ui_h);
      NUM("y", (0.5f - dot(d, G.view.up) * G.view.py / z * 0.5f) * h);
      lua_pushstring(L0, t->label);
      lua_setfield(L0, -2, "prompt");
    }
  }
  lua_setfield(L0, -2, "hud");
  lua_pop(L0, 1);
}
const char *memory_text(void) {
  static char b[200];
  const double mb = 1 << 20;
  snprintf(
      b, sizeof b,
      "%d models %.1f MB  vertices %.1f MB  %d textures %.1f MB  sounds %.1f MB  scripts %.1f MB",
      dss_count, (double)dss_bytes / mb, (double)gfx_buf_bytes / mb, gfx_ntex,
      (double)gfx_tex_bytes / mb, (double)sound_bytes / mb,
      lua_gc(L0, LUA_GCCOUNT, 0) / 1024.0);
  return b;
}
static void debug_text(void) {
  static const char *const ph[] = {"off",      "load", "OnLoad",   "fade in",
                                   "PostLoad", "run",  "fade out", "exit"},
                           *const wn[] = {"-",      "ticks",  "cutscene",
                                          "dialog", "key",    "screen",
                                          "fade",   "forever"};
  char b[160];
  Actor *p = actor_find("Player");
  float y = S(150);
  gfx_quad(S(12), S(142), S(620), S(142 + 28 * 9), (Col){0, 0, 0, 0.6f});
#define LINE(...)                                  \
  do {                                             \
    snprintf(b, sizeof b, __VA_ARGS__);            \
    text_shadow(F_BODY, 24, S(24), y, b, C_CREAM); \
    y += S(28);                                    \
  } while (0)
  LINE("%s / %s  mystery %s  phase %s", G.area, G.entry,
       lv_str("Number_Mystery"), ph[G.phase]);
  LINE("%d draws  %d triangles  %d actors  %d traps  %d targets", gfx_draws,
       gfx_tris, G.nactor, G.ntrap, G.ntarget);
  if (p)
    LINE("Kit %.2f %.2f %.2f  speed %.2f u/s  %s", p->m.t.x, p->m.t.y, p->m.t.z,
         len(V3(p->tank.vel.x, p->tank.vel.y, 0)) * TICK_HZ,
         p->anims[p->cur].name);
  LINE("callback %s%s  waits for %s", G.last_callback,
       t_cb.active ? "" : " (done)", t_cb.active ? wn[t_cb.wait] : "-");
  if (G.trap_last >= 0 && G.trap_last < G.ntrap)
    LINE("last trap %s", G.traps[G.trap_last].key);
  LINE("script errors %d  warnings %d", G.errors, wf_warnings);
  LINE("%s", memory_text());
  LINE("%s", sound_text());
}

/* ---- movies ---- */

bool screen_in_game(void) { return in_game; }
const char *screen_name(void) { return movie; }
bool screen_mouselook(void) {
  return in_game && nlayer == 1 &&
         (opt.controls == MODERN_BUTTONS || (G.cam.close && !In.pad));
}
bool screen_typing(void) { return nlayer && gui_typing(layer[nlayer - 1]); }
int screen_selected(char *o, size_t cap) {
  o[0] = 0;
  return nlayer ? gui_selected(layer[nlayer - 1], o, cap) : -1;
}
void screen_show(const char *id) { open_layer(id); }
int screen_fits(void) {
  /* it has slid in */
  if (in_game && nlayer == 1 && *dialog_text()) {
    dialog_animate(1);
    publish();
  }
  return nlayer ? gui_fits(layer[nlayer - 1]) : 0;
}
const char *screen_layer(void) {
  return nlayer > 1 ? layer_id[nlayer - 1] : "";
}
void ui_boot_area(const char *a, const char *e, const char *m, const char *p) {
  snprintf(boot.area, sizeof boot.area, "%s", a);
  snprintf(boot.entry, sizeof boot.entry, "%s", e ? e : "");
  snprintf(boot.player, sizeof boot.player, "%s", p ? p : "Kit");
  snprintf(boot.mystery, sizeof boot.mystery, "%s", m);
  boot.on = true;
}

static v3 point(const View *v, const char *attr, v3 otherwise) {
  v3 p;
  return SDL_sscanf(gui_backdrop(v, attr), "%f %f %f", &p.x, &p.y, &p.z) == 3
             ? p
             : otherwise;
}
void screen_open(const char *name) {
  while (nlayer) gui_close(layer[--nlayer]);
  ntodo = 0;
  snprintf(movie, sizeof movie, "%s", name);
  char *dot = strrchr(movie, '.');
  if (dot) *dot = 0;
  wf_log("screen %s", movie);
  dialog_clear();
  G.paused = false;
  in_game = !SDL_strncasecmp(movie, "MainGame", 8);
  if (opt.no_intro && !SDL_strncasecmp(movie, "Intro", 5)) {
    finish(NULL);
    return;
  }
  gui_push_host(L0);
  lua_pushstring(L0, movie);
  lua_setfield(L0, -2, "movie");
  lua_pop(L0, 1);
  publish();
  const char *id = gui_for_movie(movie);
  View *v = id ? gui_open(id) : NULL;
  if (!v) {
    wf_log("warning: no screen answers for %s", movie);
    if (!in_game) finish(NULL);
    return;
  }
  layer[nlayer++] = v;
  if (in_game) {
    area_enter();
    return;
  }
  if (*later && !boot.on && !SDL_strncasecmp(movie, "MainMenu", 8)) {
    gui_push_host(L0);
    lua_newtable(L0);
    lua_pushstring(L0, lost_area);
    lua_setfield(L0, -2, "area");
    lua_pushstring(L0, lost_mods);
    lua_setfield(L0, -2, "mods");
    FLAG("notebook", lost_save);
    lua_setfield(L0, -2, "lost");
    lua_pop(L0, 1);
    open_layer(later);
    later[0] = 0;
  }
  if (!gui_backdrop(v, "model")) return;
  v3 eye = point(v, "eye", V3(0, 0, 2)), at = point(v, "at", V3(0, 1, 2));
  if (*gui_backdrop(v, "model"))
    backdrop_place(gui_backdrop(v, "model"), gui_backdrop(v, "camera"),
                   gui_backdrop(v, "hide"), point(v, "enter-eye", eye),
                   point(v, "enter-at", at));
  backdrop_shot(eye, at, false);
  backdrop_blur((float)SDL_atof(gui_backdrop(v, "blur")), false);
}

/* Mouselook: a click with the right button changes between Kit's eyes and the
 * camera behind her. Holding it, or dragging, shows her eyes only as long as it
 * is held. */
static bool right_button(void) {
  static int held;
  static float moved;
  bool down =
      In.rclick && opt.controls == MODERN_BUTTONS && (held || in_control());
  if (down) {
    if (!held++) moved = 0;
    moved += fabsf(In.turn) + fabsf(In.tilt);
    return true;
  }
  if (held && held <= TICK_HZ / 4 && moved <= 0.015f)
    G.cam.switched = !G.cam.switched;
  held = 0;
  return false;
}
/* The closer look begins when Kit is free to go, and a remark about what she
 * sees does not end it. A camera of the scripts does. */
static bool closer_look(void) {
  return In.closer && G.phase == PH_RUN && !G.cam.attached &&
         (G.cam.close || !t_cb.active);
}
static void game_tick(void) {
  if (In.menu || In.back || In.log || In.solve || In.journal || In.inventory ||
      In.map || In.first_person) {
    publish();
    gui_keys(layer[0]);
    work();
    if (nlayer > 1 || !in_game) return;
  }
  if (In.first_person) G.cam.switched = !G.cam.switched;
  bool right = right_button();
  G.cam.close = closer_look();
  G.cam.first_person = G.cam.switched || right || G.cam.close;
  static char shown[64];
  if (G.phase == PH_FADEIN || G.phase == PH_ONLOAD) {
    if (strcmp(G.area, shown)) area_title(G.area);
    snprintf(shown, sizeof shown, "%s", G.area);
  }
  dialog_tick();
  area_tick();
}
void screen_tick(void) {
  publish_input(true);
  work();
  if (!nlayer) return; /* first what on-open wanted */
  if (boot.on && !SDL_strncasecmp(movie, "MainMenu", 8)) {
    boot.on = false;
    opt.visiting = opt.anywhere = true;
    go_area(boot.area, boot.entry, boot.mystery, boot.player);
    return;
  }
  if (in_game && nlayer == 1) {
    game_tick();
    return;
  }
  const int was = prof(P_INTERFACE);
  if (In.click || In.ok) sound_tap();
  gui_tick(layer[nlayer - 1]);
  if (gui_input(layer[nlayer - 1])) handle(&(Request){.what = R_BACK});
  prof(was);
  work();
  if (in_game && nlayer == 1)
    input_used(); /* the key that closed a layer is used up */
}

void screen_draw(float dt) {
  publish_input(false);
  if (in_game && nlayer) {
    dialog_animate(dt);
    publish();
    gui_draw(layer[0], dt);
    if (G.show_debug) debug_text();
  }
  if (nlayer > (in_game ? 1 : 0)) gui_draw(layer[nlayer - 1], dt);
  const char *e = gui_error(!G.show_debug);
  if (*e) {
    float w = text_width(F_BODY, 24, e);
    gfx_quad(0, 0, w + S(40), S(44), (Col){0.5f, 0.05f, 0.03f, 0.9f});
    text_draw(F_BODY, 24, S(20), S(8), e, C_CREAM, -1);
  }
}
