/* Finds packages, reads their mod.xml, decides which ones can be used and in
 * which order, and lays their files over those of the game. */
#include "mods.h"
#include "sound.h"
#include "zip.h"
#include <SDL3/SDL.h>
#include <lua.h>
#include <lauxlib.h>
#include <stdarg.h>

static Mod *all[MODS];
static int nall; /* all[i]->no is i + 1 */
static Mod *used[MODS];
static int nused;
static ModArea areas[MOD_PLACES];
static int nareas;
static ModOutfit outfits[MOD_PLACES];
static int noutfits;
static ModCase cases[MODS];
static int ncases;
static char chosen[MODS * 32], folder[1024];
static bool none;

static const u64 FILE_MAX = 64ull << 20, ALL_MAX = 512ull << 20;

static bool say(char *o, size_t n, const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  vsnprintf(o, n, fmt, a);
  va_end(a);
  return false;
}
static Mod *find(const char *id) {
  for (int i = 0; i < nall; i++)
    if (!strcmp(all[i]->id, id)) return all[i];
  return NULL;
}

/* ---- mod.xml ---- */

static const struct {
  const char *element, *in, *attrs;
} FORM[] = {{"mod", "", "id name version api author license"},
            {"description", "mod", ""},
            {"needs", "mod", "mod version"},
            {"conflicts", "mod", "mod"},
            {"area", "mod", "name title map music entry"},
            {"outfit", "mod", "actor name flag"},
            {"save", "mod", "flags numbers items"},
            {"case", "mod", "title picture area entry player proofs"},
            {"page", "case", "picture text"}};
