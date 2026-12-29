/* Achievements. Which ones there are and when they are earned is in
   ui/achievements.xml: a line of Lua for each, which looks at what the scripts
   of the game keep anyway. Here they are asked, remembered, shown and passed on
   to whoever else keeps achievements: RecompLauncher (launcher.c) or the system
   (sys.achieved).

   They are asked only while one of the three notebooks is open. Free Play and
   the mysteries of packages do not count. What was earned is kept in
   achievements.txt beside the notebooks, one "id = date" in each line, and is
   not lost if a notebook is begun again. */
#include "ui.h"
#include "gui.h"
#include "xml.h"
#include "achieve.h"
#include "launcher.h"
#include <SDL3/SDL.h>

static const char KEPT[] = "achievements.txt", HEAD[] = "kit-achievements 1\n";
/* seconds that a notice stays: the last one, and one that others wait for */
enum { LONG = 6, SHORT = 4 };
typedef struct {
  char id[32], date[12];
} Earned;
static struct {
  Earned list[128];
  int n;
  bool read; /* also those that achievements.xml does not know any more */
  int slot;  /* the notebook that LuaVar belongs to, or 0 */
  int next;  /* the one that is asked in the next tick */
  int wait[16], nwait;
  View *v;
  float left;
} ac;

static const char *id_of(int i) { return xml_get(gui_award(i), "id", ""); }
static const Earned *earned(const char *id) {
  for (int i = 0; i < ac.n; i++)
    if (!strcmp(ac.list[i].id, id)) return &ac.list[i];
  return NULL;
}

static void read_kept(void) {
  size_t n;
  char *d = opt.nosave ? NULL : save_read(KEPT, &n), *s = d;
  ac.read = true;
  if (!d) return;
  if (!strncmp(d, HEAD, sizeof HEAD - 1))
    for (s += sizeof HEAD - 1; *s && ac.n < COUNT(ac.list);
         s += strcspn(s, "\n"), s += *s == '\n') {
      Earned e = {0};
      if (SDL_sscanf(s, "%31[a-z0-9-] = %11[0-9-]", e.id, e.date) >= 1 &&
          !earned(e.id))
        ac.list[ac.n++] = e;
    }
  else
    wf_log("warning: %s is not a list of achievements", KEPT);
  SDL_free(d);
}
static void write_kept(void) {
  static char b[sizeof HEAD + COUNT(ac.list) * 48];
  size_t n = (size_t)snprintf(b, sizeof b, "%s", HEAD);
  if (opt.nosave) return;
  for (int i = 0; i < ac.n; i++)
    n += (size_t)snprintf(b + n, sizeof b - n, "%s = %s\n", ac.list[i].id,
                          ac.list[i].date);
  save_write(KEPT, b, n);
}

/* ---- for the screens ---- */

static void field(const char *k, const char *v) {
  lua_pushstring(L0, v);
  lua_setfield(L0, -2, k);
}
static void push_award(int i) { /* { id, name, text, grade, icon, date };
                                   without a date it has not been earned */
  static const char *const keys[] = {"id", "name", "text", "grade", "icon"};
  const Earned *e = earned(id_of(i));
  lua_newtable(L0);
  for (int k = 0; k < COUNT(keys); k++)
    field(keys[k], xml_get(gui_award(i), keys[k], ""));
  if (e) field("date", e->date);
}
static void publish(void) { /* ui.achievements: a list, in which each can also
                               be found by its id */
  gui_push_host(L0);
  lua_getfield(L0, -1, "ui");
  lua_newtable(L0);
  for (int i = 0; i < gui_awards(); i++) {
    push_award(i);
    lua_pushvalue(L0, -1);
    lua_rawseti(L0, -3, i + 1);
    lua_setfield(L0, -2, id_of(i));
  }
  lua_setfield(L0, -2, "achievements");
  lua_pop(L0, 2);
}

/* ---- earning them ---- */

/* True if somebody else shows it to the player. earlier: it was earned before
 * now, and only comes to light. */
static bool pass_on(int i, bool earlier) {
  return sys.achieved ? sys.achieved(i, id_of(i), earlier)
                      : launcher_event(id_of(i), earlier);
}
static void earn(int i, bool earlier) {
  if (ac.n == COUNT(ac.list)) return;
  Earned *e = &ac.list[ac.n++];
  SDL_Time now;
  SDL_DateTime t = {0};
  if (SDL_GetCurrentTime(&now)) SDL_TimeToDateTime(now, &t, true);
  snprintf(e->id, sizeof e->id, "%s", id_of(i));
  snprintf(e->date, sizeof e->date, "%04d-%02d-%02d", clampi(t.year, 0, 9999),
           clampi(t.month, 0, 12), clampi(t.day, 0, 31));
  wf_log("achievement: %s%s", xml_get(gui_award(i), "name", ""),
         earlier ? " (from earlier)" : "");
  write_kept();
  publish();
  if (!pass_on(i, earlier) && ac.nwait < COUNT(ac.wait))
    ac.wait[ac.nwait++] = i;
}
static bool due(int i) { return !earned(id_of(i)) && gui_award_due(i); }
static void ask_all(bool earlier) {
  for (int i = 0; i < gui_awards(); i++)
    if (due(i)) earn(i, earlier);
}

void achieve_load(void) {
  const bool first = !ac.read;
  if (first) read_kept();
  ac.nwait = 0;
  publish();
  if (first)
    for (int i = 0; i < gui_awards(); i++)
      if (earned(id_of(i))) pass_on(i, true);
}
void achieve_tick(void) {
  if (opt.visiting)
    ac.slot = 0; /* LuaVar holds what happens in Free Play from now on, until a
                    notebook is loaded again */
  if (!ac.slot || lv_num("SlotGame") != ac.slot) return;
  if (ac.next < gui_awards()) {
    if (due(ac.next++))
      ask_all(false); /* two can come together: then in the order of the list */
  } else {
    ac.next = 0;
    gui_award_call("watch");
  }
}
void achieve_saving(int slot) {
  ac.slot = slot <= 3 ? slot : 0;
  if (ac.slot) gui_award_call("watch");
}
void achieve_loaded(int slot) {
  ac.slot = slot <= 3 ? slot : 0;
  if (!ac.slot) return;
  launcher_save_loaded();
  gui_award_call("opened");
  ask_all(true);
}

/* ---- the notice ---- */

static void show(void) { /* the first one that waits */
  gui_push_host(L0);
  push_award(ac.wait[0]);
  ac.left = ac.nwait > 1 ? SHORT : LONG;
  lua_pushnumber(L0, ac.left);
  lua_setfield(L0, -2, "seconds");
  lua_setfield(L0, -2, "achieved");
  lua_pop(L0, 1);
  memmove(ac.wait, ac.wait + 1, sizeof *ac.wait * (size_t)--ac.nwait);
  if (!(ac.v = gui_open("achieved"))) {
    wf_log("warning: ui/screens/achieved.xml is missing");
    ac.nwait = 0;
  }
}
void achieve_draw(float dt) {
  if (!ac.v && ac.nwait) show();
  if (!ac.v) return;
  gui_draw(ac.v, dt);
  if ((ac.left -= dt) <= 0) {
    gui_close(ac.v);
    ac.v = NULL;
  }
}
void achieve_forget(void) {
  if (ac.v) gui_close(ac.v);
  ac.v = NULL;
  ac.slot = ac.nwait = 0;
}
