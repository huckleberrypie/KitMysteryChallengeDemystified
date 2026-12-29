/* Save slots, and the folder that they and the options are kept in. SlotSave
   and SlotLoad get a list of LuaVar names from the scripts (SaveString.lua); a
   slot is a text file with one "name<TAB>type<TAB>value" line per variable.
   Results are the scripts' SaveDataResult codes.
   "*mods" is not a variable: it lists the packages that were in use, with their
   versions. Slot 0 holds the volumes and how far the notebooks are, 1 to 3 are
   the notebooks. Those behind them belong to the mysteries of packages, one to
   each, and their files are called after the package. */
#include "ui.h"
#include "mods.h"
#include "achieve.h"
#include <SDL3/SDL.h>

enum { OK = 0, EMPTY = 1, CORRUPT = 2, FAILED = 4 };
static const char HEAD[] = "kit-save 1\n";

static bool save_path(char *o, size_t n, const char *file) {
  static char *pref;
  char *given;
  const char *data = opt.save_dir ? NULL : SDL_getenv("RECOMPLAUNCHER_DATA");
  if (data && *data && SDL_asprintf(&given, "%s/saves", data) > 0)
    opt.save_dir = given; /* RecompLauncher keeps everything of a game together;
                             --saves comes first */
  if (opt.save_dir) {
    SDL_CreateDirectory(opt.save_dir);
    snprintf(o, n, "%s/%s", opt.save_dir, file);
    return true;
  }
  if (!pref) pref = SDL_GetPrefPath("KitNative", "Kit");
  if (!pref) return false;
  snprintf(o, n, "%s%s", pref, file);
  return true;
}
/* The automated player keeps its notebooks in memory: written and read in the
 * same way, but nothing is left behind. */
static struct {
  char name[48];
  char *text;
  size_t n;
} kept[16];
static int keep(const char *file, bool make) {
  for (int i = 0; i < COUNT(kept); i++)
    if (!strcmp(kept[i].name, file)) return i;
  for (int i = 0; make && i < COUNT(kept); i++)
    if (!kept[i].name[0]) {
      snprintf(kept[i].name, sizeof kept[i].name, "%s", file);
      return i;
    }
  return -1;
}
/* Writes next to the old file and swaps, so that a crash cannot leave half a
 * file. */
bool save_write(const char *file, const char *text, size_t n) {
  if (opt.in_memory) {
    int i = keep(file, true);
    if (i < 0) return false;
    SDL_free(kept[i].text);
    kept[i].text = SDL_malloc(n + 1);
    memcpy(kept[i].text, text, n);
    kept[i].text[n] = 0;
    kept[i].n = n;
    return true;
  }
  char p[1024], tmp[1040];
  if (!save_path(p, sizeof p, file)) return false;
  snprintf(tmp, sizeof tmp, "%s.new", p);
  const int was = prof(P_DISK);
  bool ok = SDL_SaveFile(tmp, text, n) && SDL_RenamePath(tmp, p);
  prof(was);
  prof_disk(n, true);
  if (!ok) wf_log("warning: %s could not be written: %s", file, SDL_GetError());
  return ok;
}
char *save_read(const char *file, size_t *n) {
  if (opt.in_memory) {
    int i = keep(file, false);
    if (i < 0) return NULL;
    *n = kept[i].n;
    return SDL_strdup(kept[i].text);
  }
  char p[1024];
  return save_path(p, sizeof p, file) ? (char *)file_load(p, n) : NULL;
}
static const char *slot_file(int slot) {
  static char f[48];
  if (slot > 3)
    snprintf(f, sizeof f, "mystery_%s.txt", mods_of(slot - 3));
  else
    snprintf(f, sizeof f, "slot%d.txt", slot);
  return f;
}
static bool slot_ok(int slot) {
  return slot >= 0 && slot <= 3 + MODS && (slot <= 3 || *mods_of(slot - 3));
}
const char *slot_path(int slot) {
  static char p[1024];
  if (!save_path(p, sizeof p, slot < 0 ? "" : slot_file(slot))) p[0] = 0;
  return p;
}
/* After a failure the player can choose to play on (opt.unsaved). Then failures
 * are not reported any more, but every save is still tried, and it is over when
 * all files could be written. */