static bool in_list(const char *list, const char *s) {
  size_t l = strlen(s);
  for (const char *p = list; (p = strstr(p, s)); p += l)
    if ((p == list || p[-1] == ' ') && (p[l] == ' ' || !p[l])) return true;
  return false;
}
static bool id_ok(const char *s) {
  if (*s < 'a' || *s > 'z' || strlen(s) > 24) return false;
  for (; *s; s++)
    if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_'))
      return false;
  return true;
}
static bool name_ok(const char *s, size_t max) {
  if (!*s || SDL_isdigit((u8)*s) || strlen(s) > max) return false;
  for (; *s; s++)
    if (!SDL_isalnum((u8)*s) && *s != '_') return false;
  return true;
}
static bool form_ok(const XmlNode *n, char *err, size_t max) {
  int k = 0;
  while (k < COUNT(FORM) &&
         (strcmp(FORM[k].element, n->name) ||
          strcmp(FORM[k].in, n->parent ? n->parent->name : "")))
    k++;
  if (k == COUNT(FORM))
    return say(err, max, "%s:%d: There is no element <%s> here.", n->file,
               n->line, n->name);
  for (int i = 0; i < n->nattr; i++)
    if (!in_list(FORM[k].attrs, n->attr[i].name))
      return say(err, max, "%s:%d: <%s> has no attribute %s.", n->file,
                 n->attr[i].line, n->name, n->attr[i].name);
  for (const XmlNode *c = n->child; c; c = c->next)
    if (!form_ok(c, err, max)) return false;
  return true;
}
/* The names in flags="...", numbers="..." and items="..." of <save> */
static const char *next_name(const char *s, char *o, size_t max) {
  s += strspn(s, " ,\n\r\t");
  size_t l = strcspn(s, " ,\n\r\t");
  if (!l) return NULL;
  snprintf(o, max, "%.*s", (int)(l < max ? l : max - 1), s);
  return s + l;
}
static const XmlNode *child(const XmlNode *n, const char *name) {
  for (n = n->child; n && strcmp(n->name, name); n = n->next);
  return n;
}
static int letters(const char *s) {
  int n = 0;
  for (; *s; s++) n += (*s & 0xc0) != 0x80;
  return n;
}
static bool case_ok(const XmlNode *n, char *err,
                    size_t max) { /* the mystery of a package */
  const int title = letters(xml_get(n, "title", "")),
            proofs = SDL_atoi(xml_get(n, "proofs", "3"));
  for (const XmlNode *o = n->next; o; o = o->next)
    if (!strcmp(o->name, "case"))
      return say(
          err, max,
          "%s:%d: There can be only one <case>. A second mystery needs a package of its own.",
          n->file, o->line);
  if (title < 1 || title > 36)
    return say(err, max,
               "%s:%d: <case> needs a title with 36 characters at most.",
               n->file, n->line);
  if (!name_ok(xml_get(n, "area", ""), 47))
    return say(err, max,
               "%s:%d: <case> needs area, the place where the mystery begins.",
               n->file, n->line);
  if (!name_ok(xml_get(n, "player", "Kit"), 31))
    return say(
        err, max,
        "%s:%d: player is the name of a character such as Kit or KitSchool.",
        n->file, n->line);
  if (strlen(xml_get(n, "entry", "")) > 47 ||
      strpbrk(xml_get(n, "entry", ""), "\"\\\n"))
    return say(
        err, max,
        "%s:%d: entry is the name of a spot in the place, 47 characters at most.",
        n->file, n->line);
  if (proofs < 1 || proofs > 9)
    return say(err, max, "%s:%d: proofs is a number from 1 to 9.", n->file,
               n->line);
  for (const XmlNode *p = n->child; p; p = p->next)
    if (!*xml_get(p, "text", ""))
      return say(err, max, "%s:%d: <page> needs text.", n->file, p->line);
  return true;
}
static bool doc_ok(const XmlDoc *d, char *err, size_t max) {
  const XmlNode *r = d->root;
  const char *api = xml_get(r, "api", ""), *id = xml_get(r, "id", ""),
             *file = d->file;
  char s[80];
  if (strcmp(r->name, "mod"))
    return say(err, max, "%s:%d: The outermost element must be <mod>.", file,
               r->line);
  if (SDL_atoi(api) > MOD_API)
    return say(
        err, max,
        "This package needs a newer version of the game (api %s, this one has %d).",
        api, MOD_API);
  if (!form_ok(r, err, max)) return false;
  if (!id_ok(id))
    return say(
        err, max,
        "%s:%d: id needs lower-case letters, digits and _, begins with a letter and has 24 characters at most.",
        file, r->line);
  if (SDL_atoi(api) < 1)
    return say(err, max, "%s:%d: api=\"%d\" is missing.", file, r->line,
               MOD_API);
  if (!*xml_get(r, "name", "") || !*xml_get(r, "version", ""))
    return say(err, max, "%s:%d: <mod> needs name and version.", file, r->line);
  if (strpbrk(xml_get(r, "version", ""), " ;\t\n") ||
      strlen(xml_get(r, "version", "")) > 16)
    return say(err, max,
               "%s:%d: version has 16 characters at most and no spaces.", file,
               r->line);
  for (const XmlNode *n = r->child; n; n = n->next) {
    if (!strcmp(n->name, "case") && !case_ok(n, err, max)) return false;
    if ((!strcmp(n->name, "needs") || !strcmp(n->name, "conflicts")) &&
        !id_ok(xml_get(n, "mod", "")))
      return say(err, max, "%s:%d: <%s> needs mod=\"the id of a package\".",
                 file, n->line, n->name);
    if (!strcmp(n->name, "area") && !name_ok(xml_get(n, "name", ""), 47))
      return say(
          err, max,
          "%s:%d: <area> needs a name made of letters, digits and _, 47 characters at most.",
          file, n->line);
    if (!strcmp(n->name, "outfit") &&
        (!name_ok(xml_get(n, "actor", ""), 47) || !*xml_get(n, "name", "")))
      return say(err, max, "%s:%d: <outfit> needs actor and name.", file,
                 n->line);
    if (!strcmp(n->name, "save"))
      for (int i = 0; i < n->nattr; i++)
        for (const char *p = n->attr[i].value; (p = next_name(p, s, sizeof s));)
          if (!name_ok(s, 63))
            return say(err, max, "%s:%d: \"%s\" is not a name for a variable.",
                       file, n->attr[i].line, s);
  }
  return true;
}
static u8 *raw(
    const Mod *m, const char *name, int no,
    size_t *n) { /* one file of the package; no: its number in the zip file */
  if (m->zip) return no < 0 ? NULL : zip_read(m->zip, no, n);
  char p[1300];
  snprintf(p, sizeof p, "%s/%s", m->path, name);
  return file_load(p, n);
}
static XmlDoc *doc_read(const Mod *m, char *err, size_t max) {
  int no = -1;
  char want[160];
  snprintf(want, sizeof want, "%smod.xml", m->root);
  for (int i = 0; m->zip && i < m->zip->n; i++)
    if (!strcmp(m->zip->f[i].name, want)) no = i;
  size_t n;
  u8 *s = raw(m, "mod.xml", no, &n);
  if (!s) {
    say(err, max, "mod.xml cannot be read.");
    return NULL;
  }
  XmlDoc *d = xml_parse("mod.xml", (const char *)s, err, max);
  SDL_free(s);
  if (d && !doc_ok(d, err, max)) {
    xml_free(d);
    d = NULL;
  }
  return d;
}
static void adopt(Mod *m, XmlDoc *d) {
  xml_free(m->doc);
  m->doc = d;
  const XmlNode *r = d->root;
  m->name = xml_get(r, "name", "");
  m->version = xml_get(r, "version", "");
  m->author = xml_get(r, "author", "");
  m->license = xml_get(r, "license", "");
  m->about = "";
  for (const XmlNode *n = r->child; n; n = n->next)
    if (!strcmp(n->name, "description") &&
        n->text) { /* its line breaks are only those of the file */
      char *o = n->text, *s = o + strspn(o, " \t\r\n");
      m->about = o;
      while (*s)
        if (strchr(" \t\r\n", *s)) {
          s += strspn(s, " \t\r\n");
          if (*s) *o++ = ' ';
        } else
          *o++ = *s++;
      *o = 0;
    }
}

