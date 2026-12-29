/* The console for trying things out: the log comes out, commands and Lua go in.
   There are two ways to it, and both are off unless they are asked for: --dev
   opens a window of the system beside the game, --devtilde lets the tilde key
   pull it down over the picture. How that one looks is in
   ui/screens/console.xml. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#include <windows.h>
#endif
#include "ui.h"
#include "gui.h"
#include "launcher.h"
#include <SDL3/SDL.h>

enum { LINE = 256, PAST = 32 };
static struct {
  bool developer, allowed, open, fresh, window;
  float slide;
  int up;
  View *v; /* fresh: the key has just been pressed, and its letter is still to
              come; slide: 0 to 1; up: lines scrolled back */
  char line[LINE], past[PAST][LINE];
  int npast, at;
  char todo[32][LINE];
  int ntodo;
} con;

/* ---- commands ---- */

static void c_area(char *a) {
  char n[48] = "", e[48] = "", m[48] = "";
  if (SDL_sscanf(a, "%47s %47s %47s", n, m, e) < 1) {
    wf_log("area NAME [MYSTERY] [NODE]");
    return;
  }
  int i = area_by_name(n);
  if (i < 0) {
    wf_log("There is no area %s. The command \"areas\" lists them.", n);
    return;
  }
  opt.visiting = opt.anywhere = true;
  screen_goto(area_at(i), e, *m ? m : NULL);
  wf_log("Nothing is saved until you are back in the main menu.");
}
static void c_areas(char *a) {
  (void)a;
  char b[900] = "";
  size_t n = 0;
  for (int i = 0; i < area_count() && n < sizeof b - 60; i++)
    n += (size_t)snprintf(b + n, sizeof b - n, "%s%s", i ? ", " : "",
                          area_at(i));
  wf_log("%s", b);
}
static void c_where(char *a) {
  (void)a;
  Actor *p = actor_find("Player");
  if (!screen_in_game() || !p) {
    wf_log("screen %s", screen_name());
    return;
  }
  wf_log("%s, entry %s, mystery %s: %s at %.2f %.2f %.2f", G.area, G.entry,
         lv_str("Number_Mystery"), p->type, p->m.t.x, p->m.t.y, p->m.t.z);
}
static void c_actors(char *a) {
  (void)a;
  for (int i = 0; i < G.nactor; i++) {
    const Actor *p = G.actors[i];
    wf_log("%s (%s) at %.2f %.2f %.2f, %s", p->name, p->type, p->m.t.x,
           p->m.t.y, p->m.t.z, p->anims[p->cur].name);
  }
  if (!G.nactor) wf_log("nobody is here");
}
static void c_spots(char *a) { /* the nodes where a script can put people,
                                  begin, or let somebody walk to */
  char b[200] = "";
  size_t n = 0;
  int found = 0;
  if (!G.loaded) {
    wf_log("no place is loaded");
    return;
  }
  for (int i = 1; i <= G.model->n; i++) {
    const Node *o = &G.model->nodes[i];
    if (o->type != 0x14 || !o->name || !strncmp(o->name, "Trap_", 5) ||
        (*a && !SDL_strcasestr(o->name, a)))
      continue;
    if (n + strlen(o->name) + 3 > 110) {
      wf_log("%s", b);
      n = 0;
    }
    n += (size_t)snprintf(b + n, sizeof b - n, "%s%s", n ? ", " : "", o->name);
    found++;
    if (n >= sizeof b) n = sizeof b - 1;
  }
  if (n) wf_log("%s", b);
  if (!found) wf_log("there is no such spot here");
}
static void c_things(char *a) {
  (void)a;
  char b[900] = "";
  size_t n = 0;
  for (int i = 0; i < G.ntarget && n < sizeof b - 90; i++)
    n += (size_t)snprintf(b + n, sizeof b - n, "%s%s", i ? ", " : "",
                          G.targets[i].handler);
  wf_log("%s", n ? b : "there is nothing to use here");
}
static void c_tap(char *a) {
  if (!screen_in_game() || !area_tap_name(a))
    wf_log("%s cannot be used now. The command \"things\" lists what is here.",
           *a ? a : "Nothing");
}
static void c_give(char *a) {
  char n[48] = "", b[120];
  int k = 1;
  if (SDL_sscanf(a, "%47s %d", n, &k) < 1) {
    wf_log("give ITEM [NUMBER], for example: give Money 250");
    return;
  }
  snprintf(b, sizeof b, "ItemGiveBinding('Item_%s', %d)",
           !SDL_strncasecmp(n, "Item_", 5) ? n + 5 : n, k);
  script_eval(b);
}
static void c_debug(char *a) {
  (void)a;
  G.show_debug = !G.show_debug;
}
static void c_boxes(char *a) {
  (void)a;
  G.show_traps = !G.show_traps;
}
static void c_noclip(char *a) {
  (void)a;
  G.god_noclip = !G.god_noclip;
  wf_log("walls and floors are %s", G.god_noclip ? "ignored" : "back");
}
static void c_reload(char *a) {
  (void)a;
  screens_reload();
}
static void c_mem(char *a) {
  (void)a;
  wf_log("%s", memory_text());
}
static void c_clear(char *a) {
  (void)a;
  wf_log_clear();
}
static void c_quit(char *a) {
  (void)a;
  ui_quit = true;
}
static void c_help(char *a);
static const struct {
  const char *name, *what;
  void (*run)(char *);
} CMDS[] = {
    {"help", "this list", c_help},
    {"area", "NAME [MYSTERY] [NODE]: go there, without saving", c_area},
    {"areas", "the names of all areas", c_areas},
    {"where", "area, node and place of Kit", c_where},
    {"actors", "who is here", c_actors},
    {"things", "what can be used here", c_things},
    {"spots", "[TEXT]: names of spots for people, for example: spots Spawn",
     c_spots},
    {"tap", "NAME: use a thing or talk to somebody", c_tap},
    {"give", "ITEM [NUMBER]: for example give Money 250", c_give},
    {"debug", "debug information, like F3", c_debug},
    {"boxes", "boxes of traps and things, like F4", c_boxes},
    {"noclip", "walk through walls", c_noclip},
    {"reload", "read the interface files and the packages again, like F5",
     c_reload},
    {"mem", "memory in use", c_mem},
    {"clear", "empty the console", c_clear},
    {"quit", "end the game", c_quit}};
