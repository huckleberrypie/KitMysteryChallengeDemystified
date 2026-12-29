/* Lua host. Runs the game's own bytecode. The original engine blocks inside a
   command by nesting its main loop; here a blocking command yields its
   coroutine, and the 30 Hz tick resumes it. */
#include "game.h"
#include "ui.h"
#include "gui.h"
#include "mods.h"
#include "sound.h"
#include <SDL3/SDL.h>

lua_State *L0;
Thread t_main, t_cb;
char screen_wanted[64];

static Thread *self(lua_State *L) {
  return L == t_main.L ? &t_main : L == t_cb.L ? &t_cb : NULL;
}
/* Blocks the calling coroutine. Outside a coroutine (chunks that are only being
 * loaded) it does not wait. */
static int block(lua_State *L, Wait w, int ticks, const char *what) {
  Thread *t = self(L);
  if (!t) return 0;
  t->wait = w;
  t->ticks = ticks;
  snprintf(t->what, sizeof t->what, "%s", what);
  return lua_yield(L, 0);
}
static int nap(lua_State *L, double ms,
               const char *what) { /* ms is nominal: the original counts 30 per
                                      second at 15 Hz */
  int t = (int)(ms * 30 / 1000 / TICK_R + 0.5);
  return t > 0 ? block(L, W_TICKS, t, what) : 0;
}

/* ---- limits ---- */

/* Scripts of packages come from strangers. A tick or a picture may take STEPS
   times STEP instructions, and the scripts together SOFT kilobytes. Beyond that
   they stop with an error like any other. HARD bytes is the end for a single
   step that wants everything at once. Without a package nothing is counted. */
enum { STEP = 20000, STEPS = 2500, SOFT = 64 << 10 };
static const size_t HARD = 256u << 20;
u32 script_allocs;
static size_t lua_bytes;
static int steps_left = STEPS;
static bool tripped;
static int tracer = LUA_NOREF,
           lent = LUA_NOREF; /* lent: setfenv, for patches.lua only */
static void *lua_memory(void *u, void *p, size_t was, size_t n) {
  (void)u;
  if (!n) {
    free(p);
    lua_bytes -= p ? was : 0;
    return NULL;
  }
  if (!p) was = 0;
  if (n > was && lua_bytes + (n - was) > HARD) return NULL;
  void *q = realloc(p, n);
  if (q) lua_bytes += n - was;
  script_allocs++;
  return q;
}
static void count(lua_State *L, lua_Debug *ar) {
  const char *what = NULL;
  /* from now on every step fails, so that no pcall can go on with it */
  if (--steps_left <= 0) {
    what =
        "it runs too long without a pause. A loop that waits needs Pause(...)";
    tripped = true;
    lua_sethook(L, count, LUA_MASKCOUNT, 1);
  } else if (lua_gc(L, LUA_GCCOUNT, 0) > SOFT) {
    lua_gc(L, LUA_GCCOLLECT, 0);
    if (lua_gc(L, LUA_GCCOUNT, 0) > SOFT)
      what = "the scripts need too much memory";
  }
  if (!what) return;
  lua_getinfo(L, "Sl", ar);
  lua_pushfstring(L, "%s:%d: %s", ar->short_src, ar->currentline, what);
  lua_error(L);
}
void script_budget(void) {
  steps_left = STEPS;
  if (!tripped) return;
  tripped = false;
  lua_State *t[] = {L0, t_main.L, t_cb.L};
  for (int i = 0; i < COUNT(t); i++)
    if (t[i]) lua_sethook(t[i], count, LUA_MASKCOUNT, STEP);
}
static int panic(lua_State *L) {
  wf_fatal(
      "The scripts cannot go on: %s%s",
      lua_tostring(L, -1) ? lua_tostring(L, -1) : "?",
      mods_used()
          ? "\n\nA package may be the reason. With --no-mods the game starts without them."
          : "");
  return 0;
}

/* Text only: a crafted compiled script could reach into the program. Only the
 * files of the game may be compiled. */
static int c_loadstring(lua_State *L) {
  size_t n;
  const char *s = luaL_checklstring(L, 1, &n), *name = luaL_optstring(L, 2, s);
  if (n && *s == 27) {
    lua_pushnil(L);
    lua_pushliteral(L, "compiled scripts are not allowed");
    return 2;
  }
  if (!luaL_loadbuffer(L, s, n, name)) return 1;
  lua_pushnil(L);
  lua_insert(L, -2);
  return 2;
}

/* ---- running ---- */

/* A mistake of a package is also shown over the picture, for whoever is writing
 * it. */