/* ---- the files ---- */

/* name: in the package */
typedef struct {
  char *name;
  int no;
} File;
typedef struct {
  File *f;
  int n;
} Files;
enum { P_NONE, P_GAME, P_ADDON, P_UI, P_CASE };
static int part(const char *name, const char **rest) {
  static const char *const d[] = {"", "game/", "addons/", "ui/", "case/"};
  const char *b = strrchr(name, '/');
  b = b ? b + 1 : name;
  if (*b == '.' || !SDL_strcasecmp(b, "Thumbs.db") ||
      !SDL_strcasecmp(b, "desktop.ini"))
    return P_NONE; /* left behind by the system */
  for (int i = 1; i < COUNT(d); i++)
    if (!SDL_strncasecmp(name, d[i], strlen(d[i]))) {
      *rest = name + strlen(d[i]);
      return i;
    }
  return P_NONE;
}
static bool ends(const char *s, const char *e) {
  size_t a = strlen(s), b = strlen(e);
  return a > b && !SDL_strcasecmp(s + a - b, e);
}
static int SDLCALL by_name(const void *a, const void *b) {
  return SDL_strcasecmp(((const File *)a)->name, ((const File *)b)->name);
}
static void files_free(Files *l) {
  for (int i = 0; i < l->n; i++) SDL_free(l->f[i].name);
  free(l->f);
  *l = (Files){0};
}
static bool there(const Files *l, const char *name) {
  File k = {(char *)name, 0};
  return l->n && bsearch(&k, l->f, (size_t)l->n, sizeof *l->f, by_name);
}

static bool picture_ok(const Files *l, const XmlNode *n, const char *attr,
                       char *err, size_t max) {
  const char *f = xml_get(n, attr, "");
  char p[256];
  snprintf(p, sizeof p, "ui/%s", f);
  return !*f || there(l, p) ||
         say(err, max, "mod.xml:%d: There is no picture %s.", n->line, p);
}

static bool songs_ok(const Files *l, const XmlDoc *d, char *err,
                     size_t max) { /* ui/sounds.xml */
  if (!sound_package_ok(d, err, max)) return false;
  for (const XmlNode *n = d->root->child; n; n = n->next)
    for (const XmlNode *s = n; s; s = s == n ? n->child : s->next) {
      const char *f = xml_get(s, "file", "");
      char p[256];
      snprintf(p, sizeof p, "game/%s", f);
      if (!there(l, p) && !vfs_exists(f))
        return say(err, max, "%s:%d: There is no file %s.", d->file, s->line,
                   p);
    }
  return true;
}
/* The files that the package adds, sorted, after a look into the scripts and
 * the interface files. False: something is wrong. */