static bool failing[4 + MODS];
/* Lines of the loaded slot that no script knows today, because their package is
 * switched off. They are written back, so that nothing is lost until it is
 * switched on again. */
static struct {
  int slot;
  char *text;
  size_t n;
  char mods[4096];
} rest = {.slot = -1};
static bool listed(const char *vars, const char *name) {
  const size_t l = strlen(name);
  for (const char *p = vars; (p = strstr(p, name)); p += l)
    if ((p == vars || p[-1] == ';') && (p[l] == ';' || !p[l])) return true;
  return false;
}
static void rest_clear(int slot) {
  free(rest.text);
  rest.text = NULL;
  rest.n = 0;
  rest.mods[0] = 0;
  rest.slot = slot;
}
/* The mysteries of packages stay among themselves: a slot holds nothing of any
 * other one. */
static const char *slot_case(int slot) {
  return slot > 3 ? mods_of(slot - 3) : "";
}
static bool elsewhere(const Mod *m, int slot) {
  return mods_case_find(m->id) && strcmp(m->id, slot_case(slot));
}
static struct {
  char *s;
  size_t n;
} others;
static void join(char type, const char *name, void *u) {
  (void)type;
  (void)u;
  const size_t l = strlen(name);
  others.s = realloc(others.s, others.n + l + 2);
  if (others.n) others.s[others.n++] = ';';
  memcpy(others.s + others.n, name, l + 1);
  others.n += l;
}
static const char *names_elsewhere(int slot) {
  others.n = 0;
  if (others.s) others.s[0] = 0;
  for (int i = 0; slot && i < mods_used(); i++)
    if (elsewhere(mods_use(i), slot)) mods_saved(mods_use(i), join, NULL);
  return others.s ? others.s : "";
}
static size_t mods_note(char *o, size_t cap,
                        int slot) { /* those in use, and of the others those
                                       that the slot still has something of */
  size_t n = 0;
  o[0] = 0;
  for (int i = 0; i < mods_used(); i++)
    if (!elsewhere(mods_use(i), slot))
      n += (size_t)snprintf(o + n, cap - n, "%s%s %s", n ? ";" : "",
                            mods_use(i)->id, mods_use(i)->version);
  for (const char *p = rest.n ? rest.mods : ""; *p;) {
    const size_t l = strcspn(p, ";"), id = strcspn(p, " ;");
    bool now = false;
    for (int i = 0; i < mods_used(); i++)
      now |= strlen(mods_use(i)->id) == id && !strncmp(mods_use(i)->id, p, id);
    if (!now && n + l + 2 < cap)
      n += (size_t)snprintf(o + n, cap - n, "%s%.*s", n ? ";" : "", (int)l, p);
    p += l + (p[l] == ';');
  }
  return n;
}
const char *save_mods_lost(
    void) { /* the packages of the loaded slot that are not in use, or "" */
  static char o[300];
  size_t n = 0;
  o[0] = 0;
  for (const char *p = rest.mods; *p;) {
    const size_t l = strcspn(p, ";"), id = strcspn(p, " ;");
    bool now = false;
    for (int i = 0; i < mods_used(); i++)
      now |= strlen(mods_use(i)->id) == id && !strncmp(mods_use(i)->id, p, id);
    if (!now && n + id + 3 < sizeof o)
      n += (size_t)snprintf(o + n, sizeof o - n, "%s%.*s", n ? ", " : "",
                            (int)id, p);
    p += l + (p[l] == ';');
  }
  return o;
}
static void to_default(char type, const char *name, void *u) {
  (void)u;
  if (type == 'b')
    lv_set_bool(name, false);
  else if (type == 's')
    lv_set_str(name, "");
  else
    lv_set_num(name, 0);
}
int slot_save(const char *vars, int slot) {
  if (!slot_ok(slot)) return FAILED;
  if (opt.visiting) { /* After a notebook the scripts work out its progress and
                         save slot 0. Free Play does not count, so the number is
                         put back then. */
    static int of;
    static double was;
    char k[16];
    if (slot) of = slot;
    snprintf(k, sizeof k, "Slot%dProgress", of);
    if (slot)
      was = lv_num(k);
    else if (of) {
      lv_set_num(k, was);
      of = 0;
    }
    return OK;
  }
  if (slot) achieve_saving(slot);
  if (opt.nosave) return OK;
  size_t cap = 1 << 16, n = 0;
  char *b = malloc(cap), packs[4096];
  const char *names = vars, *not_here = names_elsewhere(slot);
  if (slot && rest.slot != slot) rest_clear(slot);
  n += (size_t)snprintf(b, cap, "%s", HEAD);
  if (slot && mods_note(packs, sizeof packs, slot))
    n += (size_t)snprintf(b + n, cap - n, "*mods\ts\t%s\n", packs);
  while (*vars) {
    size_t l = strcspn(vars, ";");
    char k[96];
    snprintf(k, sizeof k, "%.*s", (int)l, vars);
    vars += l + (vars[l] == ';');
    if (!k[0] || (*not_here && listed(not_here, k))) continue;
    lua_getglobal(L0, "LuaVar");
    lua_getfield(L0, -1, k);
    int t = lua_type(L0, -1);
    const char *v = t == LUA_TBOOLEAN ? (lua_toboolean(L0, -1) ? "1" : "0")
                    : t == LUA_TNUMBER || t == LUA_TSTRING
                        ? lua_tostring(L0, -1)
                        : NULL;
    if (v) {
      if (n + strlen(k) + strlen(v) * 2 + 8 > cap) {
        cap = cap * 2 + strlen(v) * 2;
        b = realloc(b, cap);
      }
      n += (size_t)sprintf(b + n, "%s\t%c\t", k,
                           t == LUA_TBOOLEAN  ? 'b'
                           : t == LUA_TNUMBER ? 'n'
                                              : 's');
      for (; *v; v++) {
        if (*v == '\n') {
          b[n++] = '\\';
          b[n++] = 'n';
        } else if (*v == '\\') {
          b[n++] = '\\';
          b[n++] = '\\';
        } else
          b[n++] = *v;
      }
      b[n++] = '\n';
    }
    lua_pop(L0, 2);
  }
  for (const char *p = slot ? rest.text : NULL; p && *p;) {
    const size_t l = strcspn(p, "\n") + 1;
    char k[96];
    snprintf(k, sizeof k, "%.*s", (int)strcspn(p, "\t"), p);
    if (!listed(names, k)) {
      if (n + l + 1 > cap) {
        cap = cap * 2 + l;
        b = realloc(b, cap);
      }
      memcpy(b + n, p, l);
      n += l;
    }
    p += l;
  }
  bool ok = save_write(slot_file(slot), b, n);
  free(b);
  failing[slot] = !ok;
  bool any = false;
  for (int i = 0; i < COUNT(failing); i++) any |= failing[i];
  if (!any) opt.unsaved = false;
  return ok || opt.unsaved ? OK : FAILED;
}
static bool there(const char *file) {
  if (opt.in_memory) return keep(file, false) >= 0;
  char p[1024];
  return save_path(p, sizeof p, file) && SDL_GetPathInfo(p, NULL);
}
static int load(const char *vars, int slot) {
  char p[1024];
  if (!slot_ok(slot) || !save_path(p, sizeof p, slot_file(slot))) return FAILED;
  size_t n;
  char *d = save_read(slot_file(slot), &n);
  if (!d) {
    if (!there(slot_file(slot))) return EMPTY;
    wf_log("warning: %s could not be read: %s", slot_file(slot),
           SDL_GetError());
    return FAILED;
  }
  if (n < sizeof HEAD - 1 || strncmp(d, HEAD, sizeof HEAD - 1)) {
    SDL_free(d);
    return CORRUPT;
  }
  /* a package that is new to this slot begins with its own start values */
  if (slot) {
    rest_clear(slot);
    mods_saved(NULL, to_default, NULL);
  }
  for (char *s = d + sizeof HEAD - 1; *s;) {
    char *e = strchr(s, '\n');
    if (!e) break;
    *e = 0;
    char *a = strchr(s, '\t'), *b = a ? strchr(a + 1, '\t') : NULL;
    if (b && !strncmp(s, "*mods\t", 6)) {
      if (slot) snprintf(rest.mods, sizeof rest.mods, "%s", b + 1);
      b = NULL;
    }
    if (b && slot) {
      *a = 0;
      const bool known = listed(vars, s);
      *a = '\t';
      const size_t l = (size_t)(e - s);
      if (!known) {
        rest.text = realloc(rest.text, rest.n + l + 2);
        memcpy(rest.text + rest.n, s, l);
        rest.n += l;
        rest.text[rest.n++] = '\n';
        rest.text[rest.n] = 0;
      }
    }
    if (b) {
      *a = 0;
      char *v = b + 1, *o = v;
      for (char *q = v; *q; q++) {
        if (*q == '\\' && q[1]) {
          q++;
          *o++ = *q == 'n' ? '\n' : *q;
        } else
          *o++ = *q;
      }
      *o = 0;
      if (a[1] == 'b')
        lv_set_bool(s, *v == '1');
      else if (a[1] == 'n')
        lv_set_num(s, SDL_atof(v));
      else
        lv_set_str(s, v);
    }
    s = e + 1;
  }
  SDL_free(d);
  return OK;
}
int slot_load(const char *vars, int slot) {
  if (opt.nosave || opt.visiting) return EMPTY;
  int r = load(vars, slot);
  /* Slot 0 lists which notebooks are in use. If it is lost, they must not look
   * new, because beginning a new one replaces the old. */
  for (int i = 1; !slot && i <= 3; i++)
    if (there(slot_file(i))) {
      char k[16];
      snprintf(k, sizeof k, "Slot%dUsed", i);
      lv_set_bool(k, true);
    }
  if (slot && r == OK) achieve_loaded(slot);
  return r;
}
/* How far a mystery of a package is, from its file. Before the first place has
 * been saved it has not begun. */