static void complain(const char *what, const char *m) {
  m = m ? m : "?";
  wf_log("warning: %s%s", what, m);
  G.errors++;
  if (mods_blame(m)) gui_problem(m);
  if (tripped) script_budget(); /* the next script is not to blame */
}
static int traceback(lua_State *L, lua_State *co) {
  char what[120];
  snprintf(what, sizeof what, "script error in %s: ",
           G.last_callback[0] ? G.last_callback : "main");
  complain(what, lua_tostring(co, -1));
  lua_rawgeti(L, LUA_REGISTRYINDEX, tracer);
  lua_pushthread(co);
  lua_xmove(co, L, 1);
  script_budget();
  if (!lua_pcall(L, 1, 1, 0)) wf_log("%s", lua_tostring(L, -1));
  lua_pop(L, 1);
  return 0;
}
static void run(Thread *t, int nargs) {
  t->wait = W_NONE;
  const int part = prof(P_SCRIPTS), r = lua_resume(t->L, nargs);
  prof(part);
  if (r == LUA_YIELD) return;
  if (r) traceback(L0, t->L);
  t->result = !r && lua_gettop(t->L) > 0 && lua_toboolean(t->L, -1);
  t->active = false;
  t->L = NULL;
  luaL_unref(L0, LUA_REGISTRYINDEX, t->ref);
}
static void begin(Thread *t) {
  t->L = lua_newthread(L0);
  t->ref = luaL_ref(L0, LUA_REGISTRYINDEX);
  t->active = true;
  t->wait = W_NONE;
}
void script_kill(Thread *t) {
  if (t->active) {
    t->active = false;
    t->L = NULL;
    luaL_unref(L0, LUA_REGISTRYINDEX, t->ref);
  }
}

static bool push_fn(lua_State *L, const char *table, const char *fn) {
  lua_getglobal(L, table && *table ? table : fn);
  if (table && *table) {
    if (!lua_istable(L, -1)) {
      lua_pop(L, 1);
      return false;
    }
    lua_getfield(L, -1, fn);
    lua_remove(L, -2);
  }
  if (lua_isfunction(L, -1)) return true;
  lua_pop(L, 1);
  return false;
}
bool script_has(const char *table, const char *fn) {
  bool r = push_fn(L0, table, fn);
  if (r) lua_pop(L0, 1);
  return r;
}
bool script_start(const char *table, const char *fn, const char *arg) {
  if (t_cb.active || !script_has(table, fn)) return false;
  begin(&t_cb);
  push_fn(t_cb.L, table, fn);
  if (arg) lua_pushstring(t_cb.L, arg);
  snprintf(G.last_callback, sizeof G.last_callback, "%s%s%s",
           table ? table : "", table ? "." : "", fn);
  run(&t_cb, arg != NULL);
  return true;
}
void script_wake(Wait w) {
  if (t_cb.active && t_cb.wait == w)
    run(&t_cb, 0);
  else if (t_main.active && t_main.wait == w)
    run(&t_main, 0);
}
void script_tick(void) {
  if (t_cb.active && t_cb.wait == W_TICKS && --t_cb.ticks <= 0) run(&t_cb, 0);
  if (t_main.active && t_main.wait == W_TICKS && --t_main.ticks <= 0)
    run(&t_main, 0);
}

/* patches.lua mends bugs of the original scripts without touching their files:
 * after("Scripts/X.lua", function() ... end) runs each time that X.lua has been
 * loaded. */
static int patches,
    npatches; /* patches: a table in the registry, path -> list of functions */
static int c_after(lua_State *L) {
  const char *path = luaL_checkstring(L, 1), *k = vfs_key(path);
  luaL_checktype(L, 2, LUA_TFUNCTION);
  if (!k) return luaL_error(L, "the game has no script %s", path);
  lua_rawgeti(L, LUA_REGISTRYINDEX, patches);
  lua_getfield(L, -1, k);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, k);
  }
  lua_pushvalue(L, 2);
  lua_rawseti(L, -2, (int)lua_objlen(L, -2) + 1);
  npatches++;
  return 0;
}
void script_patches(const char *dir) {
  char p[1024];
  snprintf(p, sizeof p, "%s/patches.lua", dir);
  size_t n;
  char *d = (char *)file_load(p, &n);
  if (!d) {
    wf_log("no patches.lua in %s: the original scripts run as they are", dir);
    return;
  }
  lua_newtable(L0);
  patches = luaL_ref(L0, LUA_REGISTRYINDEX);
  lua_register(L0, "after", c_after);
  lua_rawgeti(L0, LUA_REGISTRYINDEX, lent);
  lua_setglobal(L0, "setfenv");
  if (luaL_loadbuffer(L0, d, n, "@patches.lua") || lua_pcall(L0, 0, 0, 0)) {
    wf_log("warning: %s", lua_tostring(L0, -1));
    lua_pop(L0, 1);
    G.errors++;
  }
  lua_pushnil(L0);
  lua_setglobal(L0, "after");
  lua_pushnil(L0);
  lua_setglobal(L0, "setfenv");
  SDL_free(d);
  wf_log("patches for the original scripts: %d", npatches);
}
static void patch(lua_State *L, const char *path) {
  if (!npatches) return;
  lua_rawgeti(L, LUA_REGISTRYINDEX, patches);
  lua_getfield(L, -1, vfs_key(path));
  for (int i = 1, n = lua_istable(L, -1) ? (int)lua_objlen(L, -1) : 0; i <= n;
       i++) {
    lua_rawgeti(L, -1, i);
    if (lua_pcall(L, 0, 0, 0)) {
      wf_log("warning: patch for %s: %s", path, lua_tostring(L, -1));
      lua_pop(L, 1);
      G.errors++;
    }
  }
  lua_pop(L, 2);
}

/* What the lists in mod.xml add to the scripts of the game. The variables of
 * <save> join those of the game before the first menu ... */