static bool files_read(const Mod *m, const XmlDoc *doc, Files *l, char *err,
                       size_t max) {
  int n = 0;
  char **g = m->zip ? NULL : SDL_GlobDirectory(m->path, NULL, 0, &n);
  u64 sum = 0;
  const char *rest;
  bool ok = true;
  *l = (Files){0};
  if (m->zip) n = m->zip->n;
  l->f = calloc((size_t)n + 1, sizeof *l->f);
  const size_t skip = strlen(m->root);
  for (int i = 0; i < n && ok; i++) {
#ifdef SDL_PLATFORM_WINDOWS
    for (char *c = m->zip ? NULL : g[i]; c && *c; c++)
      if (*c == '\\') *c = '/';
#endif
    const char *name = m->zip ? m->zip->f[i].name : g[i];
    u64 size;
    if (strncmp(name, m->root, skip)) continue;
    name += skip;
    const int kind = part(name, &rest);
    if (kind == P_NONE) continue;
    if (m->zip)
      size = m->zip->f[i].size;
    else {
      char p[1300];
      SDL_PathInfo pi;
      snprintf(p, sizeof p, "%s/%s", m->path, name);
      if (!SDL_GetPathInfo(p, &pi) || pi.type != SDL_PATHTYPE_FILE) continue;
      size = pi.size;
    }
    if (!path_ok(name))
      ok = say(err, max, "%.120s: This path is not allowed.", name);
    else if (size > FILE_MAX || (sum += size) > ALL_MAX)
      ok = say(
          err, max,
          "%.120s: The files are too large, at most %d MB for one and %d MB together.",
          name, (int)(FILE_MAX >> 20), (int)(ALL_MAX >> 20));
    else if (kind == P_ADDON && !ends(name, ".lua"))
      ok = say(err, max,
               "%.120s: The folder addons is only for scripts (.lua).", name);
    else if (kind == P_CASE && !child(doc->root, "case"))
      ok = say(err, max, "There is a folder case, but no <case> in mod.xml.");
    else if (kind == P_CASE && (!ends(name, ".lua") || strchr(rest, '/')))
      ok = say(
          err, max,
          "%.120s: The folder case is only for scripts (.lua), without further folders.",
          name);
    else if (kind == P_UI && !ends(name, ".xml") && !ends(name, ".png") &&
             !ends(name, ".dstex"))
      ok = say(err, max,
               "%.120s: The folder ui is only for .xml, .png and .dstex files.",
               name);
    else if (kind == P_UI && ends(name, ".xml") &&
             SDL_strncasecmp(rest, "screens/", 8) &&
             SDL_strcasecmp(rest, "texts.xml") &&
             SDL_strcasecmp(rest, "theme.xml") &&
             SDL_strcasecmp(rest, "widgets.xml") &&
             SDL_strcasecmp(rest, "sounds.xml"))
      ok = say(err, max, "%.120s: Screens belong into the folder ui/screens.",
               name);
    else
      l->f[l->n++] = (File){SDL_strdup(name), i};
  }
  SDL_free(g);
  if (l->n) qsort(l->f, (size_t)l->n, sizeof *l->f, by_name);
  for (int i = 1; i < l->n && ok; i++)
    if (!SDL_strcasecmp(l->f[i].name, l->f[i - 1].name))
      ok = say(err, max, "%.100s and %.100s differ only in capitals.",
               l->f[i - 1].name, l->f[i].name);
  lua_State *L = luaL_newstate(); /* only reads the scripts, nothing runs */
  for (int i = 0; i < l->n && ok; i++) {
    const char *name = l->f[i].name;
    const bool lua = ends(name, ".lua"),
               xml = part(name, &rest) == P_UI && ends(name, ".xml");
    if (!lua && !xml) continue;
    size_t size = 0;
    u8 *d = raw(m, name, l->f[i].no, &size);
    if (!d) {
      ok = say(err, max, "%.120s cannot be read.", name);
      break;
    }
    if (xml) {
      XmlDoc *x = xml_parse(name, (const char *)d, err, max);
      ok =
          x && (SDL_strcasecmp(rest, "sounds.xml") || songs_ok(l, x, err, max));
      xml_free(x);
    } else {
      const size_t bom = size > 2 && !memcmp(d, "\xef\xbb\xbf", 3) ? 3 : 0;
      char chunk[256];
      snprintf(chunk, sizeof chunk, "@%s", name);
      if (size && d[0] == 27)
        ok = say(err, max,
                 "%.120s: Scripts must be text. This one is compiled.", name);
      else if (luaL_loadbuffer(L, (const char *)d + bom, size - bom, chunk))
        ok = say(err, max, "%s", lua_tostring(L, -1));
      lua_settop(L, 0);
    }
    SDL_free(d);
  }
  lua_close(L);
  for (const XmlNode *e = doc->root->child; e && ok;
       e = e->next) { /* what mod.xml promises */
    const bool mystery = !strcmp(e->name, "case");
    const char *a = mystery || !strcmp(e->name, "area")
                        ? xml_get(e, mystery ? "area" : "name", "")
                        : "",
               *who = mystery ? xml_get(e, "player", "Kit")
                              : xml_get(e, "actor", "");
    char p[256], q[256];
    if (*a) {
      snprintf(q, sizeof q, "areas/%s/%s.dss", a, a);
      snprintf(p, sizeof p, "game/%s", q);
      if (!there(l, p) && !vfs_exists(q))
        ok = say(err, max, "mod.xml:%d: The area %s has no %s.", e->line, a, p);
    }
    if (ok && *who) {
      snprintf(q, sizeof q, "Actors/%s.lua", who);
      snprintf(p, sizeof p, "game/%s", q);
      if (!there(l, p) && !vfs_exists(q))
        ok = say(err, max, "mod.xml:%d: The %s %s has no %s.", e->line,
                 mystery ? "player" : "outfit", who, p);
    }
    ok = ok && picture_ok(l, e, "map", err, max) &&
         picture_ok(l, e, "picture", err, max);
    for (const XmlNode *c = e->child; c && ok; c = c->next)
      ok = picture_ok(l, c, "picture", err, max);
  }
  if (!ok) files_free(l);
  return ok;
}

