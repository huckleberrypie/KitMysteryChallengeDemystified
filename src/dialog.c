/* What is being said, noted and announced. How it looks is in
 * ui/screens/hud.xml. */
#include "ui.h"
#include "gui.h"
#include <SDL3/SDL.h>

static struct {
  bool on, note, pad;
  char who[64], raw[2048], text[2048];
  float reveal;
  int total;
  float open;
  double hold;
} dlg;
static char *cap_out;
static size_t cap_len;
static char *logv[256];
static int nlog;

/* The words can name keys or buttons, so they are chosen again when the player
 * changes to the other device. */
static void word(void) {
  char *n = gui_reword(dlg.raw);
  const char *b = n ? n : dlg.raw, *t = b;
  dlg.who[0] = 0;
  dlg.pad = In.pad;
  /* "<font=ArialBold>Kit:</font> text" names the speaker. */
  const char *e = strstr(b, ":</font>");
  if (!strncmp(b, "<font=ArialBold>", 16) && e && e - b - 16 < 48) {
    snprintf(dlg.who, sizeof dlg.who, "%.*s", (int)(e - b - 16), b + 16);
    t = e + 8;
  }
  while (*t == ' ') t++;
  bool all = dlg.reveal >= (float)dlg.total;
  snprintf(dlg.text, sizeof dlg.text, "%s", t);
  dlg.total = text_length(dlg.text);
  if (all) dlg.reveal = (float)dlg.total;
  free(n);
}
static void set_text(const char *s, bool note) {
  /* A counter: the same note with another end takes its place, and it is not
   * written from the beginning again. */
  size_t same = 0;
  while (s[same] && s[same] == dlg.raw[same]) same++;
  const bool counts =
      note && dlg.on && dlg.note && same >= 10 && same * 2 > strlen(s);
  const float shown = dlg.reveal;
  snprintf(dlg.raw, sizeof dlg.raw, "%s", s);
  word();
  dlg.on = true;
  dlg.note = note;
  dlg.reveal = counts ? shown : 0;
  dlg.hold = 0;
  if (counts && nlog) SDL_free(logv[--nlog]);
  if (nlog == COUNT(logv)) {
    SDL_free(logv[0]);
    memmove(logv, logv + 1, sizeof logv - sizeof *logv);
    nlog--;
  }
  char *n = gui_reword(s);
  logv[nlog++] = SDL_strdup(n ? n : s);
  free(n);
}
void dialog_capture(char *o, size_t n) {
  cap_out = o;
  cap_len = n;
  if (o) o[0] = 0;
}
void dialog_say(const char *s) { set_text(s, false); }
void dialog_note(const char *s) {
  if (cap_out) {
    size_t n = strlen(cap_out);
    char *w = gui_reword(s);
    snprintf(cap_out + n, cap_len - n, "%s\n", w ? w : s);
    free(w);
    return;
  }
  if (*s && strspn(s, " \n") != strlen(s)) set_text(s, true);
}
void dialog_clear(void) { dlg.on = false; }
const char *dialog_text(void) { return dlg.on ? dlg.raw : ""; }
bool dialog_active(void) { return dlg.on && !dlg.note; }
int dialog_log_count(void) { return nlog; }
const char *dialog_log_line(int i) { return logv[i]; }

void dialog_tick(void) {
  static const float cps[] = {30, 55, 110, 100000};
  if (!dlg.on) return;
  if (dlg.reveal < (float)dlg.total)
    dlg.reveal += cps[clampi(opt.text_speed, 0, 3)] / TICK_HZ;
  else
    dlg.hold += TICK_DT;
  if (dlg.note) {
    if (dlg.hold > 6 || In.advance) dlg.on = false;
    return;
  }
  if (In.advance || In.click || In.interact) {
    if (dlg.reveal < (float)dlg.total)
      dlg.reveal = (float)dlg.total;
    else {
      /* The panel stays up if the next line follows in the same tick, so a
       * conversation does not flicker. */
      dlg.on = false;
      In.advance = In.click = In.interact = false;
      script_wake(W_DIALOG);
    }
  }
}