static void add_saved(char type, const char *name, void *u) {
  lua_State *L = u;
  lua_getglobal(L, type == 'b'   ? "FlagNames"
                   : type == 'n' ? "NumberNames"
                   : type == 'i' ? "ItemNames"
                                 : "");
  if (lua_istable(L, -1)) {
    lua_pushstring(L, name);
    lua_rawseti(L, -2, (int)lua_objlen(L, -2) + 1);
  }
  lua_pop(L, 1);
  lua_getglobal(L, "LuaVar");
  if (lua_istable(L, -1)) {
    lua_getfield(L, -1, "SaveGameVariables");
    lua_pushfstring(L, "%s;%s", lua_tostring(L, -1) ? lua_tostring(L, -1) : "",
                    name);
    lua_setfield(L, -3, "SaveGameVariables");
    lua_pop(L, 1);
  }
  lua_pop(L, 1);
}
/* ... and a new place has its own song, which the list in Music.lua cannot
 * know. */
static int c_music_init(lua_State *L) {
  const ModArea *a = mods_area_find(luaL_optstring(L, 1, ""));
  if (!a || !*a->music) {
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 0);
    return 0;
  }
  lua_getglobal(L, "Music");
  if (lua_istable(L, -1)) lua_getfield(L, -1, a->music);
  if (lua_isnumber(L, -1))
    music_play((int)lua_tonumber(L, -1));
  else
    wf_log("warning: package %s: there is no song %s for %s", a->mod->id,
           a->music, a->name);
  return 0;
}
/* The same for its sounds: those that are heard again and again stay in memory
 * while Kit is there. */
static int c_sound_init(lua_State *L) {
  if (!mods_area_find(luaL_optstring(L, 1, ""))) {
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_insert(L, 1);
    lua_call(L, lua_gettop(L) - 1, 0);
    return 0;
  }
  const bool on = lua_toboolean(L, lua_upvalueindex(2));
  lua_getglobal(L, "AmbientSounds");
  if (!lua_istable(L, -1)) return 0;
  for (int i = 1, n = (int)lua_objlen(L, -1); i <= n; i++) {
    lua_rawgeti(L, -1, i);
    if (lua_isnumber(L, -1))
      (on ? sound_load : sound_free)((int)lua_tonumber(L, -1));
    lua_pop(L, 1);
  }
  return 0;
}
/* The songs of the packages in the table Music, beside those of the game */
static void songs(lua_State *L) {
  lua_getglobal(L, "Music");
  for (int i = 0; lua_istable(L, -1) && i < 256; i++)
    if (*music_name(i)) {
      lua_pushnumber(L, i);
      lua_setfield(L, -2, music_name(i));
    }
  lua_pop(L, 1);
}
void script_songs(void) { songs(L0); }
static void lists(lua_State *L, const char *key) {
  if (!strcmp(key, "scripts/musics-inc.lua")) songs(L);
  if (!strcmp(key, "scripts/savestring.lua")) mods_saved(NULL, add_saved, L);
  if (!strcmp(key, "scripts/music.lua")) {
    lua_getglobal(L, "MusicInit");
    lua_pushcclosure(L, c_music_init, 1);
    lua_setglobal(L, "MusicInit");
  }
  if (!strcmp(key, "scripts/sounds.lua"))
    for (int on = 0; on < 2; on++) {
      const char *f = on ? "SoundInit" : "SoundDeinit";
      lua_getglobal(L, f);
      lua_pushboolean(L, on);
      lua_pushcclosure(L, c_sound_init, 2);
      lua_setglobal(L, f);
    }
}

/* The name of a script in messages: a package stands in front of it, and it
 * fits into the 60 characters that Lua shows. */
static bool run_text(lua_State *L, const char *file, const char *path) {
  size_t n;
  u8 *d = vfs_read(file, &n);
  const int owner = vfs_owner(file);
  if (!d) return false;
  char name[256];
  const char *b = path;
  if (owner && strlen(mods_of(owner)) + strlen(path) > 54)
    for (const char *p = path; *p; p++)
      if (*p == '/' || *p == '\\') b = p + 1;
  snprintf(name, sizeof name, "@%s%s%s", mods_of(owner), owner ? ": " : "", b);
  const size_t bom = owner && n > 2 && !memcmp(d, "\xef\xbb\xbf", 3) ? 3 : 0;
  int r = 1;
  if (owner && n && *d == 27)
    lua_pushfstring(L, "%s: compiled scripts are not allowed", name + 1);
  else
    r = luaL_loadbuffer(L, (const char *)d + bom, n - bom, name);
  SDL_free(d);
  if (!r) r = lua_pcall(L, 0, 0, 0);
  if (r) {
    char what[200];
    snprintf(what, sizeof what, "script %s: ", path);
    complain(owner ? "" : what, lua_tostring(L, -1));
    lua_pop(L, 1);
  }
  return !r;
}
/* A mystery of a package. Its scripts are in the folder case and stand for
   those that the game looks for by the number of the mystery, such as
   Scripts_Attic_Mys<number>.lua. A place without one is no mistake. dialogs.lua
   joins whatever texts the game has just read. Ten places call the script of
   the mystery in the middle of their own, and what comes after it wins there,
   such as the couch in the living room. So the script of a package runs when
   the one of the place is done: it can replace everything. Add-ons come after
   both, as they do in the six. */