/* ---- which ones are used ---- */

static void note(Mod *m, const char *fmt, ...) {
  char b[400];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  wf_log("package %s: %s", m->id, b);
  size_t n = m->notes ? strlen(m->notes) : 0, l = strlen(b);
  if (n + l > 1500) return;
  m->notes = realloc(m->notes, n + l + 2);
  if (n) m->notes[n++] = '\n';
  memcpy(m->notes + n, b, l + 1);
}
static bool lay(Mod *m) {
  Files l;
  if (!files_read(m, m->doc, &l, m->bad, sizeof m->bad)) {
    say(m->why, sizeof m->why, "%s", m->bad);
    return false;
  }
  for (int i = 0; i < l.n; i++) {
    const char *rest = "", *name = l.f[i].name;
    const int kind = part(name, &rest);
    char key[320], real[1300];
    snprintf(real, sizeof real, "%s/%s", m->path, name);
    if (kind == P_GAME)
      snprintf(key, sizeof key, "%s", rest);
    else
      snprintf(key, sizeof key, "mod:%s/%s/%s", m->id,
               kind == P_ADDON  ? "addons"
               : kind == P_CASE ? "case"
                                : "ui",
               rest);
    const int was =
        vfs_lay(key, m->zip ? NULL : real, m->zip, l.f[i].no, m->no);
    if (was > 0)
      note(m, "%s is also in the package %s. This one is used.", name,
           all[was - 1]->id);
    if (kind == P_UI && SDL_strcasecmp(rest, "texts.xml") &&
        SDL_strcasecmp(rest, "theme.xml") &&
        SDL_strcasecmp(rest, "widgets.xml") &&
        SDL_strcasecmp(rest, "sounds.xml"))
      for (int k = 0; k < nused; k++)
        if (mods_file(used[k], "ui", rest))
          note(m, "%s is also in the package %s. This one is used.", name,
               used[k]->id);
  }
  wf_log("package %s %s: %d files", m->id, m->version, l.n);
  files_free(&l);
  for (const XmlNode *e = m->doc->root->child; e; e = e->next) {
    const char *name = xml_get(e, "name", "");
    if (!strcmp(e->name, "area") && nareas < MOD_PLACES)
      areas[nareas++] = (ModArea){name,
                                  xml_get(e, "title", name),
                                  xml_get(e, "map", ""),
                                  xml_get(e, "music", ""),
                                  xml_get(e, "entry", ""),
                                  m};
    if (!strcmp(e->name, "outfit") && noutfits < MOD_PLACES)
      outfits[noutfits++] =
          (ModOutfit){xml_get(e, "actor", ""), name, xml_get(e, "flag", ""), m};
    if (!strcmp(e->name, "case"))
      cases[ncases++] = (ModCase){xml_get(e, "title", ""),
                                  xml_get(e, "picture", ""),
                                  xml_get(e, "area", ""),
                                  xml_get(e, "entry", "Entry01"),
                                  xml_get(e, "player", "Kit"),
                                  SDL_atoi(xml_get(e, "proofs", "3")),
                                  3 + m->no,
                                  e,
                                  m};
  }
  return true;
}
static int older(const char *a,
                 const char *b) { /* "1.9" is older than "1.10" */
  while (*a || *b) {
    char *x, *y;
    long p = strtol(a, &x, 10), q = strtol(b, &y, 10);
    if (p != q) return p < q;
    a = x + strcspn(x, ".");
    b = y + strcspn(y, ".");
    a += *a == '.';
    b += *b == '.';
  }
  return 0;
}
static bool conflict(const Mod *a, const Mod *b) {
  for (const XmlNode *n = a->doc->root->child; n; n = n->next)
    if (!strcmp(n->name, "conflicts") && !strcmp(xml_get(n, "mod", ""), b->id))
      return true;
  return false;
}
static bool use(Mod *m) {
  enum { FRESH, BUSY, DONE };
  if (m->state == DONE) return m->used;
  if (m->state == BUSY) return false; /* a circle */
  m->state = BUSY;
  bool ok = !m->bad[0];
  if (!ok) say(m->why, sizeof m->why, "%s", m->bad);
  for (const XmlNode *n = ok ? m->doc->root->child : NULL; n && ok; n = n->next)
    if (!strcmp(n->name, "needs")) {
      const char *id = xml_get(n, "mod", ""), *v = xml_get(n, "version", "");
      Mod *o = find(id);
      if (!o)
        ok = say(m->why, sizeof m->why,
                 "It needs the package %s, which is not there.", id);
      else if (!o->wanted)
        ok = say(m->why, sizeof m->why,
                 "It needs the package %s, which is switched off.", id);
      else if (!use(o))
        ok = say(m->why, sizeof m->why,
                 o->state == BUSY
                     ? "It needs the package %s, and that one needs this one."
                     : "It needs the package %s, which cannot be used.",
                 id);
      else if (older(o->version, v))
        ok = say(m->why, sizeof m->why,
                 "It needs version %s of the package %s. Version %s is there.",
                 v, id, o->version);
    }
  for (int i = 0; i < nused && ok; i++)
    if (conflict(m, used[i]) || conflict(used[i], m))
      ok = say(m->why, sizeof m->why,
               "It does not work together with the package %s.", used[i]->id);
  if (ok) ok = lay(m);
  m->state = DONE;
  m->used = ok;
  if (ok)
    used[nused++] = m;
  else
    wf_log("warning: package %s is not used: %s", m->id, m->why);
  return ok;
}
void mods_start(void) {
  vfs_bare();
  nused = nareas = noutfits = ncases = 0;
  char id[80];
  for (int i = 0; i < nall; i++) {
    Mod *m = all[i];
    m->used = false;
    m->state = 0;
    free(m->notes);
    m->notes = NULL;
    say(m->why, sizeof m->why, "%s", m->bad);
  }
  if (none) return;
  for (const char *p = chosen; (p = next_name(p, id, sizeof id));) {
    Mod *m = find(id);
    if (m)
      use(m);
    else
      wf_log("warning: package %s is not there", id);
  }
  for (int i = 0; i < nall; i++)
    if (all[i]->given) use(all[i]);
}
void mods_fail(const Mod *m, const char *why) {
  Mod *x = all[m->no - 1];
  say(x->bad, sizeof x->bad, "%s", why);
  mods_start();
}
bool mods_refresh(char *err, size_t max) {
  XmlDoc *d[MODS] = {0};
  bool ok = true;
  char e[320];
  for (int i = 0; i < nused && ok; i++) {
    Files l = {0};
    d[i] = doc_read(used[i], e, sizeof e);
    ok = d[i] && files_read(used[i], d[i], &l, e, sizeof e);
    files_free(&l);
    if (ok && strcmp(xml_get(d[i]->root, "id", ""), used[i]->id))
      ok = say(e, sizeof e,
               "mod.xml: The id has changed. Start the game again.");
    if (!ok) say(err, max, "%s: %s", used[i]->id, e);
  }
  for (int i = 0; i < nused; i++)
    if (ok)
      adopt(used[i], d[i]);
    else
      xml_free(d[i]);
  if (ok) mods_start();
  return ok;
}