/* ---- toasts, area title, audio stand-ins ---- */

static struct {
  char s[96];
  float t;
} toasts[5];
static char title[64];
static float title_t = 99;
void toast(const char *s) {
  memmove(toasts + 1, toasts, sizeof toasts - sizeof *toasts);
  snprintf(toasts[0].s, sizeof toasts[0].s, "%s", s);
  toasts[0].t = 4;
}
void toast_item(const char *item, int n) {
  char b[96], k[80];
  const char *id = !strncmp(item, "Item_", 5) ? item + 5 : item;
  if (!strcmp(id, "Money"))
    snprintf(b, sizeof b, "%s $%d.%02d", n < 0 ? "Spent" : "Received",
             abs(n) / 100, abs(n) % 100);
  else {
    snprintf(k, sizeof k, "%s_Label", id);
    const char *l = lua_global_str("InventoryItems", k);
    char name[64];
    if (*l)
      snprintf(name, sizeof name, "%s", l);
    else {
      size_t j = 0;
      for (const char *p = id; *p && j < 60; p++) {
        if (p > id && *p >= 'A' && *p <= 'Z') name[j++] = ' ';
        name[j++] = *p;
      }
      name[j] = 0;
    }
    if (abs(n) > 1)
      snprintf(b, sizeof b, "%s %d %s", n < 0 ? "Gave" : "Received", abs(n),
               name);
    else
      snprintf(b, sizeof b, "%s %s", n < 0 ? "Gave" : "Received", name);
  }
  toast(b);
}
void area_title(const char *a) {
  snprintf(title, sizeof title, "%s", a);
  title_t = 0;
}
/* Playback is still to be written (see the roadmap); the ids are logged so that
 * scripts can be checked. */

/* ---- for the screen files ---- */

void dialog_animate(float dt) {
  if (dlg.on && dlg.pad != In.pad) word();
  dlg.open += ((dlg.on ? 1.f : 0.f) - dlg.open) * fminf(1, dt * 14);
  if (!dlg.on && dlg.open < 0.02f) dlg.open = 0;
  for (int i = 0; i < COUNT(toasts); i++)
    if (toasts[i].t > 0) toasts[i].t -= dt;
  title_t += dt;
}
static void num(lua_State *L, const char *k, double v) {
  lua_pushnumber(L, v);
  lua_setfield(L, -2, k);
}
static void str(lua_State *L, const char *k, const char *v) {
  lua_pushstring(L, v);
  lua_setfield(L, -2, k);
}
static void flag(lua_State *L, const char *k, bool v) {
  lua_pushboolean(L, v);
  lua_setfield(L, -2, k);
}
void dialog_publish(lua_State *L) {
  lua_newtable(L); /* the panel closes at once; opening slides in */
  flag(L, "visible", dlg.open >= 0.02f && (dlg.on || dlg.open >= 0.99f));
  flag(L, "talking", dialog_active());
  flag(L, "note", dlg.note);
  flag(L, "done", dlg.reveal >= (float)dlg.total);
  num(L, "open", dlg.open);
  num(L, "shown", floorf(dlg.reveal));
  str(L, "who", dlg.who);
  str(L, "text", dlg.text);
  lua_setfield(L, -2, "dialog");
  lua_newtable(L);
  int n = 0;
  for (int i = 0; i < COUNT(toasts); i++)
    if (toasts[i].t > 0) {
      lua_newtable(L);
      str(L, "text", toasts[i].s);
      num(L, "time", toasts[i].t);
      lua_rawseti(L, -2, ++n);
    }
  lua_setfield(L, -2, "toasts");
  lua_newtable(L);
  str(L, "area", title);
  num(L, "time", title_t);
  lua_setfield(L, -2, "title");
}