static void c_help(char *a) {
  (void)a;
  for (int i = 0; i < COUNT(CMDS); i++)
    wf_log("  %-8s %s", CMDS[i].name, CMDS[i].what);
  wf_log(
      "Anything else is Lua: LuaVar.Item_Money    opt.fps = true    for k in pairs(LuaVar) do print(k) end");
}

static void show_value(int i) {
  if (!lua_istable(L0, i)) {
    wf_log("%s", lua_isboolean(L0, i)
                     ? (lua_toboolean(L0, i) ? "true" : "false")
                 : lua_tostring(L0, i) ? lua_tostring(L0, i)
                                       : luaL_typename(L0, i));
    return;
  }
  int n = 0;
  for (lua_pushnil(L0); lua_next(L0, i); lua_pop(L0, 1))
    if (++n <= 40) {
      lua_pushvalue(L0, -2);
      lua_pushvalue(L0, -2);
      const char *k = lua_tostring(L0, -2),
                 *v = lua_isboolean(L0, -1)
                          ? (lua_toboolean(L0, -1) ? "true" : "false")
                          : lua_tostring(L0, -1);
      wf_log("  %s = %s", k ? k : "?", v ? v : luaL_typename(L0, -1));
      lua_pop(L0, 2);
    }
  if (n > 40)
    wf_log("  and %d more", n - 40);
  else if (!n)
    wf_log("  an empty table");
}
static int env = LUA_NOREF;
static void lua_line(
    const char *s) { /* names are those of the screen files and of the game's
                        scripts; new ones go to the scripts */
  int top = lua_gettop(L0);
  char c[LINE + 8];
  snprintf(c, sizeof c, "return %s", s);
  if (env == LUA_NOREF) {
    lua_newtable(L0);
    lua_newtable(L0);
    gui_push_host(L0);
    lua_setfield(L0, -2, "__index");
    lua_pushvalue(L0, LUA_GLOBALSINDEX);
    lua_setfield(L0, -2, "__newindex");
    lua_setmetatable(L0, -2);
    env = luaL_ref(L0, LUA_REGISTRYINDEX);
  }
  if (luaL_loadbuffer(L0, c, strlen(c), "=console")) {
    lua_settop(L0, top);
    if (luaL_loadbuffer(L0, s, strlen(s), "=console")) {
      wf_log("error: %s", lua_tostring(L0, -1));
      lua_settop(L0, top);
      return;
    }
  }
  lua_rawgeti(L0, LUA_REGISTRYINDEX, env);
  lua_setfenv(L0, -2);
  if (lua_pcall(L0, 0, LUA_MULTRET, 0))
    wf_log("error: %s", lua_tostring(L0, -1) ? lua_tostring(L0, -1) : "?");
  else
    for (int i = top + 1, last = lua_gettop(L0); i <= last; i++) show_value(i);
  lua_settop(L0, top);
}
static void run(char *s) {
  s += strspn(s, " \t");
  for (size_t n = strlen(s); n && strchr(" \t\r\n", s[n - 1]);) s[--n] = 0;
  if (!*s) return;
  wf_log("> %s", s);
  const char *reply = gui_cheat_reply(s);
  if (reply) {
    wf_log("%s", reply);
    return;
  }
  launcher_casual("console");
  size_t l = strcspn(s, " ");
  const char *rest = s + l + strspn(s + l, " ");
  if (*rest != '=' && *rest != '(')
    for (int i = 0; i < COUNT(CMDS); i++)
      if (strlen(CMDS[i].name) == l && !strncmp(s, CMDS[i].name, l)) {
        char a[LINE];
        snprintf(a, sizeof a, "%s", rest);
        CMDS[i].run(a);
        return;
      }
  lua_line(s);
}
static Uint32 typed_line;
static void listen(void); /* typed_line: the event that brings a line from the
                             thread of the window */