/* ---- finding them ---- */

static bool is_dir(const char *p) {
  SDL_PathInfo pi;
  return SDL_GetPathInfo(p, &pi) && pi.type == SDL_PATHTYPE_DIRECTORY;
}
static Mod *add_one(const char *path, bool given) {
  if (nall == MODS) {
    wf_log("warning: more than %d packages, %s is left out", MODS, path);
    return NULL;
  }
  Mod *m = all[nall] = calloc(1, sizeof *m);
  m->no = ++nall;
  m->name = m->version = m->author = m->license = m->about = "";
  snprintf(m->path, sizeof m->path, "%s", path);
  for (size_t n = strlen(m->path); n > 1 && strchr("/\\", m->path[n - 1]);)
    m->path[--n] = 0;
  if (!is_dir(path)) { /* mod.xml can stand in one folder, as many programs pack
                          it */
    m->zip = zip_open(path, m->bad, sizeof m->bad);
    int hit = 0;
    for (int i = 0; m->zip && i < m->zip->n; i++) {
      const char *f = m->zip->f[i].name, *s = strchr(f, '/');
      if (!strcmp(f, "mod.xml")) {
        m->root[0] = 0;
        hit = 1;
        break;
      }
      if (s && !strcmp(s + 1, "mod.xml") &&
          (size_t)(s - f) < sizeof m->root - 2 && !hit++)
        snprintf(m->root, sizeof m->root, "%.*s", (int)(s - f) + 1, f);
    }
    if (m->zip && !hit)
      say(m->bad, sizeof m->bad, "There is no mod.xml in this file.");
  }
  XmlDoc *d = m->bad[0] ? NULL : doc_read(m, m->bad, sizeof m->bad);
  if (d) adopt(m, d);
  const char *b = m->path;
  for (const char *p = m->path; *p; p++)
    if (*p == '/' || *p == '\\') b = p + 1;
  char id[32];
  if (d)
    snprintf(id, sizeof id, "%s", xml_get(d->root, "id", ""));
  else {
    snprintf(id, sizeof id, "%.20s", b);
    m->name = SDL_strdup(b);
  }
  const Mod *twin = find(id);
  if (twin && d && !given)
    say(m->bad, sizeof m->bad,
        "There is another package with the id %.24s: %.200s", id, twin->path);
  if (twin)
    snprintf(m->id, sizeof m->id, "%.20s?%d", id, m->no);
  else
    snprintf(m->id, sizeof m->id, "%s", id);
  if (m->bad[0]) wf_log("warning: package %s: %s", b, m->bad);
  return m;
}
static int SDLCALL by_text(const void *a, const void *b) {
  return SDL_strcasecmp(*(char *const *)a, *(char *const *)b);
}
void mods_find(const char *dir) {
  snprintf(folder, sizeof folder, "%s", dir);
  int n = 0;
  char **l = SDL_GlobDirectory(dir, "*", 0, &n), p[1200];
  if (l)
    SDL_qsort(l, (size_t)n, sizeof *l,
              by_text); /* only Windows gives them sorted */
  for (int i = 0; i < n; i++) {
    if (strchr(l[i], '/') || l[i][0] == '.') continue;
    snprintf(p, sizeof p, "%s/%s", dir, l[i]);
    char x[1240];
    snprintf(x, sizeof x, "%s/mod.xml", p);
    if (is_dir(p) ? SDL_GetPathInfo(x, NULL) : ends(l[i], ".zip"))
      add_one(p, false);
  }
  SDL_free(l);
  mods_choose(chosen);
}
void mods_add(const char *path) {
  if (!SDL_GetPathInfo(path, NULL))
    wf_fatal("--mod %s\nThere is no such package.", path);
  int was = nall;
  Mod *m = add_one(path, true);
  if (!m) return;
  for (int i = 0; i < was; i++)
    if (all[i]->doc && m->doc &&
        !strcmp(all[i]->id,
                xml_get(m->doc->root, "id",
                        ""))) { /* the one from the command line takes the place
                                   of the one in the folder */
      Mod *o = all[i];
      all[i] = m;
      m->no = i + 1;
      snprintf(m->id, sizeof m->id, "%s", o->id);
      xml_free(o->doc);
      zip_close(o->zip);
      free(o);
      nall--;
      break;
    }
  m->given = m->wanted = true;
}
void mods_none(void) { none = true; }
void mods_choose(const char *ids) {
  char id[80];
  if (ids != chosen) {
    snprintf(chosen, sizeof chosen, "%s", ids);
    none = false;
  }
  for (int i = 0; i < nall; i++) all[i]->wanted = all[i]->given;
  for (const char *p = chosen; (p = next_name(p, id, sizeof id));) {
    Mod *m = find(id);
    if (m) m->wanted = true;
  }
}
const char *mods_chosen(void) { return chosen; }
const char *mods_folder(void) { return folder; }