static const char
    *case_place; /* the script of the place that is being loaded, as long as the
                    one of the mystery has not run */
static void case_run(lua_State *L, const char *part) { /* part: "Attic.lua" */
  const char *f =
      mods_file(mods_case_find(lv_str("Number_Mystery"))->mod, "case", part);
  char p[300], shown[120];
  if (!f) return;
  snprintf(p, sizeof p, "%s", f);
  snprintf(shown, sizeof shown, "case/%s", part);
  run_text(L, p, shown);
}
static void case_texts(
    lua_State *L) { /* the file may add to Dialogs or bring a table of its own;
                       the texts of the place stay in both cases */
  lua_getglobal(L, "Dialogs");
  case_run(L, "dialogs.lua");
  lua_getglobal(L, "Dialogs");
  if (lua_istable(L, -1) && lua_istable(L, -2) && !lua_rawequal(L, -1, -2))
    for (lua_pushnil(L); lua_next(L, -3);) {
      lua_pushvalue(L, -2);
      lua_rawget(L, -4);
      const bool has = !lua_isnil(L, -1);
      lua_pop(L, 1);
      if (has) {
        lua_pop(L, 1);
        continue;
      }
      lua_pushvalue(L, -2);
      lua_insert(L, -2);
      lua_rawset(L, -4);
    }
  lua_pop(L, 2);
}
static bool case_instead(lua_State *L, const char *path,
                         const char *id) { /* true: this script is one of the
                                              mystery, or is not wanted in it */
  char key[256], end[48];
  vfs_norm(key, sizeof key, path);
  const int n = (int)strlen(key),
            e = snprintf(end, sizeof end, "_mys%s.lua", id);
  if (!strcmp(key, "scripts/scripts_cluebook.lua")) {
    case_run(L, "cluebook.lua");
    return true;
  }
  return n > 16 + e && !strncmp(key, "scripts/scripts_", 16) &&
         !strcmp(key + n - e, end);
}
static void case_after(lua_State *L, const char *path) {
  char key[256];
  vfs_norm(key, sizeof key, path);
  if (!strncmp(key, "dialogs/english/", 16))
    case_texts(L);
  else if (!strcmp(key, "scripts/scripts_inventory.lua"))
    case_run(L, "inventory.lua");
  else if (!strcmp(key, "scripts/scripts_questions.lua"))
    case_run(L, "questions.lua");
}
static void case_due(lua_State *L) {
  char part[96];
  const char *n = strstr(case_place, "Scripts_") + 8;
  snprintf(part, sizeof part, "%s", n);
  case_place = NULL;
  case_run(L, part);
}
/* The scripts of a place, then its texts: first those of the game or of a
 * package, then those of the mystery. */
void script_area(const char *area) {
  char b[256];
  const ModCase *c = mods_case_find(lv_str("Number_Mystery"));
  snprintf(b, sizeof b, "Scripts\\Scripts_%s.lua", area);
  case_place = c ? b : NULL;
  if (vfs_exists(b))
    script_dofile(L0, b, true);
  else if (!c)
    wf_log("no script for area %s", area);
  if (case_place) case_due(L0); /* the place has no script, or a wrong one */
}
void script_area_texts(const char *area) {
  char b[256];
  snprintf(b, sizeof b, "Dialogs\\English\\Dialogs_%s.lua", area);
  script_dofile(L0, b, false);
}

static bool script_file(lua_State *L, const char *path, bool must);
bool script_dofile(lua_State *L, const char *path, bool must) {
  const ModCase *c =
      mods_cases() ? mods_case_find(lv_str("Number_Mystery")) : NULL;
  if (!c) return script_file(L, path, must);
  if (case_instead(L, path, c->mod->id)) return true;
  const bool ok = script_file(L, path, must);
  case_after(L, path);
  return ok;
}
static bool script_file(lua_State *L, const char *path, bool must) {
  const char *key = vfs_key(path);
  if (!key) {
    if (must) wf_log("warning: script %s not found", path);
    return false;
  }
  if (!run_text(L, path, path)) return false;
  patch(L, path);
  if (!mods_used()) return true;
  if (path == case_place) case_due(L);
  lists(L, key); /* then the add-on scripts of all packages, in their order. One
                    that fails does not stop the others. */
  for (int i = 0; i < mods_used(); i++) {
    const char *f = mods_file(mods_use(i), "addons", key);
    char p[300], shown[300];
    if (!f) continue;
    snprintf(p, sizeof p, "%s", f);
    snprintf(shown, sizeof shown, "addons/%s", path);
    run_text(L, p, shown);
  }
  return true;
}
void script_eval(const char *code) {
  /* Small assignments like the engine's own "LuaVar.X = 1" strings; stock Lua
   * compiles them. */
  const int part = prof(P_SCRIPTS);
  if (luaL_loadstring(L0, code) || lua_pcall(L0, 0, 0, 0)) {
    const char *m = lua_tostring(L0, -1);
    char what[200];
    snprintf(what, sizeof what, "%.190s: ", code);
    complain(mods_blame(m) ? "" : what, m);
    lua_pop(L0, 1);
  }
  prof(part);
}

/* ---- LuaVar ---- */