void console_add(const char *s) {
  if (con.ntodo < COUNT(con.todo))
    snprintf(con.todo[con.ntodo++], LINE, "%s", s);
}
void console_tick(void) {
  if (con.window) {
    con.window = false;
    listen();
  }
  con.fresh = false;
  for (int i = 0; i < con.ntodo; i++) run(con.todo[i]);
  con.ntodo = 0;
}

/* ---- over the picture ---- */

void console_allow(void) { con.developer = con.allowed = true; }
bool console_developer(void) { return con.developer; }
bool console_open(void) { return con.open; }
static void toggle(void) {
  con.open = !con.open;
  con.fresh = true;
  con.up = 0;
  con.at = con.npast;
  if (!con.v && !(con.v = gui_open("console"))) {
    wf_log("warning: ui/screens/console.xml is missing");
    con.allowed = con.open = false;
  }
}
bool console_text(const char *s) {
  if (con.fresh) return true;
  if (!con.open) return false;
  size_t n = strlen(con.line);
  for (; *s && n + 1 < LINE; s++)
    if (*s >= 32 && *s < 127) {
      con.line[n++] = *s;
      con.line[n] = 0;
    }
  return true;
}
static void recall(int by) {
  int first = con.npast > PAST ? con.npast - PAST : 0;
  con.at = clampi(con.at + by, first, con.npast);
  snprintf(con.line, LINE, "%s",
           con.at < con.npast ? con.past[con.at % PAST] : "");
}
bool console_key(int key, bool shift,
                 bool again) { /* true: the game does not get it */
  if (!con.allowed) return false;
  /* with Shift it types the tilde, which Lua needs */
  if (key == SDL_SCANCODE_GRAVE && !(con.open && shift)) {
    if (!again) toggle();
    return true;
  }
  if (!con.open) return false;
  size_t n = strlen(con.line);
  switch (key) {
    case SDL_SCANCODE_ESCAPE:
      if (!again) toggle();
      break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
      if (n) {
        console_add(con.line);
        snprintf(con.past[con.npast++ % PAST], LINE, "%s", con.line);
        con.at = con.npast;
        con.line[0] = 0;
        con.up = 0;
      }
      break;
    case SDL_SCANCODE_BACKSPACE:
      if (n) con.line[n - 1] = 0;
      break;
    case SDL_SCANCODE_UP:
      recall(-1);
      break;
    case SDL_SCANCODE_DOWN:
      recall(1);
      break;
    case SDL_SCANCODE_PAGEUP:
      con.up += 8;
      break;
    case SDL_SCANCODE_PAGEDOWN:
      con.up -= 8;
      break;
    default:
      break;
  }
  return true;
}
void console_forget(void) {
  if (con.v) gui_close(con.v);
  con.v = NULL;
  con.open = false;
  con.slide = 0;
  env = LUA_NOREF;
}
void console_scroll(float by) { con.up += (int)(by * 3); }
void console_draw(float dt) {
  con.slide = clampf(con.slide + (con.open ? dt : -dt) * 7, 0, 1);
  if (con.slide <= 0 || !con.v) return;
  int n = wf_log_count();
  con.up = clampi(con.up, 0, n > 10 ? n - 10 : 0);
  gui_push_host(L0);
  lua_newtable(L0);
  lua_pushnumber(L0, con.slide);
  lua_setfield(L0, -2, "open");
  lua_pushstring(L0, con.line);
  lua_setfield(L0, -2, "line");
  lua_pushnumber(L0, con.up);
  lua_setfield(L0, -2, "up");
  lua_newtable(L0);
  int from = n - con.up - 30;
  for (int i = from < 0 ? 0 : from, k = 1; i < n - con.up; i++) {
    lua_pushstring(L0, wf_log_line(i));
    lua_rawseti(L0, -2, k++);
  }
  lua_setfield(L0, -2, "lines");
  lua_setfield(L0, -2, "console");
  lua_pop(L0, 1);
  gui_draw(con.v, dt);
}