/* ---- for the others ---- */

int mods_count(void) { return nall; }
const Mod *mods_at(int i) {
  char id[80];
  int k = 0;
  Mod *m;
  for (const char *p = chosen; (p = next_name(p, id, sizeof id));)
    if ((m = find(id)) && k++ == i) return m;
  for (int j = 0; j < nall; j++)
    if (!in_list(chosen, all[j]->id) && k++ == i) return all[j];
  return NULL;
}
int mods_used(void) { return nused; }
const Mod *mods_use(int k) { return used[k]; }
const Mod *mods_blame(const char *s) {
  for (int i = 0; s && i < nused; i++) {
    size_t l = strlen(used[i]->id);
    if (!strncmp(s, used[i]->id, l) && s[l] == ':') return used[i];
  }
  return NULL;
}
const char *mods_of(int owner) {
  return owner > 0 && owner <= nall ? all[owner - 1]->id : "";
}
const char *mods_file(const Mod *m, const char *p, const char *file) {
  static char k[4][400];
  static int r;
  char *o = k[r++ & 3];
  snprintf(o, sizeof k[0], "mod:%s/%s/%s", m->id, p, file);
  return vfs_exists(o) ? o : NULL;
}
int mods_areas(void) { return nareas; }
const ModArea *mods_area(int i) { return &areas[i]; }
const ModArea *mods_area_find(const char *name) {
  for (int i = nareas; i--;)
    if (!SDL_strcasecmp(areas[i].name, name)) return &areas[i];
  return NULL;
}
int mods_outfits(void) { return noutfits; }
const ModOutfit *mods_outfit(int i) { return &outfits[i]; }
int mods_cases(void) { return ncases; }
const ModCase *mods_case(int i) { return &cases[i]; }
const ModCase *mods_case_find(const char *id) {
  for (int i = 0; i < ncases; i++)
    if (!strcmp(cases[i].mod->id, id)) return &cases[i];
  return NULL;
}
void mods_saved(const Mod *only, void (*each)(char, const char *, void *),
                void *ud) {
  static const char *const a[] = {"flags", "numbers", "items"};
  char s[80];
  for (int i = 0; i < nused; i++)
    for (const XmlNode *n = !only || only == used[i] ? used[i]->doc->root->child
                                                     : NULL;
         n; n = n->next)
      if (!strcmp(n->name, "save"))
        for (int k = 0; k < 3; k++)
          for (const char *p = xml_get(n, a[k], "");
               (p = next_name(p, s, sizeof s));)
            each("bni"[k], s, ud);
  static const char *const own[] = {
      "Flag_Mys%sSolved", "AreaCurrent_Mys%s", "EntryCurrent_Mys%s",
      "PlayerActor_Mys%s"}; /* the names that main.lua makes of the id */
  for (int i = 0; i < ncases; i++)
    if (!only || only == cases[i].mod)
      for (int k = 0; k < COUNT(own); k++) {
        snprintf(s, sizeof s, own[k], cases[i].mod->id);
        each(k ? 's' : 'b', s, ud);
      }
}