static void lv_get(const char *n) {
  lua_getglobal(L0, "LuaVar");
  if (lua_istable(L0, -1))
    lua_getfield(L0, -1, n);
  else
    lua_pushnil(L0);
  lua_remove(L0, -2);
}
double lv_num(const char *n) {
  lv_get(n);
  double v =
      lua_isboolean(L0, -1) ? lua_toboolean(L0, -1) : lua_tonumber(L0, -1);
  lua_pop(L0, 1);
  return v;
}
bool lv_true(const char *n) {
  lv_get(n);
  bool v = lua_toboolean(L0, -1) &&
           !(lua_isnumber(L0, -1) && lua_tonumber(L0, -1) == 0);
  lua_pop(L0, 1);
  return v;
}
const char *lv_str(const char *n) {
  static char ring[8][128];
  static int k;
  char *o = ring[k++ & 7];
  lv_get(n);
  const char *s = lua_tostring(L0, -1);
  snprintf(o, 128, "%s", s ? s : "");
  lua_pop(L0, 1);
  return o;
}
static void lv_put(const char *n) {
  lua_getglobal(L0, "LuaVar");
  if (!lua_istable(L0, -1)) {
    lua_pop(L0, 2);
    return;
  }
  lua_insert(L0, -2);
  lua_setfield(L0, -2, n);
  lua_pop(L0, 1);
}
void lv_set_num(const char *n, double v) {
  lua_pushnumber(L0, v);
  lv_put(n);
}
void lv_set_str(const char *n, const char *v) {
  lua_pushstring(L0, v);
  lv_put(n);
}
void lv_set_bool(const char *n, bool v) {
  lua_pushboolean(L0, v);
  lv_put(n);
}
const char *lua_global_str(const char *t, const char *k) {
  static char o[2048];
  o[0] = 0;
  lua_getglobal(L0, t);
  if (lua_istable(L0, -1)) {
    lua_getfield(L0, -1, k);
    const char *s = lua_tostring(L0, -1);
    if (s) snprintf(o, sizeof o, "%s", s);
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
  return o;
}

/* ---- engine commands ---- */

#define CMD(n) static int c_##n(lua_State *L)
#define S(i) luaL_checkstring(L, i)
#define N(i) lua_tonumber(L, i)

static Actor *need(lua_State *L, int i, const char *cmd) {
  const char *n = S(i);
  Actor *a = actor_find(n);
  if (!a) wf_log("warning: %s: no actor \"%s\"", cmd, n);
  return a;
}
static bool node_pos(const char *n, const char *cmd, v3 *p) {
  int id = area_node(n);
  m34 m;
  if (!id) {
    wf_log("warning: %s: no node \"%s\"", cmd, n);
    return false;
  }
  scene_node_world(&G.scene, id, &m);
  *p = m.t;
  return true;
}
static int queue(lua_State *L, Actor *a, Cut c, const char *what) {
  if (!a) return 0;
  cut_push(a, c);
  return G.batching || !cut_busy() ? 0 : block(L, W_CUT, 0, what);
}

CMD(Flash_DoFlashUI) {
  snprintf(screen_wanted, sizeof screen_wanted, "%s", S(1));
  lv_set_num("ExitFlash", 0);
  return block(L, W_SCREEN, 0, screen_wanted);
}
CMD(Random) {
  int n = (int)N(1);
  lua_pushnumber(L, n > 0 ? SDL_rand(n) + 1 : 1);
  return 1;
}
CMD(GetTime) {
  lua_pushnumber(L, floor(G.time * 1000));
  return 1;
}
CMD(Halt) { return block(L, W_FOREVER, 0, "Halt"); }
CMD(dofile) {
  script_dofile(L, S(1), true);
  return 0;
}
CMD(print) {
  char b[512];
  size_t k = 0;
  b[0] = 0;
  for (int i = 1; i <= lua_gettop(L) && k < sizeof b - 1; i++) {
    const char *s = lua_isboolean(L, i)
                        ? (lua_toboolean(L, i) ? "true" : "false")
                    : lua_isnil(L, i) ? "nil"
                                      : lua_tostring(L, i);
    int n = snprintf(b + k, sizeof b - k, "%s%s", i > 1 ? " " : "",
                     s ? s : luaL_typename(L, i));
    if (n > 0) k += (size_t)n;
  }
  wf_log("lua: %s", b);
  return 0;
}
CMD(DebugMessage) {
  wf_log("warning: script message: %s",
         lua_tostring(L, 1) ? lua_tostring(L, 1) : "?");
  return 0;
}
CMD(DebugMessageTitled) {
  wf_log("warning: script message: %s: %s",
         lua_tostring(L, 1) ? lua_tostring(L, 1) : "?",
         lua_tostring(L, 2) ? lua_tostring(L, 2) : "?");
  return 0;
}

CMD(AreaGo3D) {
  area_go(S(1), S(2));
  return 0;
}
CMD(ActorAddNamed3D) {
  int id = area_node(S(3));
  m34 m;
  if (!id) {
    wf_log("warning: ActorAdd3D: no node \"%s\"", S(3));
    return 0;
  }
  scene_node_world(&G.scene, id, &m);
  actor_add(S(1), S(2), &m);
  return 0;
}
CMD(ActorAdd3D) {
  lua_settop(L, 2);
  lua_pushvalue(L, 1);
  lua_insert(L, 2);
  return c_ActorAddNamed3D(L);
}
CMD(ActorRemove3D) {
  if (need(L, 1, "ActorRemove3D")) actor_remove(S(1));
  return 0;
}
CMD(MoveToNode3D) {
  Actor *a = need(L, 1, "MoveToNode3D");
  Cut c = {.type = CUT_MOVE, .speed = (float)N(3)};
  if (!a || !node_pos(S(2), "MoveToNode3D", &c.target)) return 0;
  return queue(L, a, c, "MoveToNode3D");
}
static int anim_cmd(lua_State *L, CutType t, const char *n) {
  Actor *a = need(L, 1, n);
  Cut c = {.type = t};
  snprintf(c.arg, sizeof c.arg, "%s", S(2));
  if (a && actor_anim(a, c.arg) < 0) {
    wf_log("warning: %s: actor %s has no clip \"%s\"", n, a->name, c.arg);
    return 0;
  }
  return queue(L, a, c, n);
}
CMD(AnimLoop3D) { return anim_cmd(L, CUT_LOOP, "AnimLoop3D"); }
CMD(AnimStart3D) { return anim_cmd(L, CUT_START, "AnimStart3D"); }
CMD(AnimPlay3D) { return anim_cmd(L, CUT_PLAY, "AnimPlay3D"); }
CMD(FaceNode3D) {
  Actor *a = need(L, 1, "FaceNode3D");
  Cut c = {.type = CUT_FACE_NODE};
  if (!a || !node_pos(S(2), "FaceNode3D", &c.target)) return 0;
  return queue(L, a, c, "FaceNode3D");
}
CMD(FaceActor3D) {
  Actor *a = need(L, 1, "FaceActor3D"), *b = need(L, 2, "FaceActor3D");
  Cut c = {.type = CUT_FACE_ACTOR};
  if (!a || !b) return 0;
  snprintf(c.arg, sizeof c.arg, "%s", b->name);
  return queue(L, a, c, "FaceActor3D");
}
CMD(TransformSetToNode3D) {
  Actor *a = need(L, 1, "TransformSetToNode3D");
  v3 p;
  Cut c = {.type = CUT_SETNODE};
  snprintf(c.arg, sizeof c.arg, "%s", S(2));
  if (!a || !node_pos(c.arg, "TransformSetToNode3D", &p)) return 0;
  return queue(L, a, c, "TransformSetToNode3D");
}
CMD(ActorPause3D) {
  Actor *a = need(L, 1, "ActorPause3D");
  Cut c = {.type = CUT_PAUSE, .ticks = (int)(N(2) * 30 / 1000 / TICK_R + 0.5)};
  return queue(L, a, c, "ActorPause3D");
}
CMD(BatchBegin) {
  (void)L;
  G.batching = true;
  return 0;
}
CMD(BatchExecute) {
  G.batching = false;
  return cut_busy() ? block(L, W_CUT, 0, "BatchExecute") : 0;
}
CMD(ActorIsWithinNode3D) {
  Actor *a = actor_find(S(1));
  bool found = true, in = a && actor_in_node(a, S(2), &found);
  if (!found) wf_log("warning: ActorIsWithinNode3D: no node \"%s\"", S(2));
  lua_pushnumber(L, in);
  return 1;
}
/* a DS speed-up: far actors skipped their animation */
CMD(ActorSetUpdateDistance3D) {
  (void)L;
  return 0;
}
static int node_cmd(lua_State *L, const char *cmd, u8 set, u8 clear) {
  int id = area_node(S(1));
  if (!id) {
    wf_log("warning: %s: no node \"%s\"", cmd, S(1));
    return 0;
  }
  scene_mark(&G.scene, id, set, clear);
  scene_eval(&G.scene, G.time);
  area_targets();
  return 0;
}
CMD(NodeRemove3D) { return node_cmd(L, "NodeRemove3D", 0, NF_DRAW | NF_PICK); }
CMD(NodeRestore3D) {
  return node_cmd(L, "NodeRestore3D", NF_DRAW | NF_PICK, 0);
}
CMD(NodeDelete3D) {
  return node_cmd(L, "NodeDelete3D", NF_GONE, NF_DRAW | NF_PICK);
}
CMD(CameraAttachToNode3D) {
  cam_attach(S(1));
  return 0;
}
CMD(CameraFollowActor3D) {
  cam_follow(S(1));
  return 0;
}
CMD(Pause) { return nap(L, N(1), "Pause"); }
CMD(WaitForPlayer) { return block(L, W_KEY, 0, "WaitForPlayer"); }
CMD(DialogAppend) {
  dialog_say(S(1));
  return block(L, W_DIALOG, 0, "Dialog");
}
CMD(DialogInstantAppend) {
  dialog_note(S(1));
  return 0;
}
CMD(DialogClear) {
  (void)L;
  dialog_clear();
  return 0;
}
CMD(DialogLoad) {
  char p[160];
  snprintf(p, sizeof p, "Dialogs\\English\\%s", S(1));
  script_dofile(L, p, true);
  return 0;
}
CMD(FadeOut) {
  G.fade_target = 1;
  G.fade_step = 1 / (5 / TICK_R);
  return block(L, W_FADE, 0, "FadeOut");
}
CMD(FadeIn) {
  G.fade_target = 0;
  G.fade_step = 1 / (5 / TICK_R);
  return block(L, W_FADE, 0, "FadeIn");
}
CMD(InventoryButtonShow3D) {
  (void)L;
  lv_set_bool("Flag_InventoryButtonShowing", true);
  return 0;
}
CMD(InventoryButtonHide3D) {
  (void)L;
  lv_set_bool("Flag_InventoryButtonShowing", false);
  return 0;
}
CMD(ObjectivesButtonShow3D) {
  (void)L;
  lv_set_bool("Flag_ObjectivesButtonShowing", true);
  return 0;
}
CMD(ObjectivesButtonHide3D) {
  (void)L;
  lv_set_bool("Flag_ObjectivesButtonShowing", false);
  return 0;
}
CMD(ItemGiveBinding) {
  const char *n = S(1);
  double d = N(2), v = lv_num(n) + d;
  lv_set_num(n, v);
  if (d != 0) toast_item(n, (int)d);
  return 0;
}
CMD(SlotReady) {
  lua_pushnumber(L, 1);
  return 1;
}
/* for failure.xml */
static void slot_note(int slot, bool writing) {
  lv_set_num("SaveDataSlot", slot);
  lv_set_bool("SaveDataWriting", writing);
}
CMD(SlotSave) {
  slot_note((int)N(2), true);
  lv_set_num("SaveDataResult", slot_save(S(1), (int)N(2)));
  return 0;
}
CMD(SlotLoad) {
  slot_note((int)N(2), false);
  lv_set_num("SaveDataResult", slot_load(S(1), (int)N(2)));
  return 0;
}
CMD(SlotErase) {
  slot_erase((int)N(1));
  lv_set_num("SaveDataResult", 0);
  return 0;
}
CMD(False) {
  lua_pushboolean(L, 0);
  return 1;
}
CMD(MusicPlay) {
  music_play((int)N(1));
  return 0;
}
CMD(MusicStop) {
  (void)L;
  music_stop();
  return 0;
}
CMD(SoundLoad) {
  sound_load((int)N(1));
  return 0;
}
CMD(SoundFree) {
  sound_free((int)N(1));
  return 0;
}
CMD(SoundPlay) {
  sound_play((int)N(1));
  return 0;
}
CMD(SoundStop) {
  sound_stop((int)N(1));
  return 0;
}
CMD(MusicVolumeSet) {
  opt.music = (int)N(1);
  return 0;
}
CMD(SoundVolumeSet) {
  opt.sound = (int)N(1);
  return 0;
}
/* belongs to a subsystem that the native UI replaces */
CMD(Quiet) {
  (void)L;
  return 0;
}
CMD(Missing) { /* not used by any shipped script; report it once */
  const char *n = lua_tostring(L, lua_upvalueindex(1));
  if (!lua_toboolean(L, lua_upvalueindex(2))) {
    wf_log("warning: command %s is not implemented", n);
    lua_pushboolean(L, 1);
    lua_replace(L, lua_upvalueindex(2));
  }
  return 0;
}

static const luaL_Reg cmds[] = {
#define R(n) {#n, c_##n}
    R(Flash_DoFlashUI),
    R(Random),
    R(GetTime),
    R(Halt),
    R(dofile),
    R(print),
    R(DebugMessage),
    R(DebugMessageTitled),
    R(AreaGo3D),
    R(ActorAddNamed3D),
    R(ActorAdd3D),
    R(ActorRemove3D),
    R(MoveToNode3D),
    R(AnimLoop3D),
    R(AnimStart3D),
    R(AnimPlay3D),
    R(FaceNode3D),
    R(FaceActor3D),
    R(TransformSetToNode3D),
    R(ActorPause3D),
    R(BatchBegin),
    R(BatchExecute),
    R(ActorIsWithinNode3D),
    R(ActorSetUpdateDistance3D),
    R(NodeRemove3D),
    R(NodeRestore3D),
    R(NodeDelete3D),
    R(CameraAttachToNode3D),
    R(CameraFollowActor3D),
    R(Pause),
    R(WaitForPlayer),
    R(DialogAppend),
    R(DialogInstantAppend),
    R(DialogClear),
    R(DialogLoad),
    R(FadeOut),
    R(FadeIn),
    R(InventoryButtonShow3D),
    R(InventoryButtonHide3D),
    R(ObjectivesButtonShow3D),
    R(ObjectivesButtonHide3D),
    R(ItemGiveBinding),
    R(SlotReady),
    R(SlotSave),
    R(SlotLoad),
    R(SlotErase),
    R(MusicPlay),
    R(MusicStop),
    R(MusicVolumeSet),
    R(SoundLoad),
    R(SoundFree),
    R(SoundPlay),
    R(SoundStop),
    R(SoundVolumeSet),
    {"GetTick", c_GetTime},
    {"WifiIsActive", c_False},
    {"WifiReset", c_Quiet},
    {"WifiStop", c_Quiet},
    {"WifiSendNames", c_Quiet},
    {"WifiLuaFlush", c_Quiet},
    {"WifiSwitchToLuaMode", c_Quiet},
    {"WifiSwitchToGameMode", c_Quiet},
    {"FontLoad", c_Quiet},
    {"FontUnload", c_Quiet},
    {"FontSet", c_Quiet},
    {"FontSetSpacing", c_Quiet},
    {"FontDrawText", c_Quiet},
    {"FontDrawTextCenteredX", c_Quiet},
    {"FontClearText", c_Quiet},
    {"ClearText", c_Quiet},
    {"FontShowText", c_Quiet},
    {"DebugMenu", c_Quiet},
    {"DialogWindowSet", c_Quiet},
};
static const char *missing[] = {
    "GetBuildTime",        "GetFrameCounter",       "AreaClose3D",
    "AreaPause3D",         "AreaUnpause3D",         "AreaReload3D",
    "MoveToPoint3D",       "TransformSetToActor3D", "ActorFleeActor3D",
    "ActorStop3D",         "DialogFinish",          "DialogIsTyping",
    "ActorRenderSet",      "WifiStartParent",       "WifiStartChild",
    "WifiChildRefresh",    "WifiSetParentNames",    "WifiParentRefresh",
    "WifiConnectToParent", "WifiBroadcast",         "WifiClientRespond",
    "WifiGetSlot",         "WifiCountConnected",    "WifiSetName",
    "WifiGotNames",        "RandomSeedSet",         "RandomSeed1Get",
    "RandomSeed2Get",      "MinigameUnpause",       "MinigameExit",
    "MinigameRestart"};

void script_init(void) {
  lua_bytes = 0;
  steps_left = STEPS;
  tripped = false;
  npatches = 0;
  L0 = lua_newstate(lua_memory, NULL);
  if (!L0) wf_fatal("There is not enough memory.");
  lua_atpanic(L0, panic);
  if (mods_used())
    lua_sethook(L0, count, LUA_MASKCOUNT,
                STEP); /* threads take the hook over */
  static const luaL_Reg libs[] = {{"", luaopen_base},
                                  {"table", luaopen_table},
                                  {"string", luaopen_string},
                                  {"math", luaopen_math},
                                  {"debug", luaopen_debug}};
  for (int i = 0; i < COUNT(libs); i++) {
    lua_pushcfunction(L0, libs[i].func);
    lua_pushstring(L0, libs[i].name);
    lua_call(L0, 1, 0);
  }
  lua_getglobal(L0, "debug");
  lua_getfield(L0, -1, "traceback");
  tracer = luaL_ref(L0, LUA_REGISTRYINDEX);
  lua_pop(L0, 1);
  lua_getglobal(L0, "setfenv");
  lent = luaL_ref(L0, LUA_REGISTRYINDEX);
  /* What could reach files, the inside of the program or past the limits is
   * taken away. No script of the game uses it. */
  static const char *const no[] = {"debug",    "coroutine",      "loadfile",
                                   "load",     "getfenv",        "setfenv",
                                   "newproxy", "collectgarbage", "gcinfo"};
  for (int i = 0; i < COUNT(no); i++) {
    lua_pushnil(L0);
    lua_setglobal(L0, no[i]);
  }
  lua_register(L0, "loadstring", c_loadstring);
  for (int i = 0; i < COUNT(cmds); i++)
    lua_register(L0, cmds[i].name, cmds[i].func);
  for (int i = 0; i < COUNT(missing); i++) {
    lua_pushstring(L0, missing[i]);
    lua_pushboolean(L0, 0);
    lua_pushcclosure(L0, c_Missing, 2);
    lua_setglobal(L0, missing[i]);
  }
}
/* False: a script of a package kept the game from starting. That package is
 * switched off now, and everything has to begin again. */
static bool stuck(const char *file) {
  int o = vfs_owner(file);
  const Mod *m = NULL;
  for (int i = 0; i < mods_count() && o; i++)
    if (mods_at(i)->no == o) m = mods_at(i);
  if (!m) wf_fatal("The game script %s could not be started.", file);
  char b[320];
  snprintf(b, sizeof b, "The game cannot start with its script %.100s.", file);
  mods_fail(m, b);
  return true;
}
bool script_core(void) {
  static const char *files[] = {
      "Scripts\\Save.lua",   "Scripts\\SaveString.lua", "Scripts\\Commands.lua",
      "Scripts\\Sounds.lua", "Scripts\\Music.lua",      "Scripts\\main.lua"};
  static const char *tables[] = {"LuaVar",       "LuaVarShared", "Area",
                                 "Actor",        "Traps",        "Dialogs",
                                 "AmbientSounds"};
  for (int i = 0; i < COUNT(tables); i++) {
    lua_newtable(L0);
    lua_setglobal(L0, tables[i]);
  }
  for (int i = 0; i < COUNT(files); i++)
    if (!script_dofile(L0, files[i], true) && stuck(files[i])) return false;
  return true;
}
bool script_boot(void) {
  if (!script_core()) return false;
  begin(&t_main);
  if (!push_fn(t_main.L, NULL, "OnStartup")) {
    script_kill(&t_main);
    stuck("Scripts\\main.lua");
    return false;
  }
  run(&t_main, 0);
  return true;
}
void script_quit(void) {
  script_kill(&t_cb);
  script_kill(&t_main);
  lua_close(L0);
  L0 = NULL;
  screen_wanted[0] = 0;
  G.last_callback[0] = 0;
}