/* ---- the window of the system ---- */

/* On Windows this program has no console window. window: opens one. Otherwise
 * the log goes to the terminal that it was started from, if there is one. */
static void out(bool window) {
#ifdef _WIN32
  HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
  DWORD t = h && h != INVALID_HANDLE_VALUE ? GetFileType(h) : FILE_TYPE_UNKNOWN;
  if (t == FILE_TYPE_DISK || t == FILE_TYPE_PIPE)
    return; /* somebody else takes the log */
  if (window ? !AllocConsole() : !AttachConsole(ATTACH_PARENT_PROCESS)) return;
  if (!freopen("CONOUT$", "w", stdout) || !freopen("CONOUT$", "w", stderr))
    return;
  if (window) {
    SetConsoleTitleA("Kit: console");
    SetConsoleOutputCP(CP_UTF8);
    if (!freopen("CONIN$", "r", stdin)) return;
  }
#else
  (void)window;
#endif
}
void console_terminal(void) { out(false); }
static int SDLCALL reader(void *u) {
  (void)u;
  char b[LINE];
  while (fgets(b, sizeof b, stdin)) {
    SDL_Event e = {.user = {.type = typed_line, .data1 = SDL_strdup(b)}};
    if (!SDL_PushEvent(&e)) SDL_free(e.user.data1);
  }
  return 0;
}
static void listen(
    void) { /* only now, because SDL takes no events before it has started */
  typed_line = SDL_RegisterEvents(1);
  SDL_Thread *t = typed_line ? SDL_CreateThread(reader, "console", NULL) : NULL;
  if (t)
    SDL_DetachThread(t); /* it waits for the keyboard until the program ends */
}
void console_window(void) {
  out(true);
  con.developer = con.window = true;
  wf_log(
      "Kit: console. Type help for the commands. Closing this window ends the game.");
}
bool console_event(const SDL_Event *e) {
  if (!typed_line || e->type != typed_line) return false;
  console_add(e->user.data1);
  SDL_free(e->user.data1);
  return true;
}