int slot_state(int slot) {
  if (opt.nosave || !slot_ok(slot) || slot <= 3) return SLOT_NEW;
  size_t n;
  char *d = save_read(slot_file(slot), &n), want[96];
  if (!d) return there(slot_file(slot)) ? SLOT_BEGUN : SLOT_NEW;
  int r = SLOT_BEGUN;
  if (!strncmp(d, HEAD, sizeof HEAD - 1)) { /* a damaged file has to be opened,
                                               so that the player hears of it */
    snprintf(want, sizeof want, "\nFlag_Mys%sSolved\tb\t1\n", slot_case(slot));
    if (strstr(d, want))
      r = SLOT_SOLVED;
    else {
      snprintf(want, sizeof want, "\nAreaCurrent_Mys%s\ts\t", slot_case(slot));
      const char *p = strstr(d, want);
      if (!p || p[strlen(want)] == '\n') r = SLOT_NEW;
    }
  }
  SDL_free(d);
  return r;
}
void slot_erase(int slot) {
  if (!slot_ok(slot)) return;
  if (rest.slot == slot && !opt.nosave && !opt.visiting) rest_clear(slot);
  if (opt.in_memory) {
    int i = keep(slot_file(slot), false);
    if (i >= 0) {
      SDL_free(kept[i].text);
      kept[i].text = NULL;
      kept[i].name[0] = 0;
    }
    return;
  }
  char p[1024];
  if (!opt.nosave && !opt.visiting && save_path(p, sizeof p, slot_file(slot)))
    SDL_RemovePath(p);
}
