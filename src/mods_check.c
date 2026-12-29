/* kit-mystery --check --mod PATH: looks for mistakes in packages that would
 * only be noticed while playing. A problem makes the check fail, a note does
 * not. */
#include "mods.h"
#include "zip.h"
#include "ui.h"
#include "gui.h"
#include <SDL3/SDL.h>

static const Mod *me;
static int problems;
#define PROBLEM(...) (wf_log("  problem: " __VA_ARGS__), problems++)
#define NOTE(...) wf_log("  note: " __VA_ARGS__)

static bool own_name(const char *s) {
  return SDL_strcasestr(s, me->id) != NULL;
}
static const char *shown(const char *key) {
  static char o[2][300];
  static int k;
  k ^= 1;
  const char *mine = strncmp(key, "mod:", 4) ? NULL : strchr(key, '/');
  snprintf(o[k], sizeof o[k], "%s%s", mine ? "" : "game/",
           mine ? mine + 1 : key);
  return o[k];
}
static bool is_file(const char *key, const char *end) {
  size_t a = strlen(key), b = strlen(end);
  return a > b && !strcmp(key + a - b, end);
}
static bool field(
    const char *table, const char *key, const char *end,
    int *type) { /* leaves nothing; type: that of table[key .. end] */
  char k[160];
  snprintf(k, sizeof k, "%s%s", key, end);
  lua_getglobal(L0, table);
  *type = LUA_TNIL;
  if (lua_istable(L0, -1)) {
    lua_getfield(L0, -1, k);
    *type = lua_type(L0, -1);
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
  return *type != LUA_TNIL;
}

/* ---- the files ---- */

typedef struct {
  u32 crc, size;
  const char *name;
} Print;
static int SDLCALL by_crc(const void *a, const void *b) {
  const Print *x = a, *y = b;
  return x->crc != y->crc    ? (x->crc < y->crc ? -1 : 1)
         : x->size < y->size ? -1
                             : x->size > y->size;
}
static void copies(void) { /* packages must not hold files of the game, whatever
                              they are called now */
  static Print *p;
  static int np;
  const char *name;
  size_t n;
  u8 *d;
  if (!p) {
    int cap = 0;
    for (int i = 0; (d = vfs_game(i, &name, &n)); i++) {
      if (np == cap)
        p = realloc(p, sizeof *p * (size_t)(cap = cap ? cap * 2 : 4096));
      p[np++] = (Print){crc32_of(d, n), (u32)n, name};
      SDL_free(d);
    }
    qsort(p, (size_t)np, sizeof *p, by_crc);
  }
  for (int i = 0; i < vfs_count(); i++) {
    const char *k = vfs_name(i);
    if (vfs_owner(k) != me->no || !(d = vfs_read(k, &n))) continue;
    Print q = {crc32_of(d, n), (u32)n, NULL};
    const Print *hit =
        n >= 64 ? bsearch(&q, p, (size_t)np, sizeof *p, by_crc) : NULL;
    SDL_free(d);
    if (hit)
      PROBLEM(
          "%s is the same as %s of the game. Packages must not contain files of the game.",
          shown(k), hit->name);
  }
}
/* The variables that scripts use, as LuaVar.Item_X or as "Item_X", and which of
 * them nobody saves */
static bool saved(const char *name) {
  const char *l = lua_global_str("LuaVar", "SaveGameVariables");
  (void)l;
  bool hit = false;
  lua_getglobal(L0, "LuaVar");
  lua_getfield(L0, -1, "SaveGameVariables");
  size_t n = strlen(name);
  for (const char *s = lua_tostring(L0, -1), *p = s; p && (p = strstr(p, name));
       p += n)
    if ((p == s || p[-1] == ';') && (p[n] == ';' || !p[n])) hit = true;
  lua_pop(L0, 2);
  return hit;
}
static void variables(void) {
  static char told[64][64];
  int nt = 0;
  for (int i = 0; i < vfs_count(); i++) {
    const char *k = vfs_name(i);
    if (vfs_owner(k) != me->no || !is_file(k, ".lua")) continue;
    char *s = (char *)vfs_read(k, NULL);
    for (int way = 0; way < 2; way++)
      for (const char *p = s; p && (p = strstr(p, way ? "\"" : "LuaVar."));) {
        p += way ? 1 : 7;
        size_t l = 0;
        while (SDL_isalnum((u8)p[l]) || p[l] == '_') l++;
        if (way && (p[l] != '"' || p[l + 1 + strspn(p + l + 1, " ")] == '.'))
          continue; /* only a part of a name: "Item_Hello_" .. what */
        char v[64];
        snprintf(v, sizeof v, "%.*s", (int)l, p);
        if (strncmp(v, "Flag_", 5) && strncmp(v, "Number_", 7) &&
            strncmp(v, "Item_", 5))
          continue;
        bool again = saved(v) || !own_name(v);
        for (int t = 0; t < nt; t++) again |= !strcmp(told[t], v);
        if (again || nt == COUNT(told)) continue;
        snprintf(told[nt++], 64, "%s", v);
        PROBLEM(
            "%s uses LuaVar.%s, which is not in <save> of mod.xml. It is lost when the game ends.",
            shown(k), v);
      }
    SDL_free(s);
  }
}
static void scripts(void) {
  for (int i = 0; i < vfs_count(); i++) {
    const char *k = vfs_name(i), *a;
    if (vfs_owner(k) != me->no) continue;
    if ((a = strstr(k, "/addons/")) && !vfs_exists(a + 8))
      PROBLEM("%s never runs: there is no script %s.", shown(k), a + 8);
    const char *name;
    size_t n;
    u8 *d;
    if (strncmp(k, "scripts/", 8) || !is_file(k, ".lua")) continue;
    for (int g = 0; (d = vfs_game(g, &name, &n)); g++) {
      SDL_free(d);
      if (!strcmp(name, k)) {
        NOTE(
            "%s replaces a whole script of the game. Two packages cannot do that together; an add-on script can often do the same.",
            shown(k));
        break;
      }
    }
  }
}

static void songs(void) { /* sound_check has played them */
  const char *f = mods_file(me, "ui", "sounds.xml");
  char *s = f ? (char *)vfs_read(f, NULL) : NULL, err[200];
  XmlDoc *d = s ? xml_parse("sounds.xml", s, err, sizeof err) : NULL;
  SDL_free(s);
  for (const XmlNode *n = d ? d->root->child : NULL; n; n = n->next) {
    const char *name = xml_get(n, "name", "");
    wf_log("  song %s: %s", name, xml_get(n, "file", ""));
    if (!own_name(name))
      NOTE(
          "the name of the song %s does not contain %s. Another package could use it too.",
          name, me->id);
  }
  xml_free(d);
}

/* ---- people ---- */

static void actor(const char *type) {
  char p[160], dir[96];
  lua_newtable(L0);
  lua_setglobal(L0, "Actor");
  lua_newtable(L0);
  lua_setglobal(L0, "Actor_Anim");
  lua_newtable(L0);
  lua_setglobal(L0, "Actor_Anim_Names");
  snprintf(p, sizeof p, "Actors/%s.lua", type);
  snprintf(dir, sizeof dir, "actors/%s", type);
  if (!script_dofile(L0, p, true)) {
    problems++;
    return;
  }
  bool stand = false;
  int n = 0;
  lua_getglobal(L0, "Actor_Anim_Names");
  lua_getglobal(L0, "Actor_Anim");
  const Node *first = NULL;
  bool whole = false; /* whole: the first clip is from a package too, so the
                         others could share its mesh */
  for (int i = 1;; i++) {
    lua_rawgeti(L0, -2, i);
    const char *clip = lua_tostring(L0, -1);
    if (!clip) {
      lua_pop(L0, 1);
      break;
    }
    n++;
    stand |= !strcmp(clip, "Stand");
    if (strlen(clip) > 23)
      PROBLEM("%s: the clip name %s is longer than 23 characters.", type, clip);
    lua_pushfstring(L0, "%s_File", clip);
    lua_gettable(L0, -3);
    const char *f = lua_tostring(L0, -1);
    const Model *m = f ? dss_load(dir, f) : NULL;
    const Node *skin = NULL;
    if (!f)
      PROBLEM("%s: Actor_Anim[\"%s_File\"] is missing.", type, clip);
    else if (!m)
      problems++;
    for (int k = 1; m && k <= m->n; k++)
      if (m->nodes[k].type == 0x74) skin = &m->nodes[k];
    if (m && !m->nrender) PROBLEM("%s: %s shows nothing.", type, f);
    if (skin && !first) {
      first = skin;
      whole = m->from_package;
    } else if (skin && first && !dss_same_skin(first, skin))
      NOTE(
          "%s: %s has another mesh or skeleton than the first clip. The change from one to the other is not blended, and the mesh takes memory of its own.",
          type, f);
    else if (skin && skin != first && whole && m->from_package &&
             skin->recs != first->recs)
      NOTE(
          "%s: %s takes memory for a mesh of its own, because its points hang on the bones in another way than in the first clip. Export all clips together, and they share one.",
          type, f);
    lua_pop(L0, 2);
  }
  lua_pop(L0, 2);
  if (n > MAX_ANIM)
    PROBLEM("%s has %d clips. Only the first %d are used.", type, n, MAX_ANIM);
  if (!n)
    PROBLEM("%s has no clips: Actor_Anim_Names is empty.", type);
  else if (!stand)
    PROBLEM("%s has no clip Stand.", type);
}
static void people(void) {
  for (int i = 0; i < vfs_count(); i++) {
    const char *k = vfs_name(i);
    if (vfs_owner(k) != me->no || strncmp(k, "actors/", 7) ||
        strchr(k + 7, '/') || !is_file(k, ".lua"))
      continue;
    char type[96];
    snprintf(type, sizeof type, "%.*s", (int)strlen(k) - 11, k + 7);
    actor(type);
    if (!own_name(type)) {
      bool game = false;
      const char *name;
      size_t n;
      u8 *d;
      for (int g = 0; (d = vfs_game(g, &name, &n)); g++) {
        SDL_free(d);
        game |= !strcmp(name, k);
      }
      if (!game)
        NOTE(
            "the name of the person %s does not contain %s. Another package could use it too.",
            type, me->id);
    }
  }
  dss_sweep(NULL, NULL);
}

/* ---- places ---- */

/* a script names a person or a node */
static bool uses(const char *text, const char *name) {
  char q[80];
  snprintf(q, sizeof q, "\"%s\"", name);
  return text && strstr(text, q);
}
static void lines_used(const char *text, const char *where) {
  int type;
  for (const char *p = text; p && (p = strstr(p, "Dialogs."));) {
    char b[128];
    p += 8;
    size_t l = 0;
    while (SDL_isalnum((u8)p[l]) || p[l] == '_') l++;
    snprintf(b, sizeof b, "%.*s", (int)l, p);
    if (l && strncmp(p + l + strspn(p + l, " "), "= ", 2) &&
        !field("Dialogs", b, "", &type))
      PROBLEM(
          "%s: the script uses Dialogs.%s, which is not in the file with the dialogs.",
          where, b);
  }
}
/* The people and spots that a script names in its commands. Only what stands
 * there in quotation marks can be checked. */
static void spots(const char *text, const char *where) {
  static const struct {
    const char *cmd;
    int who, spot;
  } K[] = {{"ActorAddNamed3D", 1, 3},      {"ActorAdd3D", 1, 2},
           {"WalkToNode3D", 0, 2},         {"RunToNode3D", 0, 2},
           {"MoveToNode3D", 0, 2},         {"FaceNode3D", 0, 2},
           {"TransformSetToNode3D", 0, 2}, {"ActorIsWithinNode3D", 0, 2},
           {"CameraAttachToNode3D", 0, 1}, {"NodeRemove3D", 0, 1},
           {"NodeRestore3D", 0, 1},        {"NodeDelete3D", 0, 1}};
  for (int k = 0; k < COUNT(K); k++)
    for (const char *p = text; p && (p = strstr(p, K[k].cmd));) {
      const char *line = p;
      while (line > text && line[-1] != '\n') line--;
      const char *note = strstr(line, "--");
      p += strlen(K[k].cmd);
      if ((note && note < p) || *(p += strspn(p, " ")) != '(') continue;
      const char *q = p + 1;
      for (int arg = 1; arg <= 3; arg++) {
        q += strspn(q, " \t\r\n");
        char v[96] = "", f[128];
        bool literal = false;
        if (*q == '"') {
          size_t l = strcspn(q + 1, "\"\n");
          snprintf(v, sizeof v, "%.*s", (int)l, q + 1);
          q += l + 2;
          q += strspn(q, " \t\r\n");
          literal = *q == ',' || *q == ')';
        }
        snprintf(f, sizeof f, "Actors/%s.lua", v);
        if (literal && arg == K[k].who && !vfs_exists(f))
          PROBLEM("%s: %s names the character %s, but there is no %s.", where,
                  K[k].cmd, v, f);
        if (literal && arg == K[k].spot && !area_node(v))
          PROBLEM("%s: %s names the spot %s, which this place does not have.",
                  where, K[k].cmd, v);
        int deep = 0;
        while (*q && *q != '\n' && (deep || (*q != ',' && *q != ')'))) {
          deep += *q == '(';
          deep -= *q == ')';
          q++;
        }
        if (*q++ != ',') break;
      }
    }
}
static char *own_text(
    const char *key,
    char *more) { /* more, with this file of the package behind it */
  char *s =
      key && vfs_owner(key) == me->no ? (char *)vfs_read(key, NULL) : NULL;
  if (!s || !more) return s ? s : more;
  const size_t a = strlen(more), b = strlen(s);
  more = SDL_realloc(more, a + b + 2);
  more[a] = '\n';
  memcpy(more + a + 1, s, b + 1);
  SDL_free(s);
  return more;
}
/* a: a place of this package, or NULL: one of the game in which its mystery
 * does something. Then only what the mystery adds is looked at. */
static void area(const char *place, const ModArea *a) {
  static const char *const tables[] = {"Area", "Traps", "Dialogs",
                                       "AmbientSounds"};
  for (int i = 0; i < COUNT(tables); i++) {
    lua_newtable(L0);
    lua_setglobal(L0, tables[i]);
  }
  char b[256], dir[96], f[96];
  snprintf(dir, sizeof dir, "areas/%s", place);
  snprintf(f, sizeof f, "%s.dss", place);
  const Model *m = dss_load(dir, f);
  if (!m) {
    problems++;
    return;
  }
  snprintf(G.area, sizeof G.area, "%s", place);
  Scene keep = G.scene;
  const Model *was = G.model;
  scene_init(&G.scene, m);
  G.model = m;
  scene_eval(&G.scene, 0);
  char part[80];
  snprintf(b, sizeof b, "Scripts/Scripts_%s.lua", place);
  snprintf(part, sizeof part, "%s.lua", place);
  char *text = own_text(mods_file(me, "case", part), own_text(b, NULL));
  const int errors = G.errors;
  if (!text && !vfs_exists(b))
    NOTE("%s has no script: there is no %s.", place, shown(b));
  script_area(place);
  script_area_texts(place);
  problems += G.errors - errors;
  int type, traps = 0, taps = 0;
  if (a) {
    const int cam = dss_find(m, "Camera_Default");
    const char *song = a->music;
    if (!cam || m->nodes[cam].type != 0xA0)
      NOTE("%s has no camera Camera_Default. A usual lens is taken.", place);
    if (*a->entry && !dss_find(m, a->entry))
      PROBLEM("%s has no node %s, which mod.xml gives as entry.", place,
              a->entry);
    if (!dss_find(m, "Entry01") && !*a->entry)
      NOTE("%s has no node Entry01, where Kit usually begins.", place);
    if (*song && !field("Music", song, "", &type))
      PROBLEM("there is no song %s.", song);
    if (!own_name(place) && !vfs_owner(dir))
      NOTE(
          "the name of the area %s does not contain %s. Another package could use it too.",
          place, me->id);
  }
#define MINE(name) (a || (text && strstr(text, name)))
  for (int i = 1; a && i <= m->n; i++) {
    const Node *n = &m->nodes[i];
    if (!n->name || n->type != 0x12) continue;
    if (strlen(n->name) > 47)
      PROBLEM("%s: the name %s is longer than 47 characters.", place, n->name);
    const char *t = n->name + strspn(n->name, "?-");
    if (strncmp(t, "Trap_", 5)) continue;
    t += 5;
    traps++;
    int u, o;
    field("Traps", t, "_Usage", &u);
    field("Traps", t, "_OnUse", &o);
    if (u == LUA_TNIL && o == LUA_TNIL)
      PROBLEM(
          "%s: the mesh Trap_%s does nothing. The script has no Traps.%s_Usage.",
          place, t, t);
    else if (o != LUA_TFUNCTION)
      PROBLEM("%s: Traps.%s_OnUse is missing.", place, t);
    else if (!field("Traps", t, "_Appear", &type) ||
             !field("Traps", t, "_Type", &type))
      PROBLEM(
          "%s: the trap %s needs Traps.%s_Appear = true and Traps.%s_Type = \"Code\".",
          place, t, t, t);
    else {
      char k[96];
      snprintf(k, sizeof k, "%s_Usage", t);
      const char *us = lua_global_str("Traps", k);
      if (strcmp(us, "Continuous") && strcmp(us, "NonContinuous") &&
          strcmp(us, "Once") && strcmp(us, "Activate") &&
          strcmp(us, "ActivateOnce"))
        PROBLEM(
            "%s: Traps.%s_Usage is \"%s\". It must be Continuous, NonContinuous, Once, Activate or ActivateOnce.",
            place, t, us);
    }
  }
  lua_getglobal(L0, "Traps");
  for (lua_pushnil(L0); lua_istable(L0, -2) && lua_next(L0, -2);
       lua_pop(L0, 1)) {
    const char *k = lua_type(L0, -2) == LUA_TSTRING ? lua_tostring(L0, -2) : "";
    size_t l = strlen(k);
    if (l < 7 || strcmp(k + l - 6, "_OnUse")) continue;
    snprintf(b, sizeof b, "Trap_%.*s", (int)l - 6, k);
    if (MINE(k) && !dss_find(m, b))
      PROBLEM("%s: the script has Traps.%s, but the model has no mesh %s.",
              place, k, b);
  }
  lua_pop(L0, 1);
  lua_getglobal(L0, "Area");
  for (lua_pushnil(L0); lua_istable(L0, -2) && lua_next(L0, -2);
       lua_pop(L0, 1)) {
    const char *k = lua_type(L0, -2) == LUA_TSTRING ? lua_tostring(L0, -2) : "";
    size_t l = strlen(k);
    if (l < 7 || strcmp(k + l - 6, "_OnTap") || !MINE(k)) continue;
    snprintf(b, sizeof b, "%.*s", (int)l - 6, k);
    taps++;
    bool node = dss_find(m, b) != 0;
    for (int i = 1; i <= m->n && !node; i++)
      node = m->nodes[i].name && m->nodes[i].type == 0x12 &&
             !strcmp(m->nodes[i].name, b);
    if (!node && !uses(text, b))
      PROBLEM(
          "%s: nothing is called %s, so Area.%s never runs. Is the name in the model the same, with its marks and capitals?",
          place, b, k);
  }
  lua_pop(L0, 1);
  lines_used(text, place);
  spots(text, place);
  if (traps > MAX_TRAP)
    PROBLEM("%s has %d traps. Only %d work.", place, traps, MAX_TRAP);
  if (taps > MAX_TARGET)
    PROBLEM("%s has %d things to tap. Only %d work.", place, taps, MAX_TARGET);
  if (a)
    wf_log("  area %s: %d nodes, %d traps, %d things and people to tap", place,
           m->n, traps, taps);
  else
    wf_log("  %s: %d things and people belong to the mystery", place, taps);
  scene_free(&G.scene);
  G.scene = keep;
  G.model = was;
  SDL_free(text);
  dss_sweep(NULL, NULL);
}

/* ---- a mystery ---- */

static void empty(const char *table) {
  lua_newtable(L0);
  lua_setglobal(L0, table);
}
static char *case_text(const char *part) {
  const char *f = mods_file(me, "case", part);
  return own_text(f, NULL);
}
static void mystery(const ModCase *c) {
  static const char *const rest[] = {"inventory.lua", "cluebook.lua",
                                     "questions.lua", "dialogs.lua"};
  char b[256], dir[96];
  int places = 0, errors = G.errors, type, evidence = 0, proofs = 0, pages = 0;
  bool ends = false;
  snprintf(dir, sizeof dir, "areas/%s", c->area);
  snprintf(b, sizeof b, "%s.dss", c->area);
  const Model *m = dss_load(dir, b);
  if (!m)
    problems++;
  else if (!dss_find(m, c->entry))
    PROBLEM("%s has no spot %s, where the mystery should begin.", c->area,
            c->entry);
  for (int i = 0; i < vfs_count(); i++) {
    const char *k = vfs_name(i);
    if (vfs_owner(k) != me->no || !is_file(k, ".lua")) continue;
    char *s = (char *)vfs_read(k, NULL);
    ends |= s && strstr(s, "MysteryEndingShow");
    SDL_free(s);
    const char *f = strstr(k, "/case/");
    if (!f || strncmp(k, "mod:", 4)) continue;
    f += 6;
    bool other = false;
    for (int r = 0; r < COUNT(rest); r++) other |= !strcmp(f, rest[r]);
    if (other) continue;
    char name[64];
    snprintf(name, sizeof name, "%.*s", (int)strlen(f) - 4, f);
    const int at = area_by_name(name);
    if (at < 0) {
      PROBLEM("case/%s never runs: there is no place %s.", f, name);
      continue;
    }
    places++;
    if (!mods_area_find(name) || mods_area_find(name)->mod != me)
      area(area_at(at), NULL);
    i = 0;
    while (i < vfs_count() && strcmp(vfs_name(i), k)) i++;
  }
  if (!places)
    PROBLEM(
        "the folder case has no script for a place, so nothing happens in this mystery.");
  if (!ends)
    PROBLEM(
        "no script calls MysteryEndingShow(), so the mystery cannot be solved.");
  errors = G.errors;
  char *s = case_text("inventory.lua");
  empty("Dialogs");
  script_dofile(L0, "Dialogs/English/Dialogs_Inventory.lua", true);
  script_dofile(L0, "Scripts/Scripts_Inventory.lua", true);
  lines_used(s, "inventory.lua");
  lua_getglobal(L0, "InventoryItemNames");
  for (int i = 1; lua_istable(L0, -1); i++) {
    lua_rawgeti(L0, -1, i);
    const char *n =
        lua_type(L0, -1) == LUA_TSTRING ? lua_tostring(L0, -1) : NULL;
    if (!n) {
      lua_pop(L0, 1);
      break;
    }
    if (!field("InventoryItems", n, "_Label", &type) ||
        !field("InventoryItems", n, "_Description", &type))
      PROBLEM(
          "inventory.lua: %s needs InventoryItems.%s_Label and InventoryItems.%s_Description.",
          n, n, n);
    snprintf(b, sizeof b, "%s_Type", n);
    const char *t = lua_global_str("InventoryItems", b);
    if (*t && strcmp(t, "Testimony") && strcmp(t, "Fact") &&
        strcmp(t, "Physical"))
      PROBLEM(
          "inventory.lua: %s_Type is \"%s\". It must be Testimony, Fact or Physical.",
          n, t);
    evidence += *t != 0;
    proofs += *t && field("InventoryItems", n, "_Proof", &type);
    snprintf(b, sizeof b, "Item_%s", n);
    if (!saved(b)) PROBLEM("inventory.lua: %s is not in <save> of mod.xml.", b);
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
  if (!s)
    NOTE(
        "there is no case/inventory.lua, so Kit finds no evidence in this mystery.");
  else if (proofs < c->proofs && !strstr(s, "ConfrontationGetName"))
    PROBLEM(
        "the player has to choose %d pieces of evidence, but only %d have _Proof = true.",
        c->proofs, proofs);
  SDL_free(s);
  s = case_text("cluebook.lua");
  empty("Dialogs");
  empty("Area");
  script_dofile(L0, "Dialogs/English/Dialogs_ClueBook.lua", true);
  static char notes[4096];
  dialog_capture(notes, sizeof notes);
  script_dofile(L0, "Scripts/Scripts_ClueBook.lua", true);
  dialog_capture(NULL, 0);
  if (!s)
    NOTE("there is no case/cluebook.lua, so the clue book stays empty.");
  else
    lines_used(s, "cluebook.lua");
  SDL_free(s);
  s = case_text("questions.lua");
  if (s) {
    empty("Dialogs");
    script_dofile(L0, "Dialogs/English/Dialogs_Questions.lua", true);
    script_dofile(L0, "Scripts/Scripts_Questions.lua", true);
    lines_used(s, "questions.lua");
  }
  SDL_free(s);
  empty("Dialogs");
  script_dofile(L0, "Dialogs/English/Dialogs_2DCutscenes.lua", true);
  for (const XmlNode *p = c->node->child; p; p = p->next) {
    const char *t = xml_get(p, "text", "");
    pages++;
    if (!strchr(t, ' ') && !field("Dialogs", t, "", &type))
      PROBLEM("mod.xml:%d: there is no line %s in case/dialogs.lua.", p->line,
              t);
  }
  problems += G.errors - errors;
  dss_sweep(NULL, NULL);
  wf_log(
      "  mystery \"%s\": %d places, %d pieces of evidence, %d of them for the proof, %d pages at the end",
      c->title, places, evidence, proofs, pages);
}

static void saved_name(char type, const char *name, void *u) {
  (void)type;
  (void)u;
  if (!own_name(name))
    NOTE(
        "the variable %s does not contain %s. Another package could use it too.",
        name, me->id);
}
int mods_check(void) {
  int bad = 0;
  if (mods_used() && !script_core()) return 1;
  if (mods_used())
    script_eval("InitNewGame()"); /* the start values of all variables */
  for (int i = 0; (me = mods_at(i)); i++) {
    if (!me->given) continue;
    problems = 0;
    wf_log("check: package %s", me->id);
    if (!me->used) {
      PROBLEM("%s", me->why[0] ? me->why : "it is not used");
      bad += problems;
      continue;
    }
    scripts();
    copies();
    variables();
    songs();
    people();
    const ModCase *c = mods_case_find(me->id);
    if (c)
      lv_set_str("Number_Mystery", me->id);
    else
      lv_set_num("Number_Mystery", 1);
    for (int k = 0; k < mods_areas(); k++)
      if (mods_area(k)->mod == me) area(mods_area(k)->name, mods_area(k));
    if (c) mystery(c);
    for (int k = 0; k < mods_outfits(); k++) {
      const ModOutfit *o = mods_outfit(k);
      if (o->mod == me && !own_name(o->actor))
        NOTE(
            "the outfit %s does not contain %s. Another package could use the name too.",
            o->actor, me->id);
    }
    mods_saved(me, saved_name, NULL);
    if (!*me->license)
      NOTE(
          "mod.xml has no license. Nobody knows what may be done with the package.");
    wf_log("check: package %s: %d problems", me->id, problems);
    bad += problems;
  }
  return bad;
}
