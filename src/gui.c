/* XML interface toolkit, see gui.h and ui/README.md.

   Loading   every file is parsed once; attributes with Lua in them are compiled
   once. Building  each frame the elements become boxes: if, each and templates
   are resolved, values are computed. Layout    boxes get their rectangles, in
   units, see ui_fit(). Lua       names are looked up in: the loop or template,
   the screen, widgets.xml, the host table, the game. */
#include "gui.h"
#include "ui.h"
#include "xml.h"
#include "mods.h"
#include "sound.h"
#include <SDL3/SDL.h>

/* ---- names of the format ---- */

/* E_TEMPLATE + i: templates of widgets.xml */
typedef enum {
  E_BOX,
  E_ITEM,
  E_ZONE,
  E_COLUMN,
  E_ROW,
  E_GRID,
  E_SCROLL,
  E_FILL,
  E_FRAME,
  E_TEXT,
  E_IMAGE,
  E_ACTOR,
  E_TRIANGLE,
  E_GRAPH,
  E_BOXES,
  E_GROUP = E_BOXES,
  E_SLOT,
  E_ON,
  E_SCRIPT,
  E_BACKDROP,
  E_SCREEN,
  E_TEMPLATE = 100
} Elem;
static const char *const ELEMS[] = {
    "box",   "item",  "zone", "column", "row",      "grid",     "scroll",
    "fill",  "frame", "text", "image",  "actor",    "triangle", "graph",
    "group", "slot",  "on",   "script", "backdrop", "screen"};

enum {
  A_X = 1,
  A_Y,
  A_RIGHT,
  A_BOTTOM,
  A_WIDTH,
  A_HEIGHT,
  A_MINW,
  A_MINH,
  A_MAXW,
  A_MAXH,
  A_ALIGN,
  A_VALIGN,
  A_PADDING,
  A_GAP,
  A_COLUMNS,
  A_GROW,
  A_PIVOT,
  A_KEEP,
  A_COLOR,
  A_FROM,
  A_TO,
  A_DIRECTION,
  A_THICKNESS,
  A_FONT,
  A_SIZE,
  A_SHADOW,
  A_WRAP,
  A_TEXT,
  A_REVEAL,
  A_SRC,
  A_SCALE,
  A_SKIN,
  A_OPACITY,
  A_POINT,
  A_BAR,
  A_TRACK,
  A_START,
  A_ID,
  A_DISABLED,
  A_AUTOFOCUS,
  A_TABS,
  A_IF,
  A_EACH,
  A_CLICK,
  A_LEFT,
  A_RIGHTKEY,
  A_DRAG,
  A_BACK,
  A_OPEN,
  A_TYPE,
  A_TYPING,
  A_TICK,
  A_DO,
  A_KEY,
  A_MOVIE,
  A_READY,
  A_READYMUSIC,
  A_MODEL,
  A_CAMERA,
  A_HIDE,
  A_EYE,
  A_AT,
  A_ENTER_EYE,
  A_ENTER_AT,
  A_BLUR,
  A_ACTOR,
  A_CLIP,
  A_TURN,
  A_LEVELS,
  A_PARAM
};
/* plain text; text with {expressions}; an expression; statements */
enum { LUA_NEVER, LUA_VALUE, LUA_CONDITION, LUA_CODE };
static const struct {
  const char *name;
  int id, lua;
} ATTRS[] = {{"x", A_X, 1},
             {"y", A_Y, 1},
             {"right", A_RIGHT, 1},
             {"bottom", A_BOTTOM, 1},
             {"width", A_WIDTH, 1},
             {"height", A_HEIGHT, 1},
             {"min-width", A_MINW, 1},
             {"min-height", A_MINH, 1},
             {"max-width", A_MAXW, 1},
             {"max-height", A_MAXH, 1},
             {"align", A_ALIGN, 1},
             {"valign", A_VALIGN, 1},
             {"padding", A_PADDING, 1},
             {"gap", A_GAP, 1},
             {"columns", A_COLUMNS, 1},
             {"grow", A_GROW, 1},
             {"pivot", A_PIVOT, 1},
             {"keep", A_KEEP, 1},
             {"color", A_COLOR, 1},
             {"from", A_FROM, 1},
             {"to", A_TO, 1},
             {"direction", A_DIRECTION, 1},
             {"thickness", A_THICKNESS, 1},
             {"font", A_FONT, 1},
             {"size", A_SIZE, 1},
             {"shadow", A_SHADOW, 1},
             {"wrap", A_WRAP, 1},
             {"text", A_TEXT, 1},
             {"reveal", A_REVEAL, 1},
             {"src", A_SRC, 1},
             {"scale", A_SCALE, 1},
             {"skin", A_SKIN, 1},
             {"opacity", A_OPACITY, 1},
             {"point", A_POINT, 1},
             {"bar", A_BAR, 1},
             {"track", A_TRACK, 1},
             {"start", A_START, 1},
             {"id", A_ID, 1},
             {"disabled", A_DISABLED, 1},
             {"autofocus", A_AUTOFOCUS, 1},
             {"tabs", A_TABS, 1},
             {"if", A_IF, 2},
             {"each", A_EACH, 2},
             {"on-click", A_CLICK, 3},
             {"on-left", A_LEFT, 3},
             {"on-right", A_RIGHTKEY, 3},
             {"on-drag", A_DRAG, 3},
             {"on-back", A_BACK, 3},
             {"on-open", A_OPEN, 3},
             {"on-type", A_TYPE, 3},
             {"typing", A_TYPING, 2},
             {"on-tick", A_TICK, 3},
             {"do", A_DO, 3},
             {"key", A_KEY, 0},
             {"movie", A_MOVIE, 0},
             {"ready-in", A_READY, 0},
             {"ready-music", A_READYMUSIC, 0},
             {"model", A_MODEL, 0},
             {"camera", A_CAMERA, 0},
             {"hide", A_HIDE, 0},
             {"eye", A_EYE, 0},
             {"at", A_AT, 0},
             {"enter-eye", A_ENTER_EYE, 0},
             {"enter-at", A_ENTER_AT, 0},
             {"blur", A_BLUR, 0},
             {"type", A_ACTOR, 1},
             {"clip", A_CLIP, 1},
             {"turn", A_TURN, 1},
             {"levels", A_LEVELS, 1}};
static const struct {
  const char *name;
  size_t off;
} KEYS[] = {{"menu", offsetof(Input, menu)},
            {"back", offsetof(Input, back)},
            {"journal", offsetof(Input, journal)},
            {"inventory", offsetof(Input, inventory)},
            {"map", offsetof(Input, map)},
            {"log", offsetof(Input, log)},
            {"solve", offsetof(Input, solve)},
            {"look", offsetof(Input, first_person)},
            {"advance", offsetof(Input, advance)}};

/* ---- what the files hold ---- */

typedef struct {
  char name[32];
  Col c;
} NamedCol;
typedef struct {
  char name[32], params[12][24];
  int nparam;
  const XmlNode *root;
} Tpl;
typedef struct {
  char name[32];
  const XmlNode *node;
} Skin;
/* extra: of a package */
typedef struct {
  char id[48];
  const XmlNode *root;
  bool extra;
} Screen;
/* of texts.xml: a <replace> or a <name> */
typedef struct {
  const char *was, *now, *file;
  XmlAttr *value;
  int line;
  bool seen;
} Words;
typedef struct { /* one complete reading of the ui folder, so that a reload with
                    a mistake can be thrown away */
  XmlDoc *docs[256];
  int ndoc;
  NamedCol cols[96];
  int ncol;
  char fonts[F_MAX][32];
  int nfont;
  Tpl tpls[96];
  int ntpl;
  Skin skins[64];
  int nskin;
  Screen screens[128];
  int nscreen;
  int env;
  int errors;
  Words *words;
  int nword;
  bool starts[256];
  Words names[512];
  int nname;
  const char *leftover, *except, *title;
  int nleft;
  Shadow shadow;
  float zoom, near_, ceiling, out, wait; /* near_: 0 without <camera> */
  XmlNode *awards[64];
  int naward, award_env; /* achievements.xml */
} Set;
static Set *set;
static char ui_dir[1024];
static int host = LUA_NOREF;
static char last_error[320];
static Uint64 error_at;

void gui_problem(const char *msg) {
  snprintf(last_error, sizeof last_error, "%s", msg);
  error_at = SDL_GetTicks();
}
static void problem(const char *msg) {
  wf_log("warning: ui: %s", msg);
  gui_problem(msg);
}
static void wrong(Set *s, const XmlNode *n, int line, const char *fmt, ...) {
  char m[300];
  int k = snprintf(m, sizeof m, "%s:%d: ", n->file, line);
  va_list a;
  va_start(a, fmt);
  vsnprintf(m + k, sizeof m - (size_t)k, fmt, a);
  va_end(a);
  if (!s->errors++)
    problem(m);
  else
    wf_log("warning: ui: %s", m);
}
const char *gui_error(bool recent) {
  return recent && SDL_GetTicks() - error_at > 10000 ? "" : last_error;
}
const char *gui_path(const char *f) {
  static char p[2][1200];
  static int k;
  k ^= 1;
  snprintf(p[k], sizeof p[k], "%s/%s", ui_dir, f);
  return p[k];
}
/* A file of the interface: that of the last package that has it, or the one in
 * the folder ui */
static const char *in_mod(const char *f) {
  for (int i = mods_used(); i--;) {
    const char *k = mods_file(mods_use(i), "ui", f);
    if (k) return k;
  }
  return NULL;
}
static bool stays(const char *f) {
  for (const char *p = f; (p = strstr(p, "..")); p++)
    if ((p == f || p[-1] == '/' || p[-1] == '\\') &&
        (!p[2] || p[2] == '/' || p[2] == '\\'))
      return false;
  return true;
}
u8 *gui_file(const char *f, size_t *n) {
  size_t k;
  if (!n) n = &k;
  *n = 0;
  const char *m = in_mod(f);
  return m ? vfs_read(m, n) : stays(f) ? file_load(gui_path(f), n) : NULL;
}
bool gui_there(const char *f) {
  SDL_PathInfo pi;
  return in_mod(f) || (stays(f) && SDL_GetPathInfo(gui_path(f), &pi) &&
                       pi.type == SDL_PATHTYPE_FILE && pi.size);
}
int gui_screen_count(void) { return set ? set->nscreen : 0; }

/* ---- Lua ---- */

void gui_push_host(lua_State *L) { lua_rawgeti(L, LUA_REGISTRYINDEX, host); }
static void push_env(const Set *s) {
  lua_rawgeti(L0, LUA_REGISTRYINDEX, s->env);
}
/* Gives the table on top of the stack a metatable: reads fall through to the
 * table at index `up`. */
static void inherit(int up) {
  up = up < 0 ? lua_gettop(L0) + 1 + up : up;
  lua_newtable(L0);
  lua_pushvalue(L0, up);
  lua_setfield(L0, -2, "__index");
  lua_setmetatable(L0, -2);
}
static int l_str(lua_State *L) {
  if (lua_isnoneornil(L, 1) || (lua_isboolean(L, 1) && !lua_toboolean(L, 1)))
    lua_pushliteral(L, "");
  else if (!lua_isstring(L, 1))
    lua_pushstring(L, luaL_typename(L, 1));
  else
    lua_settop(L, 1);
  return 1;
}
static void host_init(void) {
  lua_pushvalue(L0, LUA_GLOBALSINDEX);
  lua_newtable(L0);
  inherit(-2);
  lua_pushcfunction(L0, l_str);
  lua_setfield(L0, -2, "str");
  host = luaL_ref(L0, LUA_REGISTRYINDEX);
  lua_pop(L0, 1);
}
static void host_num(const char *k, double v) {
  gui_push_host(L0);
  lua_pushnumber(L0, v);
  lua_setfield(L0, -2, k);
  lua_pop(L0, 1);
}
static void host_bool(const char *k, bool v) {
  gui_push_host(L0);
  lua_pushboolean(L0, v);
  lua_setfield(L0, -2, k);
  lua_pop(L0, 1);
}

typedef struct {
  char *s;
  size_t n, cap;
} Buf;
static void put(Buf *b, const char *s, size_t n) {
  if (b->n + n + 1 > b->cap) {
    b->cap = (b->n + n + 1) * 2;
    b->s = realloc(b->s, b->cap);
  }
  memcpy(b->s + b->n, s, n);
  b->n += n;
  b->s[b->n] = 0;
}
static void puts_(Buf *b, const char *s) { put(b, s, strlen(s)); }
static void put_quoted(Buf *b, const char *s, size_t n) {
  puts_(b, "\"");
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '\n')
      puts_(b, "\\n");
    else {
      if (s[i] == '"' || s[i] == '\\') puts_(b, "\\");
      put(b, s + i, 1);
    }
  }
  puts_(b, "\"");
}
/* End of the expression that starts behind a '{': the matching '}', not
 * counting those in strings. */
static const char *closing(const char *s) {
  int depth = 1;
  for (; *s; s++) {
    if (*s == '\'' || *s == '"') {
      char q = *s++;
      while (*s && *s != q) {
        if (*s == '\\' && s[1]) s++;
        s++;
      }
      if (!*s) return NULL;
    } else if (*s == '{')
      depth++;
    else if (*s == '}' && !--depth)
      return s;
  }
  return NULL;
}
/* Leaves a function on the stack. Blank lines in front make Lua's messages show
 * the line of the file. */
static bool compile(Set *s, const XmlNode *n, int line, const char *code) {
  Buf b = {0};
  for (int i = 1; i < line; i++) puts_(&b, "\n");
  puts_(&b, code);
  char name[128];
  snprintf(name, sizeof name, "=%s", n->file);
  int r = 1;
  if (b.n && *b.s == 27)
    lua_pushfstring(L0, "%s: compiled scripts are not allowed", n->file);
  else
    r = luaL_loadbuffer(L0, b.s, b.n, name);
  free(b.s);
  if (!r) return true;
  const char *m = lua_tostring(L0, -1);
  if (!s->errors++)
    problem(m);
  else
    wf_log("warning: ui: %s", m);
  lua_pop(L0, 1);
  return false;
}
static void compile_attr(Set *s, const XmlNode *n, XmlAttr *a, int mode) {
  Buf b = {0};
  const char *v = a->value;
  if (mode == LUA_NEVER || (mode == LUA_VALUE && !strchr(v, '{'))) return;
  if (mode == LUA_CODE)
    puts_(&b, v);
  else if (mode == LUA_CONDITION) {
    if (a->id == A_EACH) {
      char *in = strstr(a->value, " in ");
      if (!in) {
        wrong(s, n, a->line, "write each=\"name in list\"");
        return;
      }
      *in = 0;
      v = in + 4;
    }
    puts_(&b, "return ");
    puts_(&b, v);
  } else {
    puts_(&b, "return ");
    const char *e = closing(v + 1);
    if (*v == '{' && e && !e[1])
      put(&b, v + 1, (size_t)(e - v) - 1); /* the whole value: any type */
    else
      for (bool first = true; *v; first = false) {
        if (!first) puts_(&b, " .. ");
        if (*v != '{') {
          size_t l = strcspn(v, "{");
          put_quoted(&b, v, l);
          v += l;
          continue;
        }
        e = closing(v + 1);
        if (!e) {
          wrong(s, n, a->line, "%s: { is not closed", a->name);
          free(b.s);
          return;
        }
        puts_(&b, "str(");
        put(&b, v + 1, (size_t)(e - v) - 1);
        puts_(&b, ")");
        v = e + 1;
      }
  }
  if (compile(s, n, a->line, b.s ? b.s : ""))
    a->ref = luaL_ref(L0, LUA_REGISTRYINDEX);
  free(b.s);
}

/* ---- loading ---- */

static Tpl *tpl_find(Set *s, const char *name) {
  for (int i = 0; i < s->ntpl; i++)
    if (!strcmp(s->tpls[i].name, name)) return &s->tpls[i];
  return NULL;
}
static int tpl_param(const Tpl *t, const char *name) {
  for (int i = 0; i < t->nparam; i++)
    if (!strcmp(t->params[i], name)) return i;
  return -1;
}
static const XmlNode *skin_find(const Set *s, const char *name) {
  for (int i = 0; i < s->nskin; i++)
    if (!strcmp(s->skins[i].name, name)) return s->skins[i].node;
  return NULL;
}
static int font_find(const Set *s, const char *name) {
  for (int i = 0; i < s->nfont; i++)
    if (!strcmp(s->fonts[i], name)) return i;
  return -1;
}

/* "gold", "#rrggbb", "#rrggbbaa", followed by /alpha and *brightness in any
 * order. */
static bool parse_color(const Set *s, const char *t, Col *c) {
  size_t l = strcspn(t, "/*");
  bool ok = false;
  *c = (Col){1, 0, 1, 1};
  if (*t == '#') {
    char h[16];
    snprintf(h, sizeof h, "%.*s", (int)(l - 1 < 15 ? l - 1 : 15), t + 1);
    char *e;
    unsigned long v = strtoul(h, &e, 16);
    if (l == 7) v = v << 8 | 255;
    if (!*e && (l == 7 || l == 9)) {
      *c = (Col){(float)(v >> 24 & 255) / 255, (float)(v >> 16 & 255) / 255,
                 (float)(v >> 8 & 255) / 255, (float)(v & 255) / 255};
      ok = true;
    }
  } else
    for (int i = 0; i < s->ncol && !ok; i++)
      if (strlen(s->cols[i].name) == l && !strncmp(s->cols[i].name, t, l)) {
        *c = s->cols[i].c;
        ok = true;
      }
  for (t += l; *t;) {
    char op = *t++, *e;
    float f = strtof(t, &e);
    if (e == t) return false;
    t = e;
    if (op == '/')
      c->a *= f;
    else {
      c->r *= f;
      c->g *= f;
      c->b *= f;
    }
  }
  return ok;
}

static void squeeze(
    char *s) { /* white space of the file layout is not part of a text */
  char *o = s;
  for (s += strspn(s, " \t\n"); *s;) {
    if (strchr(" \t\n", *s)) {
      s += strspn(s, " \t\n");
      if (*s) *o++ = ' ';
    } else
      *o++ = *s++;
  }
  *o = 0;
}
/* Attributes that mean one number. It does not become a text and a number again
 * in every frame: that would take longer than all the rest. */
static bool plain(int id) {
  switch (id) {
    case A_X:
    case A_Y:
    case A_RIGHT:
    case A_BOTTOM:
    case A_WIDTH:
    case A_HEIGHT:
    case A_MINW:
    case A_MINH:
    case A_MAXW:
    case A_MAXH:
    case A_GROW:
    case A_COLUMNS:
    case A_THICKNESS:
    case A_SIZE:
    case A_REVEAL:
    case A_OPACITY:
    case A_TURN:
    case A_TABS:
      return true;
    default:
      return false;
  }
}
/* XmlAttr.known of a value without Lua: a number with something behind it, a
 * part of the room, only a number, a color */
enum { K_NOT, K_BEGINS, K_PERCENT, K_NUMBER, K_COLOR };
static void know(XmlAttr *a) {
  char *e;
  const double d = strtod(a->value, &e);
  if (e != a->value) {
    a->as.num = d;
    a->known = !*e ? K_NUMBER : *e == '%' ? K_PERCENT : K_BEGINS;
  }
}
/* Resolves the names of one element and compiles its Lua. */
static void link(Set *s, XmlNode *n) {
  n->tag = -1;
  for (int i = 0; i < COUNT(ELEMS); i++)
    if (!strcmp(n->name, ELEMS[i])) n->tag = i;
  const Tpl *t = n->tag < 0 ? tpl_find(s, n->name) : NULL;
  if (t) n->tag = E_TEMPLATE + (int)(t - s->tpls);
  if (n->tag < 0) {
    wrong(s, n, n->line, "there is no element <%s>", n->name);
    return;
  }
  /* it runs when the screen opens */
  if (n->tag == E_SCRIPT) {
    if (n->text && compile(s, n, n->text_line, n->text)) lua_pop(L0, 1);
    return;
  }
  if (n->text) {
    squeeze(n->text);
    if (n->tag == E_TEXT || t)
      n->attr[n->nattr++] = (XmlAttr){
          .name = "text", .value = n->text, .line = n->text_line, .ref = -2};
    else
      wrong(s, n, n->text_line, "text must stand in a <text> element");
  }
  for (int i = 0; i < n->nattr; i++) {
    XmlAttr *a = &n->attr[i];
    int mode = -1;
    if (t && tpl_param(t, a->name) >= 0) {
      a->id = A_PARAM;
      mode = LUA_VALUE;
    }
    for (int k = 0; k < COUNT(ATTRS) && mode < 0; k++)
      if (!strcmp(ATTRS[k].name, a->name)) {
        a->id = ATTRS[k].id;
        mode = ATTRS[k].lua;
      }
    if (mode < 0) {
      wrong(s, n, a->line, "<%s> has no attribute %s", n->name, a->name);
      continue;
    }
    compile_attr(s, n, a, mode);
    if (a->id == A_IF) n->cond = a;
    if (a->id == A_EACH) n->each = a;
    if (a->ref != -2 || mode != LUA_VALUE) continue;
    Col c;
    const char *v = a->value; /* fixed values can be read and checked now */
    if (plain(a->id) || a->id == A_PARAM) know(a);
    if (a->id == A_COLOR || a->id == A_FROM || a->id == A_TO ||
        a->id == A_BAR || a->id == A_TRACK) {
      if (parse_color(s, v, &c)) {
        memcpy(a->as.rgba, &c, sizeof c);
        a->known = K_COLOR;
      } else
        wrong(s, n, a->line, "there is no color \"%s\"", v);
    }
    if (a->id == A_FONT && font_find(s, v) < 0)
      wrong(s, n, a->line, "there is no font \"%s\"", v);
    if (a->id == A_SKIN && !skin_find(s, v))
      wrong(s, n, a->line, "there is no skin \"%s\"", v);
    if (a->id == A_SCALE && strcmp(v, "inside"))
      wrong(s, n, a->line, "scale can only be \"inside\"");
    if (a->id == A_SRC ||
        (a->id == A_PARAM &&
         (strstr(v, ".tbf") || strstr(v, ".png") || strstr(v, ".svg") ||
          strstr(v, ".dstex") || strstr(v, ".bin")))) {
      char f[96];
      snprintf(f, sizeof f, "%.*s", (int)strcspn(v, "#"), v);
      if (!vfs_exists(f) && !gui_there(f))
        wrong(s, n, a->line, "there is no picture %s", v);
    }
  }
  if (n->tag == E_ON) {
    bool ok = false;
    for (int i = 0; i < COUNT(KEYS); i++)
      ok |= !strcmp(xml_get(n, "key", ""), KEYS[i].name);
    if (!ok)
      wrong(
          s, n, n->line,
          "<on> needs the name of a key: menu, back, journal, inventory, map, log, solve, look or advance");
  }
  for (XmlNode *c = n->child; c; c = c->next) link(s, c);
}
/* m: the package, or NULL for the folder ui. The id of a package stands in
 * front of its messages. */
static XmlDoc *read(Set *s, const Mod *m, const char *file, const char *root) {
  char err[300], shown[96];
  const char *k = m ? mods_file(m, "ui", file) : NULL;
  if (m && !k) return NULL;
  char *src =
      m ? (char *)vfs_read(k, NULL) : (char *)file_load(gui_path(file), NULL);
  snprintf(shown, sizeof shown, "%s%s%s", m ? m->id : "", m ? ": " : "", file);
  if (!src) {
    snprintf(err, sizeof err, "%s cannot be read", shown);
    if (!s->errors++) problem(err);
    return NULL;
  }
  XmlDoc *d = xml_parse(shown, src, err, sizeof err);
  SDL_free(src);
  if (!d) {
    if (!s->errors++)
      problem(err);
    else
      wf_log("warning: ui: %s", err);
    return NULL;
  }
  if (s->ndoc < COUNT(s->docs)) s->docs[s->ndoc++] = d;
  if (strcmp(d->root->name, root)) {
    wrong(s, d->root, d->root->line, "the outermost element must be <%s>",
          root);
    return NULL;
  }
  return d;
}
static void run_script(Set *s,
                       const XmlNode *n) { /* the environment is on top of the
                                              stack and stays there */
  if (!n->text || !compile(s, n, n->text_line, n->text)) return;
  lua_pushvalue(L0, -2);
  lua_setfenv(L0, -2);
  if (lua_pcall(L0, 0, 0, 0)) {
    problem(lua_tostring(L0, -1));
    s->errors++;
    lua_pop(L0, 1);
  }
}

/* ---- texts.xml ---- */

static bool blank(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}
static void unfold(char *s) { /* a line break in the file stands for one space;
                                 other white space is kept */
  char *o = s, *e;
  for (s += strspn(s, " \t\n"); *s;) {
    size_t l = strspn(s, " \t\n");
    if (!l) {
      *o++ = *s++;
      continue;
    }
    e = s + l;
    if (!*e) break;
    if (memchr(s, '\n', l))
      *o++ = ' ';
    else {
      memmove(o, s, l);
      o += l;
    }
    s = e;
  }
  *o = 0;
}
/* How much of s the words w cover, 0 if s does not begin with them. Any white
 * space is as good as any other. */
static size_t covers(const char *s, const char *w) {
  const char *b = s;
  for (; *w; w++) {
    if (*w != ' ') {
      if (*s++ != *w) return 0;
      continue;
    }
    if (!blank(*s)) return 0;
    while (blank(*s)) s++;
  }
  return (size_t)(s - b);
}
static void load_texts(
    Set *s, const Mod *m) { /* the first that fits is used, so the last package
                               comes first and the folder ui at the end */
  XmlDoc *d = read(s, m, "texts.xml", "texts");
  int more = 0;
  if (!d) return;
  for (const XmlNode *n = d->root->child; n; n = n->next)
    more += !strcmp(n->name, "replace");
  s->words =
      realloc(s->words, (size_t)(s->nword + more + 1) * sizeof *s->words);
  for (const XmlNode *n = d->root->child; n; n = n->next) {
    if (!strcmp(n->name, "leftovers") && !m) {
      s->leftover = xml_get(n, "words", "");
      s->except = xml_get(n, "except", "");
      continue;
    }
    if (!strcmp(n->name, "window")) {
      if (!s->title) s->title = xml_get(n, "title", "");
      continue;
    }
    if (!strcmp(n->name, "name")) {
      Words w = {.was = xml_get(n, "of", ""),
                 .now = n->text,
                 .file = n->file,
                 .line = n->line};
      if (!*w.was || !w.now || s->nname == COUNT(s->names)) {
        wrong(s, n, n->line,
              "<name> needs of=\"...\" and a text, and there can be %d of them",
              COUNT(s->names));
        continue;
      }
      squeeze(n->text);
      s->names[s->nname++] = w;
      continue;
    }
    if (strcmp(n->name, "replace")) {
      wrong(
          s, n, n->line,
          "texts.xml holds <window>, <replace>, <name> and <leftovers>, not <%s>",
          n->name);
      continue;
    }
    Words w = {.file = n->file, .line = n->line};
    for (XmlNode *c = n->child; c; c = c->next) {
      if (!strcmp(c->name, "was") && c->text && !w.was) {
        squeeze(c->text);
        w.was = c->text;
      } else if (!strcmp(c->name, "now") && !w.now) {
        if (c->text)
          unfold(c->text); /* the text becomes an attribute, so that it can hold
                              {expressions} like those of an element */
        w.now = c->text ? c->text : "";
        w.value = &c->attr[c->nattr++];
        *w.value = (XmlAttr){.name = "text",
                             .value = (char *)w.now,
                             .line = c->text ? c->text_line : c->line,
                             .ref = -2};
        compile_attr(s, c, w.value, LUA_VALUE);
      } else
        wrong(s, c, c->line,
              "a <replace> holds one <was> with a text and one <now>");
    }
    if (!w.was || !w.now) {
      wrong(s, n, n->line, "a <replace> needs <was> and <now>");
      continue;
    }
    s->starts[(u8)*w.was] = true;
    s->words[s->nword++] = w;
  }
}
static void put_now(Buf *b, const Words *w) {
  if (w->value->ref < 0) {
    puts_(b, w->now);
    return;
  }
  lua_rawgeti(L0, LUA_REGISTRYINDEX, w->value->ref);
  push_env(set);
  lua_setfenv(L0, -2);
  if (lua_pcall(L0, 0, 1, 0)) {
    problem(lua_tostring(L0, -1));
    G.errors++;
    puts_(b, "");
  } else
    puts_(b, lua_isstring(L0, -1) ? lua_tostring(L0, -1) : "");
  lua_pop(L0, 1);
}
static Words *find_words(const char *s, size_t *len) {
  for (int i = 0; i < set->nword; i++)
    if ((*len = covers(s, set->words[i].was))) return &set->words[i];
  return NULL;
}
char *gui_reword(const char *s) {
  Buf b = {0};
  const char *from = s;
  size_t l;
  if (!set) return NULL;
  while (*s) {
    Words *w = set->starts[(u8)*s] ? find_words(s, &l) : NULL;
    if (!w) {
      s++;
      continue;
    }
    put(&b, from, (size_t)(s - from));
    put_now(&b, w);
    w->seen = true;
    from = s += l;
  }
  if (b.s) puts_(&b, from);
  return b.s;
}
const Shadow *gui_shadow(void) {
  return set && set->shadow.src[0] ? &set->shadow : NULL;
}
float gui_zoom(void) { return set && set->zoom > 0 ? set->zoom : 1; }
float gui_near(void) { return set ? set->near_ : 0; }
float gui_ceiling(void) { return set && set->near_ > 0 ? set->ceiling : -1; }
float gui_out(void) { return set && set->near_ > 0 ? set->out : 3.6f; }
float gui_wait(void) { return set && set->near_ > 0 ? set->wait : 0.2f; }
const char *gui_title(void) {
  return set && set->title && *set->title ? set->title : "Kit";
}
const char *gui_name(const char *n) {
  n += strspn(n, "?^-*");
  for (int i = 0; set && i < set->nname; i++)
    if (!strcmp(set->names[i].was, n)) return set->names[i].now;
  return NULL;
}
static bool listed(const char *list, const char *s) {
  size_t l;
  for (; list && *list; list += l + (list[l] == '|'))
    if ((l = strcspn(list, "|")) == strlen(s) && !strncmp(list, s, l))
      return true;
  return false;
}
void gui_text_seen(const char *s) {
  char *n = gui_reword(s);
  const char *t = n ? n : s;
  size_t l;
  if (listed(set->except, s)) {
    free(n);
    return;
  }
  for (int i = 0; i < set->nname; i++)
    if (!strncmp(s, set->names[i].was, l = strlen(set->names[i].was)) &&
        !strcmp(s + l, "_OnTap"))
      set->names[i].seen = true;
  for (const char *w = set->leftover ? set->leftover : ""; *w;
       w += l + (w[l] == '|')) {
    l = strcspn(w, "|");
    for (const char *p = t; l && *p; p++)
      if (!strncmp(p, w, l) && !SDL_isalnum((u8)p[l]) &&
          (p == t || !SDL_isalnum((u8)p[-1]))) {
        wf_log("warning: \"%.*s\" is left in: %s", (int)l, w, t);
        set->nleft++;
        break;
      }
  }
  free(n);
}
int gui_text_report(void) {
  int bad = set->nleft;
  for (int i = 0; i < set->nword + set->nname; i++) {
    const Words *w =
        i < set->nword ? &set->words[i] : &set->names[i - set->nword];
    if (!w->seen && !mods_blame(w->file)) {
      wf_log("warning: %s:%d: no script holds \"%s\"", w->file, w->line,
             w->was);
      bad++;
    }
  }
  wf_log("check: %d replaced texts and %d names, %d problems", set->nword,
         set->nname, bad);
  return bad;
}

static void unref(const XmlNode *n) {
  for (; n; n = n->next) {
    for (int i = 0; i < n->nattr; i++)
      if (n->attr[i].ref >= 0)
        luaL_unref(L0, LUA_REGISTRYINDEX, n->attr[i].ref);
    unref(n->child);
  }
}
static void set_free(Set *s) {
  for (int i = 0; i < s->ndoc; i++) {
    unref(s->docs[i]->root);
    xml_free(s->docs[i]);
  }
  luaL_unref(L0, LUA_REGISTRYINDEX, s->env);
  luaL_unref(L0, LUA_REGISTRYINDEX, s->award_env);
  free(s->words);
  free(s);
}

/* theme.xml: names that a package gives again take the place of those before
 * it. Its letters stay those of the game, because a damaged font could harm the
 * program. */
static void load_theme(Set *s, const Mod *m, char files[][96]) {
  XmlDoc *th = read(s, m, "theme.xml", "theme");
  for (const XmlNode *n = th ? th->root->child : NULL; n; n = n->next) {
    if (!strcmp(n->name, "shadow")) {
      Shadow *w = &s->shadow;
      snprintf(w->src, sizeof w->src, "%s", xml_get(n, "src", ""));
      w->size = (float)SDL_atof(xml_get(n, "size", "1"));
      w->strength = clampf((float)SDL_atof(xml_get(n, "strength", "1")), 0, 1);
      if (!w->src[0] || (!gui_there(w->src) && !vfs_exists(w->src)))
        wrong(s, n, n->line, "there is no picture %s", w->src);
      if (!(w->size > 0))
        wrong(s, n, n->line, "the size of the shadow must be above 0");
      continue;
    }
    if (!strcmp(n->name, "zoom")) {
      s->zoom = (float)SDL_atof(xml_get(n, "times", "0"));
      if (!(s->zoom >= 1 && s->zoom <= 10))
        wrong(s, n, n->line, "<zoom> needs times, from 1 to 10");
      continue;
    }
    if (!strcmp(n->name, "camera")) {
      s->near_ = (float)SDL_atof(xml_get(n, "near", "0"));
      s->ceiling = (float)SDL_atof(xml_get(n, "ceiling", "-1"));
      s->out = (float)SDL_atof(xml_get(n, "out", "3.6"));
      s->wait = (float)SDL_atof(xml_get(n, "wait", "0.2"));
      if (!(s->near_ >= 0.01f && s->near_ <= 1 && s->ceiling >= 0 &&
            s->ceiling <= 2)) {
        s->near_ = 0;
        wrong(s, n, n->line,
              "<camera> needs near, from 0.01 to 1, and ceiling, from 0 to 2");
      } else if (!(s->out >= 0.5f && s->out <= 20 && s->wait >= 0 &&
                   s->wait <= 5)) {
        s->near_ = 0;
        wrong(s, n, n->line,
              "<camera>: out goes from 0.5 to 20, and wait from 0 to 5");
      }
      continue;
    }
    const char *name = xml_get(n, "name", "");
    if (!*name) {
      wrong(s, n, n->line, "<%s> needs a name", n->name);
      continue;
    }
    if (!strcmp(n->name, "color")) {
      int i = 0;
      while (i < s->ncol && strcmp(s->cols[i].name, name)) i++;
      Col c;
      if (!parse_color(s, xml_get(n, "value", ""), &c))
        wrong(s, n, n->line, "color %s: \"%s\" is not a color", name,
              xml_get(n, "value", ""));
      if (i == COUNT(s->cols)) {
        wrong(s, n, n->line, "there can be %d colors", COUNT(s->cols));
        continue;
      }
      snprintf(s->cols[i].name, 32, "%s", name);
      s->cols[i].c = c;
      if (i == s->ncol) s->ncol++;
    } else if (!strcmp(n->name, "font") && !m) {
      int i = font_find(s, name);
      if (i < 0 && s->nfont < F_MAX) {
        i = s->nfont++;
        snprintf(s->fonts[i], 32, "%s", name);
      }
      if (i >= 0) snprintf(files[i], 96, "%s", xml_get(n, "file", ""));
    } else if (!strcmp(n->name, "skin")) {
      int i = 0;
      while (i < s->nskin && strcmp(s->skins[i].name, name)) i++;
      if (i == COUNT(s->skins)) {
        wrong(s, n, n->line, "there can be %d skins", COUNT(s->skins));
        continue;
      }
      snprintf(s->skins[i].name, 32, "%s", name);
      s->skins[i].node = n;
      if (i == s->nskin) s->nskin++;
    } else
      wrong(
          s, n, n->line,
          "a theme holds <color>, %s<skin>, <shadow>, <zoom> and <camera>, not <%s>",
          m ? "" : "<font>, ", n->name);
  }
}
static const XmlNode *load_widgets(Set *s, const Mod *m) {
  XmlDoc *wi = read(s, m, "widgets.xml", "widgets");
  for (const XmlNode *n = wi ? wi->root->child : NULL; n; n = n->next) {
    if (!strcmp(n->name, "script")) continue;
    if (strcmp(n->name, "template")) {
      wrong(s, n, n->line,
            "widgets.xml holds <template> and <script>, not <%s>", n->name);
      continue;
    }
    Tpl *t = tpl_find(s, xml_get(n, "name", ""));
    if (!t && s->ntpl == COUNT(s->tpls)) {
      wrong(s, n, n->line, "there can be %d templates", COUNT(s->tpls));
      continue;
    }
    if (!t) t = &s->tpls[s->ntpl++];
    *t = (Tpl){.root = n->child};
    snprintf(t->name, sizeof t->name, "%s", xml_get(n, "name", ""));
    if (!n->child || n->child->next || xml_attr(n->child, "each"))
      wrong(s, n, n->line,
            "a template holds exactly one element, without each");
    for (const char *p = xml_get(n, "params", ""); *p;) {
      size_t l = strcspn(p, " ");
      if (l && t->nparam < COUNT(t->params))
        snprintf(t->params[t->nparam++], 24, "%.*s", (int)l, p);
      p += l + (p[l] == ' ');
    }
  }
  return wi ? wi->root->child : NULL;
}
static void load_screen(
    Set *s, const Mod *m,
    const char *file) { /* file: "x.xml" of the folder screens */
  char f[96], id[48];
  snprintf(f, sizeof f, "screens/%s", file);
  snprintf(id, sizeof id, "%.*s", (int)strcspn(file, "."), file);
  int i = 0;
  while (i < s->nscreen && strcmp(s->screens[i].id, id)) i++;
  if (i == COUNT(s->screens)) return;
  XmlDoc *d = read(s, m, f, "screen");
  if (!d) return;
  link(s, d->root);
  s->screens[i] = (Screen){.root = d->root, .extra = m != NULL};
  snprintf(s->screens[i].id, sizeof id, "%s", id);
  if (i == s->nscreen) s->nscreen++;
}
/* achievements.xml. Only from the folder ui: what a package changes must not
 * decide what the player has achieved. */
static void load_awards(Set *s) {
  push_env(s);
  lua_newtable(L0);
  inherit(-2);
  lua_pushvalue(L0, -1);
  s->award_env = luaL_ref(L0, LUA_REGISTRYINDEX);
  XmlDoc *d = read(s, NULL, "achievements.xml", "achievements");
  for (XmlNode *n = d ? d->root->child : NULL; n; n = n->next) {
    if (!strcmp(n->name, "script")) {
      run_script(s, n);
      continue;
    }
    if (strcmp(n->name, "achievement")) {
      wrong(s, n, n->line,
            "achievements.xml holds <script> and <achievement>, not <%s>",
            n->name);
      continue;
    }
    static const char *const needs[] = {"id",    "name", "text",
                                        "grade", "icon", "if"};
    bool whole = true;
    for (int i = 0; i < COUNT(needs); i++)
      if (!*xml_get(n, needs[i], "")) {
        wrong(s, n, n->line, "<achievement> needs %s", needs[i]);
        whole = false;
      }
    if (!whole) continue;
    const char *id = xml_get(n, "id", ""), *grade = xml_get(n, "grade", "");
    char f[96];
    if (id[strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789-")] ||
        strlen(id) > 31)
      wrong(s, n, n->line,
            "id=\"%s\": only small letters, digits and -, at most 31", id);
    for (int i = 0; i < s->naward; i++)
      if (!strcmp(xml_get(s->awards[i], "id", ""), id))
        wrong(s, n, n->line, "there are two achievements with the id %s", id);
    if (strcmp(grade, "bronze") && strcmp(grade, "silver") &&
        strcmp(grade, "gold"))
      wrong(s, n, n->line, "grade is bronze, silver or gold");
    snprintf(f, sizeof f, "achievements/%s.svg", xml_get(n, "icon", ""));
    if (!gui_there(f)) wrong(s, n, n->line, "there is no picture %s", f);
    if (s->naward == COUNT(s->awards)) {
      wrong(s, n, n->line, "there can be %d achievements", COUNT(s->awards));
      break;
    }
    n->cond = xml_attr(n, "if");
    compile_attr(s, n, n->cond, LUA_CONDITION);
    s->awards[s->naward++] = n;
  }
  lua_pop(L0, 2);
}
static Set *load_all(void) {
  Set *s = calloc(1, sizeof *s);
  gui_push_host(L0);
  lua_newtable(L0);
  inherit(-2);
  s->env = luaL_ref(L0, LUA_REGISTRYINDEX);
  lua_pop(L0, 1);
  static const char *const roles[] = {"body", "semi", "bold"};
  for (int i = 0; i < COUNT(roles); i++)
    snprintf(s->fonts[s->nfont++], 32, "%s", roles[i]);
  char files[F_MAX][96] = {0};
  const int nm = mods_used();
  const XmlNode *wi[MODS + 1]; /* 0: the folder ui, then the packages */
#define EACH(i) for (int i = 0; i <= nm; i++)
#define FROM(i) ((i) ? mods_use((i) - 1) : NULL)
  EACH(i) load_theme(s, FROM(i), files);
  EACH(i) wi[i] = load_widgets(s, FROM(i));
  EACH(i) load_texts(s, FROM(nm - i));
  for (int i = 0; i < s->nskin; i++)
    for (XmlNode *c = s->skins[i].node->child; c; c = c->next) link(s, c);
  for (int i = 0; i < s->ntpl; i++)
    if (s->tpls[i].root) link(s, (XmlNode *)s->tpls[i].root);
  push_env(s);
  EACH(i)
  for (const XmlNode *n = wi[i]; n; n = n->next)
    if (!strcmp(n->name, "script")) run_script(s, n);
  lua_pop(L0, 1);
  /* the scripts of packages may have used up their time, and that is not the
   * fault of this one */
  if (!s->errors) {
    script_budget();
    load_awards(s);
  }
  int nf = 0;
  char **l = SDL_GlobDirectory(gui_path("screens"), "*.xml", 0, &nf);
  for (int i = 0; i < nf; i++) load_screen(s, NULL, l[i]);
  SDL_free(l);
  if (!nf && !s->errors++)
    problem("there are no screens in the folder screens");
  for (int i = 0; i < nm; i++) {
    char at[96];
    const size_t n =
        (size_t)snprintf(at, sizeof at, "mod:%s/ui/screens/", mods_use(i)->id);
    for (int k = 0; k < vfs_count(); k++)
      if (!strncmp(vfs_name(k), at, n))
        load_screen(s, mods_use(i), vfs_name(k) + n);
  }
  for (int i = 0; i < s->nfont && !s->errors; i++)
    if (!ui_font(i, gui_path(files[i]))) {
      char m[200];
      snprintf(m, sizeof m, "font %s: %s cannot be read", s->fonts[i],
               files[i][0] ? files[i] : "no file given");
      if (!s->errors++) problem(m);
    }
  if (s->errors) {
    set_free(s);
    return NULL;
  }
  parse_color(s, "red", &C_RED);
  parse_color(s, "green", &C_GREEN);
  parse_color(s, "cream", &C_CREAM);
  ui_fonts_changed();
  ui_images_changed();
  last_error[0] = 0;
  return s;
}
/* A package whose interface files have a mistake is switched off, and the
 * others are tried again. */
bool gui_init(const char *dir) {
  snprintf(ui_dir, sizeof ui_dir, "%s", dir);
  host_init();
  while (!(set = load_all())) {
    const Mod *m = mods_blame(last_error);
    if (!m) return false;
    script_budget();
    mods_fail(m, last_error + strlen(m->id) + 2);
  }
  return true;
}
static const Screen *screen_find(const char *id) {
  for (int i = 0; set && i < set->nscreen; i++)
    if (!strcmp(set->screens[i].id, id)) return &set->screens[i];
  return NULL;
}
bool gui_has(const char *id) { return screen_find(id) != NULL; }
/* movie="MainMenu Map*": names of .sdf files, * at the end stands for anything.
 * The longest fit wins. */
const char *gui_for_movie(const char *m) {
  const char *best = NULL;
  size_t len = 0;
  for (int i = 0; set && i < set->nscreen; i++)
    for (const char *p = xml_get(set->screens[i].root, "movie", ""); *p;) {
      size_t l = strcspn(p, " ");
      bool star = l && p[l - 1] == '*';
      size_t k = star ? l - 1 : l;
      /* a package comes before the game */
      if (l && !SDL_strncasecmp(p, m, k) && (star || strlen(m) == k) &&
          (!best || k + !star > len ||
           (k + !star == len && set->screens[i].extra))) {
        best = set->screens[i].id;
        len = k + !star;
      }
      p += l + (p[l] == ' ');
    }
  return best;
}

/* ---- views and boxes ---- */

typedef struct {
  float v;
  bool on, pct;
} Len;
enum { H_CLICK, H_LEFT, H_RIGHT, H_DRAG, H_COUNT };
typedef struct {
  XmlAttr *a;
  int scope;
} Handler;
typedef struct {
  Elem kind;
  int child, next, last, parent;
  bool layer; /* layer: background of its parent, takes no room */
  Len x, y, right, bottom, w, h, minw, minh, maxw, maxh;
  bool fit, wrap, shadow, disabled, autofocus, to_end, has_to, down, pivoted,
      kept;
  s8 align, valign;
  float pad[4], gapx, gapy, grow, px, py, keep[4];
  int columns;
  Col color, to, bar, track;
  float thick, size, opacity;
  int font, reveal;
  const char *text, *skin, *id, *actor, *clip;
  char point;
  bool inside;
  Tex tex;
  float turn;
  int item;
  Handler on[H_COUNT];
  float X, Y, W, H, memo_w, memo_h, tw;
} Box;
struct View {
  char id[48];
  const XmlNode *root;
  int state, scopes, strs;
  int nscope, nstr;
  Box *b;
  int nb, cap;
  int nitem, sel, depth;
  bool picked;
  float t, scroll, scroll_to;
  bool scrolled, has_scroll;
  float scroll_max;
};
static View *views[8];

static void push_scope(const View *v, int i) {
  if (!i) {
    lua_rawgeti(L0, LUA_REGISTRYINDEX, v->state);
    return;
  }
  lua_rawgeti(L0, LUA_REGISTRYINDEX, v->scopes);
  lua_rawgeti(L0, -1, i * 2);
  lua_remove(L0, -2);
}
/* A new table for loop or template variables. Reads fall through to `parent`,
 * new names are written to the screen. */
static int scope_new(View *v, int parent) {
  int i = ++v->nscope;
  lua_rawgeti(L0, LUA_REGISTRYINDEX, v->scopes);
  lua_newtable(L0);
  lua_rawgeti(L0, -2,
              parent * 2 + 1); /* all scopes with the same parent share a
                                  metatable; that of the screen itself lasts */
  if (lua_isnil(L0, -1)) {
    lua_pop(L0, 1);
    lua_newtable(L0);
    push_scope(v, parent);
    lua_setfield(L0, -2, "__index");
    push_scope(v, 0);
    lua_setfield(L0, -2, "__newindex");
    lua_pushvalue(L0, -1);
    lua_rawseti(L0, -4, parent * 2 + 1);
  }
  lua_setmetatable(L0, -2);
  lua_rawseti(L0, -2, i * 2);
  lua_pushnil(L0);
  lua_rawseti(L0, -2, i * 2 + 1);
  lua_pop(L0, 1);
  return i;
}
/* Sets a variable of a scope to the value on top of the stack, which is
 * removed. */
static void scope_set(const View *v, int i, const char *k) {
  push_scope(v, i);
  lua_pushstring(L0, k);
  lua_pushvalue(L0, -3);
  lua_rawset(L0, -3);
  lua_pop(L0, 2);
}

static void lua_problem(void) {
  const char *m = lua_tostring(L0, -1);
  problem(m ? m : "error in Lua");
  G.errors++;
  lua_pop(L0, 1);
}
/* Runs the Lua of an attribute. A value that fails is reported once and then
 * counts as missing. */
static bool run(const View *v, XmlAttr *a, int scope, int results) {
  if (a->broken || a->ref < 0) return false;
  lua_rawgeti(L0, LUA_REGISTRYINDEX, a->ref);
  push_scope(v, scope);
  lua_setfenv(L0, -2);
  if (!lua_pcall(L0, 0, results, 0)) return true;
  lua_problem();
  a->broken = results > 0 || a->id == A_TICK;
  return false;
}
static void push_value(const View *v, XmlAttr *a, int scope) {
  if (a->ref >= 0) {
    if (!run(v, a, scope, 1)) lua_pushnil(L0);
    return;
  }
  if (a->known == K_NUMBER)
    lua_pushnumber(L0, a->as.num);
  else
    lua_pushstring(L0, a->value);
}
static bool truth(int i) {
  return lua_isnumber(L0, i) ? lua_tonumber(L0, i) != 0
         : lua_isstring(L0, i)
             ? strcmp(lua_tostring(L0, i), "false") && *lua_tostring(L0, i)
             : lua_toboolean(L0, i);
}

/* s is never NULL. num: f is the number that it means */
typedef struct {
  bool nil, yes, num, pct;
  float f;
  const char *s;
} Val;
static Val value(View *v, XmlAttr *a, int scope) {
  if (a->ref < 0) {
    const bool num = a->known && a->known != K_COLOR;
    return (Val){
        .yes = *a->value && strcmp(a->value, "false") && strcmp(a->value, "0"),
        .num = num,
        .pct = a->known == K_PERCENT,
        .f = num ? (float)a->as.num : 0,
        .s = a->value};
  }
  if (!run(v, a, scope, 1)) return (Val){.nil = true, .s = ""};
  if (lua_type(L0, -1) == LUA_TNUMBER && plain(a->id)) {
    Val n = {.num = true, .f = (float)lua_tonumber(L0, -1), .s = ""};
    n.yes = n.f != 0;
    lua_pop(L0, 1);
    return n;
  }
  Val r = {.nil = lua_isnil(L0, -1) ||
                  (lua_isboolean(L0, -1) && !lua_toboolean(L0, -1)),
           .yes = truth(-1),
           .s = ""};
  /* keeps the text alive until the next build */
  if (lua_isstring(L0, -1)) {
    r.s = lua_tostring(L0, -1);
    lua_rawgeti(L0, LUA_REGISTRYINDEX, v->strs);
    lua_pushvalue(L0, -2);
    lua_rawseti(L0, -2, ++v->nstr);
    lua_pop(L0, 1);
  }
  lua_pop(L0, 1);
  return r;
}
static const char *worded(View *v, const char *s) {
  char *n = gui_reword(s);
  if (!n) return s;
  lua_rawgeti(L0, LUA_REGISTRYINDEX, v->strs);
  lua_pushstring(L0, n);
  free(n);
  s = lua_tostring(L0, -1);
  lua_rawseti(L0, -2, ++v->nstr);
  lua_pop(L0, 1);
  return s;
}
static float number_of(Val a) { return a.num ? a.f : strtof(a.s, NULL); }
static Len len_of(Val a) {
  if (a.num) return (Len){a.f, true, a.pct};
  char *e;
  float f = strtof(a.s, &e);
  return a.nil || e == a.s ? (Len){0} : (Len){f, true, *e == '%'};
}
static int numbers(const char *s, float *o, int max) {
  int n = 0;
  char *e;
  while (n < max) {
    float f = strtof(s, &e);
    if (e == s) break;
    o[n++] = f;
    s = e;
  }
  return n;
}
/* top right bottom left, as in CSS */
static void four(const char *s, float *o) {
  int n = numbers(s, o, 4);
  if (n == 1)
    o[1] = o[2] = o[3] = o[0];
  else if (n == 2) {
    o[2] = o[0];
    o[3] = o[1];
  }
}
static Col color_of(const View *v, const XmlNode *n, XmlAttr *a, Val x) {
  Col c;
  if (a->known == K_COLOR) {
    memcpy(&c, a->as.rgba, sizeof c);
    return c;
  }
  if (!parse_color(set, x.s, &c) && !a->broken) {
    char m[200];
    snprintf(m, sizeof m, "%s:%d: there is no color \"%s\"", n->file, a->line,
             x.s);
    problem(m);
    G.errors++;
    a->broken = a->ref >= 0;
  }
  (void)v;
  return c;
}

/* What a template's user wrote on it is laid over the template's own element,
 * the outermost user last. */
typedef struct Over {
  const XmlNode *n;
  int scope;
  const Tpl *tpl;
  const struct Over *up;
} Over;
typedef struct Slot {
  const XmlNode *n;
  int scope;
  const struct Slot *up;
} Slot;

static void apply(View *v, Box *b, const XmlNode *n, int scope) {
  for (int i = 0; i < n->nattr; i++) {
    XmlAttr *a = &n->attr[i];
    if (a->id == A_IF || a->id == A_EACH || a->id == A_PARAM) continue;
    Handler h = {a, scope};
    Val x = {0};
    switch (a->id) {
      case A_CLICK:
        b->on[H_CLICK] = h;
        continue;
      case A_LEFT:
        b->on[H_LEFT] = h;
        continue;
      case A_RIGHTKEY:
        b->on[H_RIGHT] = h;
        continue;
      case A_DRAG:
        b->on[H_DRAG] = h;
        continue;
      case A_BACK:
      case A_OPEN:
      case A_TYPE:
      case A_TYPING:
      case A_TICK:
      case A_MOVIE:
      case A_READY:
      case A_READYMUSIC:
        continue;
      default:
        break;
    }
    x = value(v, a, scope);
    float f = plain(a->id) ? number_of(x) : 0;
    switch (a->id) {
      case A_X:
        b->x = len_of(x);
        break;
      case A_Y:
        b->y = len_of(x);
        break;
      case A_RIGHT:
        b->right = len_of(x);
        break;
      case A_BOTTOM:
        b->bottom = len_of(x);
        break;
      case A_WIDTH:
        b->fit = !strcmp(x.s, "fit");
        b->w = len_of(x);
        break;
      case A_HEIGHT:
        b->h = len_of(x);
        break;
      case A_MINW:
        b->minw = len_of(x);
        break;
      case A_MINH:
        b->minh = len_of(x);
        break;
      case A_MAXW:
        b->maxw = len_of(x);
        break;
      case A_MAXH:
        b->maxh = len_of(x);
        break;
      case A_ALIGN:
        b->align = !strcmp(x.s, "center") ? 1 : !strcmp(x.s, "right") ? 2 : 0;
        break;
      case A_VALIGN:
        b->valign = !strcmp(x.s, "middle") ? 1 : !strcmp(x.s, "bottom") ? 2 : 0;
        break;
      case A_PADDING:
        four(x.s, b->pad);
        break;
      case A_GAP: {
        float g[2];
        int k = numbers(x.s, g, 2);
        if (k) {
          b->gapy = g[0];
          b->gapx = g[k - 1];
        }
        break;
      }
      case A_COLUMNS:
        b->columns = clampi((int)f, 1, 20);
        break;
      case A_GROW:
        b->grow = f;
        break;
      case A_PIVOT: {
        float p[2] = {0, 0};
        b->pivoted = numbers(x.s, p, 2) > 0;
        b->px = p[0];
        b->py = p[1];
        break;
      }
      case A_KEEP:
        four(x.s, b->keep);
        b->kept = !x.nil;
        break;
      case A_COLOR:
      case A_FROM:
        if (!x.nil) b->color = color_of(v, n, a, x);
        break;
      case A_TO:
        if (!x.nil) {
          b->to = color_of(v, n, a, x);
          b->has_to = true;
        }
        break;
      case A_BAR:
        if (!x.nil) b->bar = color_of(v, n, a, x);
        break;
      case A_TRACK:
        if (!x.nil) b->track = color_of(v, n, a, x);
        break;
      case A_DIRECTION:
        b->down = !strcmp(x.s, "down");
        break;
      case A_THICKNESS:
        b->thick = f;
        break;
      case A_SIZE:
        b->size = f;
        break;
      case A_SHADOW:
        b->shadow = x.yes;
        break;
      case A_WRAP:
        b->wrap = x.yes;
        break;
      case A_FONT: {
        int k = font_find(set, x.s);
        b->font = k < 0 ? 0 : k;
        break;
      }
      case A_TEXT:
        b->text = worded(v, x.s);
        break;
      case A_REVEAL:
        b->reveal = x.nil ? -1 : (int)fmaxf(0, f);
        break;
      case A_SRC:
        b->tex = !*x.s ? (Tex){0, 0, 0} : ui_image(x.s);
        break;
      case A_SCALE:
        b->inside = !strcmp(x.s, "inside");
        break;
      case A_SKIN:
        b->skin = *x.s ? x.s : NULL;
        break;
      case A_OPACITY:
        b->opacity = clampf(f, 0, 1);
        break;
      case A_POINT:
        b->point = *x.s;
        break;
      case A_ACTOR:
        b->actor = x.s;
        break;
      case A_CLIP:
        b->clip = x.s;
        break;
      case A_TURN:
        b->turn = f;
        break;
      case A_LEVELS:
        b->text = x.s;
        break;
      case A_START:
        b->to_end = !strcmp(x.s, "end");
        break;
      case A_ID:
        b->id = x.s;
        break;
      case A_DISABLED:
        b->disabled = x.yes;
        break;
      case A_AUTOFOCUS:
        b->autofocus = x.yes;
        break;
      default:
        break;
    }
  }
}
static void apply_over(View *v, Box *b, const Over *o) {
  if (!o) return;
  apply(v, b, o->n, o->scope);
  apply_over(v, b, o->up);
}

static bool condition(const View *v, const XmlNode *n, int scope);
static void build_all(View *v, const XmlNode *n, int scope, const Slot *slot,
                      int parent, bool layer);
static void build_one(View *v, const XmlNode *n, int scope, const Slot *slot,
                      const Over *over, int parent, bool layer);
static void build(View *v, const XmlNode *n, int scope, const Slot *slot,
                  const Over *over, int parent, bool layer) {
  if (++v->depth > 200) {
    if (!strstr(last_error, "itself")) {
      char m[160];
      snprintf(m, sizeof m, "%s:%d: <%s> contains itself", n->file, n->line,
               n->name);
      problem(m);
      G.errors++;
    }
    v->depth--;
    return;
  }
  build_one(v, n, scope, slot, over, parent, layer);
  v->depth--;
}
static void build_one(View *v, const XmlNode *n, int scope, const Slot *slot,
                      const Over *over, int parent, bool layer) {
  if (n->tag >= E_TEMPLATE) {
    const Tpl *t = &set->tpls[n->tag - E_TEMPLATE];
    int s = scope_new(v, 0);
    for (int i = 0; i < t->nparam; i++) {
      XmlAttr *a = xml_attr(n, t->params[i]);
      int as = scope;
      for (const Over *o = over; o; o = o->up) {
        XmlAttr *q = tpl_param(o->tpl, t->params[i]) < 0
                         ? xml_attr(o->n, t->params[i])
                         : NULL;
        if (q) {
          a = q;
          as = o->scope;
        }
      }
      if (a)
        push_value(v, a, as);
      else
        lua_pushnil(L0);
      /* so that a missing parameter does not find a variable of the same name
       */
      if (lua_isnil(L0, -1)) {
        lua_pop(L0, 1);
        lua_pushboolean(L0, 0);
      }
      scope_set(v, s, t->params[i]);
    }
    if (!condition(v, t->root, s)) return;
    Over o = {n, scope, t, over};
    Slot sl = {n, scope, slot};
    build(v, t->root, s, &sl, &o, parent, layer);
    return;
  }
  if (n->tag == E_SLOT) {
    if (slot)
      build_all(v, slot->n->child, slot->scope, slot->up, parent, layer);
    return;
  }
  if (n->tag == E_GROUP) {
    build_all(v, n->child, scope, slot, parent, layer);
    return;
  }
  if (n->tag >= E_BOXES && n->tag != E_SCREEN) return;
  if (v->nb == v->cap) {
    if (v->cap > 20000) return;
    v->cap = v->cap ? v->cap * 2 : 128;
    v->b = realloc(v->b, (size_t)v->cap * sizeof *v->b);
  }
  int id = v->nb++;
  Box *b = &v->b[id];
  *b = (Box){.kind = n->tag == E_SCREEN ? E_BOX : (Elem)n->tag,
             .child = -1,
             .next = -1,
             .last = -1,
             .parent = parent,
             .item = -1,
             .reveal = -1,
             .opacity = 1,
             .size = 32,
             .thick = 2,
             .columns = 1,
             .text = "",
             .actor = "",
             .clip = "Stand",
             .color = {1, 1, 1, 1},
             .point = 'd',
             .memo_w = -1,
             .tw = -1};
  if (parent >= 0) {
    Box *p = &v->b[parent];
    if (p->last < 0)
      p->child = id;
    else
      v->b[p->last].next = id;
    p->last = id;
  }
  if (n->tag == E_ITEM) {
    b->item = v->nitem++;
    host_bool("focused", b->item == v->sel);
  }
  apply(v, b, n, scope);
  apply_over(v, b, over);
  Elem pk = parent >= 0 ? v->b[parent].kind : E_BOX;
  b->layer =
      layer || ((b->kind == E_FILL || b->kind == E_FRAME) && !b->h.on &&
                !b->grow && (pk == E_COLUMN || pk == E_ROW || pk == E_GRID));
  if (b->kind == E_SCROLL) v->has_scroll = true;
  if (b->skin) {
    const XmlNode *k = skin_find(set, b->skin);
    if (k)
      build_all(v, k->child, 0, NULL, id, true);
    else {
      char m[160];
      snprintf(m, sizeof m, "%s:%d: there is no skin \"%s\"", n->file, n->line,
               b->skin);
      if (strcmp(m, last_error)) {
        problem(m);
        G.errors++;
      }
    }
  }
  build_all(v, n->child, scope, slot, id, false);
  if (n->tag == E_ITEM) host_bool("focused", false);
}
static bool holds(const View *v, XmlAttr *a, int scope) {
  if (!a) return true;
  if (!run(v, a, scope, 1)) return false;
  bool r = truth(-1);
  lua_pop(L0, 1);
  return r;
}
static bool condition(const View *v, const XmlNode *n, int scope) {
  return holds(v, n->cond, scope);
}
static void build_all(View *v, const XmlNode *n, int scope, const Slot *slot,
                      int parent, bool layer) {
  for (; n; n = n->next) {
    XmlAttr *e = n->each;
    if (!e) {
      if (condition(v, n, scope)) build(v, n, scope, slot, NULL, parent, layer);
      continue;
    }
    if (!run(v, e, scope, 1)) continue;
    /* each="x in list", each="i, x in list", each="i in 5" */
    char a[32] = "", b[32] = "";
    SDL_sscanf(e->value, " %31[^ ,] , %31s", a, b);
    luaL_checkstack(L0, 40, "ui");
    bool list = lua_istable(L0, -1);
    int count = list ? (int)lua_objlen(L0, -1) : (int)lua_tonumber(L0, -1);
    for (int i = 1; i <= count && i <= 2000; i++) {
      int s = scope_new(v, scope);
      if (list)
        lua_rawgeti(L0, -1, i);
      else
        lua_pushnumber(L0, i);
      scope_set(v, s, *b ? b : a);
      if (*b) {
        lua_pushnumber(L0, i);
        scope_set(v, s, a);
      }
      if (condition(v, n, s)) build(v, n, s, slot, NULL, parent, layer);
    }
    lua_pop(L0, 1);
  }
}

/* ---- layout ---- */

static float of(Len l, float total) {
  return !l.on ? 0 : l.pct ? total * l.v / 100 : l.v;
}
static float limit(float x, Len lo, Len hi, float total) {
  if (hi.on) x = fminf(x, of(hi, total));
  if (lo.on) x = fmaxf(x, of(lo, total));
  return x;
}
static float text_w(Box *b) {
  if (b->tw < 0) b->tw = text_width(b->font, b->size, b->text) * ui_unit();
  return b->tw;
}
#undef EACH
#define EACH(c, b) for (int c = (b)->child; c >= 0; c = v->b[c].next)

static float width_of(View *v, Box *b, float room);
static float natural_w(View *v, Box *b, float room) {
  float p = b->pad[1] + b->pad[3], w = 0;
  int n = 0;
  if (b->kind == E_TEXT) return b->wrap ? room : text_w(b);
  if (b->kind == E_IMAGE)
    return b->h.on && b->tex.h && !b->inside
               ? b->h.v * (float)b->tex.w / (float)b->tex.h
               : room;
  EACH(i, b) {
    Box *c = &v->b[i];
    if (c->layer || c->w.pct || (c->x.on && c->right.on)) continue;
    float cw = of(c->x, 0) +
               (c->kind == E_FILL || c->kind == E_FRAME || c->kind == E_ZONE
                    ? of(c->w, 0)
                : c->w.on ? c->w.v
                          : natural_w(v, c, room - p)) +
               of(c->right, 0);
    cw = limit(cw, c->minw, c->maxw, room);
    if (b->kind == E_ROW) {
      w += cw;
      n++;
    } else
      w = fmaxf(w, cw);
  }
  return p + w + (n > 1 ? b->gapx * (float)(n - 1) : 0);
}
static float width_of(View *v, Box *b, float room) {
  bool grows = false;
  if (b->kind == E_ROW) EACH(i, b) grows |= v->b[i].grow > 0;
  float w = b->w.on ? of(b->w, room)
            : b->fit || (((b->kind == E_TEXT && !b->wrap) ||
                          (b->kind == E_ROW && !grows)) &&
                         !(b->x.on && b->right.on))
                ? natural_w(v, b, room)
                : room - of(b->x, room) - of(b->right, room);
  return fmaxf(0, limit(w, b->minw, b->maxw, room));
}
static float height_of(
    View *v, Box *b, float w,
    float room); /* room < 0: the parent's height is not known yet */
static float natural_h(View *v, Box *b, float w) {
  if (b->memo_w == w) return b->memo_h;
  float iw = w - b->pad[1] - b->pad[3], h = 0;
  int n = 0;
  if (b->kind == E_TEXT)
    h = b->wrap ? text_block(b->font, b->size, 0, 0, iw / ui_unit(), b->text,
                             b->color, 0, true) *
                      ui_unit()
                : b->size * 1.22f;
  else if (b->kind == E_IMAGE)
    h = b->tex.w ? w * (float)b->tex.h / (float)b->tex.w : 0;
  else if (b->kind == E_GRID) {
    float cw = (iw - b->gapx * (float)(b->columns - 1)) / (float)b->columns,
          row = 0;
    int k = 0;
    EACH(i, b) {
      Box *c = &v->b[i];
      if (c->layer) continue;
      if (k && k % b->columns == 0) {
        h += row + b->gapy;
        row = 0;
      }
      row = fmaxf(row, height_of(v, c, width_of(v, c, cw), -1));
      k++;
    }
    h += row;
  } else
    EACH(i, b) {
      Box *c = &v->b[i];
      if (c->layer || c->h.pct ||
          (b->kind != E_COLUMN && b->kind != E_SCROLL &&
           (c->bottom.on || c->valign == 2)))
        continue;
      float ch = of(c->y, 0) + height_of(v, c, width_of(v, c, iw), -1);
      if (b->kind == E_COLUMN || b->kind == E_SCROLL) {
        h += ch;
        n++;
      } else
        h = fmaxf(h, ch);
    }
  b->memo_w = w;
  return b->memo_h =
             h + b->pad[0] + b->pad[2] + (n > 1 ? b->gapy * (float)(n - 1) : 0);
}
static float height_of(View *v, Box *b, float w, float room) {
  bool fills = b->kind == E_FILL || b->kind == E_FRAME || b->kind == E_ZONE ||
               b->kind == E_SCROLL || b->kind == E_ACTOR ||
               b->kind == E_GRAPH || b->inside;
  float r = fmaxf(room, 0);
  float h = b->h.on ? of(b->h, r)
            : room >= 0 && (fills || (b->y.on && b->bottom.on))
                ? room - of(b->y, room) - of(b->bottom, room)
            : fills ? 0
                    : natural_h(v, b, w);
  return fmaxf(0, limit(h, b->minh, b->maxh, r));
}
static float along(float start, float room, float size, Len a, Len z,
                   s8 align) { /* position on one axis */
  float l = of(a, room), r = of(z, room);
  if (align == 1) return start + l + (room - l - r - size) / 2;
  return start + (align == 2 || (z.on && !a.on) ? room - r - size : l);
}
static void place(View *v, int id, float X, float Y, float W, float H) {
  Box *b = &v->b[id];
  b->X = X;
  b->Y = Y;
  b->W = W;
  b->H = H;
  float ix = X + b->pad[3], iy = Y + b->pad[0], iw = W - b->pad[1] - b->pad[3],
        ih = H - b->pad[0] - b->pad[2];
  bool row = b->kind == E_ROW, col = b->kind == E_COLUMN || b->kind == E_SCROLL;
  float used = 0, share = 0;
  int n = 0, k = 0;
  if (row || col) {
    EACH(i, b) {
      Box *c = &v->b[i];
      if (c->layer) continue;
      n++;
      share += c->grow;
      used += row ? of(c->x, 0) + (c->grow ? 0 : width_of(v, c, iw))
                  : of(c->y, 0) +
                        (c->grow ? 0 : height_of(v, c, width_of(v, c, iw), -1));
    }
    if (n) used += (row ? b->gapx : b->gapy) * (float)(n - 1);
  }
  if (b->kind == E_SCROLL) {
    v->scroll_max = fmaxf(0, used + b->pad[0] + b->pad[2] - H);
    if (!v->scrolled) {
      v->scrolled = true;
      v->scroll = v->scroll_to = b->to_end ? v->scroll_max : 0;
    }
    v->scroll_to = clampf(v->scroll_to, 0, v->scroll_max);
    iy -= v->scroll;
    share = 0;
  }
  float left = share > 0 ? fmaxf(0, (row ? iw : ih) - used) / share : 0,
        cur = row ? ix : iy, line = iy, tall = 0,
        cw = (iw - b->gapx * (float)(b->columns - 1)) / (float)b->columns;
  EACH(i, b) {
    Box *c = &v->b[i];
    float w, h, x, y;
    if (c->layer) {
      w = width_of(v, c, W);
      h = height_of(v, c, w, H);
      x = along(X, W, w, c->x, c->right, c->align);
      y = along(Y, H, h, c->y, c->bottom, c->valign);
    } else if (row) {
      w = c->grow ? c->grow * left : width_of(v, c, iw);
      h = height_of(v, c, w, ih);
      x = cur + of(c->x, 0);
      y = along(iy, ih, h, c->y, c->bottom, c->valign);
      cur = x + w + b->gapx;
    } else if (col) {
      w = width_of(v, c, iw);
      h = c->grow ? c->grow * left : height_of(v, c, w, -1);
      x = along(ix, iw, w, c->x, c->right, c->align);
      y = cur + of(c->y, 0);
      cur = y + h + b->gapy;
    } else if (b->kind == E_GRID) {
      if (k && k % b->columns == 0) {
        line += tall + b->gapy;
        tall = 0;
      }
      w = width_of(v, c, cw);
      h = height_of(v, c, w, -1);
      x = ix + (cw + b->gapx) * (float)(k % b->columns) + of(c->x, 0);
      y = line + of(c->y, 0);
      tall = fmaxf(tall, h);
      k++;
    } else {
      w = width_of(v, c, iw);
      h = height_of(v, c, w, ih);
      x = along(ix, iw, w, c->x, c->right, c->align);
      y = along(iy, ih, h, c->y, c->bottom, c->valign);
    }
    if (c->pivoted) {
      x -= c->px * w;
      y -= c->py * h;
    }
    if (c->kept) {
      x = clampf(x, X + c->keep[3],
                 fmaxf(X + c->keep[3], X + W - w - c->keep[1]));
      y = clampf(y, Y + c->keep[0],
                 fmaxf(Y + c->keep[0], Y + H - h - c->keep[2]));
    }
    place(v, i, x, y, w, h);
    b = &v->b[id];
  }
}

/* From here on, sizes are those of this screen. Its files read W, H and
 * pointer, so this comes before anything of it runs. */
float gui_high(const View *v) {
  return ui_fit(v ? strtof(xml_get(v->root, "min-height", "1080"), NULL) : 0);
}
static void enter(const View *v) {
  const float h = gui_high(v), u = ui_unit();
  host_num("W", (float)ui_w * u);
  host_num("H", h);
  host_num("PIXELS", (float)ui_h / h);
  gui_push_host(L0);
  lua_getfield(L0, -1, "pointer");
  if (lua_istable(L0, -1)) {
    lua_pushnumber(L0, In.mx * u);
    lua_setfield(L0, -2, "x");
    lua_pushnumber(L0, In.my * u);
    lua_setfield(L0, -2, "y");
  }
  lua_pop(L0, 2);
}
/* Turns the elements into placed boxes. The focus can move to another item once
 * it is known which items there are. */
static void prepare(View *v) {
  luaL_checkstack(L0, 40, "ui");
  enter(v);
  for (int pass = 0; pass < 2; pass++) {
    v->nb = v->nitem = v->nscope = v->nstr = 0;
    v->has_scroll = false;
    host_num("time", v->t);
    host_num("focus", v->sel + 1);
    host_bool("focused", false);
    build(v, v->root, 0, NULL, NULL, -1, false);
    int sel = v->sel;
    if (!v->picked) {
      v->picked = true;
      for (int i = 0; i < v->nb; i++)
        if (v->b[i].item >= 0 && v->b[i].autofocus) sel = v->b[i].item;
    }
    sel = clampi(sel, 0, v->nitem ? v->nitem - 1 : 0);
    if (sel == v->sel) break;
    v->sel = sel;
  }
  if (v->nb)
    place(v, 0, 0, 0, (float)ui_w * ui_unit(), (float)ui_h * ui_unit());
}

/* ---- drawing ---- */

static Col faded(Col c, float a) {
  c.a *= a;
  return c;
}
static void draw(View *v, int id, float alpha) {
  Box *b = &v->b[id];
  float x0 = S(b->X), y0 = S(b->Y), x1 = S(b->X + b->W), y1 = S(b->Y + b->H);
  alpha *= b->opacity;
  if (alpha <= 0) return;
  Col c = faded(b->color, alpha), to = b->has_to ? faded(b->to, alpha) : c;
  switch (b->kind) {
    case E_FILL:
      if (b->W > 0 && b->H > 0) {
        x1 = fmaxf(x1, x0 + 1);
        y1 = fmaxf(y1, y0 + 1);
        if (b->down)
          gfx_quad4(x0, y0, x1, y1, c, c, to, to);
        else
          gfx_quad4(x0, y0, x1, y1, c, to, to, c);
      }
      break; /* never thinner than a pixel */
    case E_FRAME: {
      float t = fmaxf(1, S(b->thick));
      gfx_quad(x0, y0, x1, y0 + t, c);
      gfx_quad(x0, y1 - t, x1, y1, c);
      gfx_quad(x0, y0 + t, x0 + t, y1 - t, c);
      gfx_quad(x1 - t, y0 + t, x1, y1 - t, c);
      break;
    }
    case E_TEXT:
      if (b->wrap)
        text_block(b->font, b->size, x0, y0, x1 - x0, b->text, c, b->reveal,
                   false);
      else {
        if (b->shadow) {
          float o = fmaxf(1, S(2));
          text_draw(b->font, b->size, x0 + o, y0 + o, b->text,
                    (Col){0, 0, 0, 0.75f * c.a}, b->reveal);
        }
        text_draw(b->font, b->size, x0, y0, b->text, c, b->reveal);
      }
      break;
    case E_IMAGE:
      if (!b->tex.id || x1 <= x0 || y1 <= y0) break;
      if (b->inside) { /* as large as it fits with its own proportions */
        float a =
            (float)b->tex.w / (float)b->tex.h * (y1 - y0) /
            (x1 - x0); /* above 1: the picture is wider than the element */
        if (a > 1) {
          float m = (y1 - y0) * (1 - 1 / a) / 2;
          y0 += m;
          y1 -= m;
        } else {
          float m = (x1 - x0) * (1 - a) / 2;
          x0 += m;
          x1 -= m;
        }
      }
      gfx_image(b->tex, x0, y0, x1, y1, c);
      break;
    case E_ACTOR:
      if (*b->actor) figure_draw(b->actor, b->clip, b->turn, x0, y0, x1, y1);
      break;
    case E_GRAPH: { /* bars side by side. Each letter is one: a space is
                       nothing, and ~ is as high as the element. */
      const int n = (int)strlen(b->text);
      const float w = (x1 - x0) / (float)(n ? n : 1);
      for (int i = 0; i < n; i++) {
        const float k = (float)(b->text[i] - ' ') / ('~' - ' '),
                    x = x0 + w * (float)i, y = y1 - (y1 - y0) * k;
        if (k > 0)
          gfx_quad(x, y, x + w, y1,
                   (Col){mixf(c.r, to.r, k), mixf(c.g, to.g, k),
                         mixf(c.b, to.b, k), mixf(c.a, to.a, k)});
      }
      break;
    }
    case E_TRIANGLE: {
      float mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
      if (b->point == 'l')
        gfx_tri2(x1, y0, x1, y1, x0, my, c);
      else if (b->point == 'r')
        gfx_tri2(x0, y0, x1, my, x0, y1, c);
      else if (b->point == 'u')
        gfx_tri2(x0, y1, mx, y0, x1, y1, c);
      else
        gfx_tri2(x0, y0, x1, y0, mx, y1, c);
      break;
    }
    default:
      break;
  }
  if (b->kind == E_SCROLL) gfx_scissor(x0 - S(4), y0, x1 + S(4), y1);
  EACH(i, b) {
    draw(v, i, alpha);
    b = &v->b[id];
  }
  if (b->kind == E_SCROLL) {
    gfx_scissor(0, 0, 0, 0);
    float m = v->scroll_max;
    if (m > 0) {
      float h = b->H * b->H / (b->H + m), y = b->Y + (b->H - h) * v->scroll / m,
            x = b->X + b->W + 14;
      gfx_quad(S(x), y0, S(x + 4), y1, faded(b->track, alpha));
      gfx_quad(S(x), S(y), S(x + 4), S(y + h), faded(b->bar, alpha));
    }
  }
}
void gui_draw(View *v, float dt) {
  v->t += dt;
  v->scroll += (v->scroll_to - v->scroll) * fminf(1, dt * 12);
  prepare(v);
  if (v->nb) draw(v, 0, 1);
  ui_fit(0);
}

/* ---- input ---- */

static int tab_get(const View *v) {
  push_scope(v, 0);
  lua_getfield(L0, -1, "tab");
  int t = (int)lua_tonumber(L0, -1);
  lua_pop(L0, 2);
  return t;
}
static void tab_set(const View *v, int t) {
  push_scope(v, 0);
  lua_pushnumber(L0, t);
  lua_setfield(L0, -2, "tab");
  lua_pop(L0, 1);
}
static int tab_count(View *v) {
  XmlAttr *a = xml_attr(v->root, "tabs");
  return a ? (int)number_of(value(v, a, 0)) : 0;
}
static void tab_changed(View *v) {
  v->sel = 0;
  v->scroll = v->scroll_to = 0;
}
static void fire(View *v, Handler h) {
  if (!h.a) return;
  int t = tab_get(v);
  run(v, h.a, h.scope, 0);
  if (tab_get(v) != t) tab_changed(v);
}
static bool root_handler(View *v, const char *name) {
  XmlAttr *a = xml_attr(v->root, name);
  if (a) fire(v, (Handler){a, 0});
  return a != NULL;
}

static bool visible_at(const View *v, int id, float y) {
  for (int p = v->b[id].parent; p >= 0; p = v->b[p].parent)
    if (v->b[p].kind == E_SCROLL &&
        (y < v->b[p].Y || y >= v->b[p].Y + v->b[p].H))
      return false;
  return true;
}
static int hit(const View *v, float x, float y) { /* the topmost item or zone */
  for (int i = v->nb - 1; i >= 0; i--) {
    const Box *b = &v->b[i];
    if ((b->kind == E_ITEM || b->kind == E_ZONE) && x >= b->X &&
        x < b->X + b->W && y >= b->Y && y < b->Y + b->H && visible_at(v, i, y))
      return i;
  }
  return -1;
}
static int item_box(const View *v, int item) {
  for (int i = 0; i < v->nb; i++)
    if (v->b[i].item == item) return i;
  return -1;
}
/* The next item in a direction: the nearest row (or column) first, then the
 * item in it that lies closest. Rows wrap round. */
static int neighbour(const View *v, int from, int dx, int dy) {
  const Box *f = &v->b[from];
  float fx = f->X + f->W / 2, fy = f->Y + f->H / 2;
  int best = -1, wrap = -1;
  float bd = 1e9f, wd = 1e9f;
  for (int i = 0; i < v->nb; i++) {
    const Box *b = &v->b[i];
    if (b->item < 0 || i == from) continue;
    float cx = b->X + b->W / 2 - fx, cy = b->Y + b->H / 2 - fy,
          a = dy ? cy * (float)dy : cx * (float)dx,
          s = dy ? fabsf(cx) : fabsf(cy),
          sz = (dy ? fminf(b->H, f->H) : fminf(b->W, f->W)) / 2;
    if (dx && s > fmaxf(b->H, f->H) / 2)
      continue; /* left and right stay in the row */
    if (a > sz) {
      float d = a * 50 + s;
      if (d < bd) {
        bd = d;
        best = i;
      }
    } else if (a < -sz && dy) {
      float d = a * 50 + s;
      if (d < wd) {
        wd = d;
        wrap = i;
      }
    }
  }
  return best >= 0 ? best : wrap;
}
static void reveal_item(View *v,
                        int id) { /* scrolls until the item can be seen */
  for (int p = v->b[id].parent; p >= 0; p = v->b[p].parent)
    if (v->b[p].kind == E_SCROLL) {
      const Box *s = &v->b[p], *b = &v->b[id];
      float y = b->Y + v->scroll - v->scroll_to;
      if (y < s->Y)
        v->scroll_to -= s->Y - y;
      else if (y + b->H > s->Y + s->H)
        v->scroll_to += y + b->H - s->Y - s->H;
    }
}
static void focus(View *v, int id) {
  v->sel = v->b[id].item;
  reveal_item(v, id);
}

bool gui_keys(View *v) {
  for (const XmlNode *n = v->root->child; n; n = n->next)
    if (n->tag == E_ON) {
      bool down = false;
      for (int i = 0; i < COUNT(KEYS); i++)
        if (!strcmp(KEYS[i].name, xml_get(n, "key", "")))
          down = *(const bool *)((const char *)&In + KEYS[i].off);
      XmlAttr *a = xml_attr(n, "do");
      if (down && a && condition(v, n, 0)) {
        fire(v, (Handler){a, 0});
        return true;
      }
    }
  return false;
}
bool gui_typing(const View *v) {
  return xml_attr(v->root, "on-type") &&
         holds(v, xml_attr(v->root, "typing"), 0);
}
void gui_tick(View *v) {
  enter(v);
  host_num("time", v->t);
  root_handler(v, "on-tick");
}
bool gui_input(View *v) {
  if (gui_keys(v)) return false;
  if (!In.text[0] && !In.nav_x && !In.nav_y && !In.nav_tab && !In.ok &&
      !In.click && !In.held && !In.mouse_moved && In.wheel == 0)
    return In.back; /* nobody asks where the elements are: no need to build them
                       a second time in this frame */
  prepare(v);
  float u = ui_unit(), mx = In.mx * u, my = In.my * u;
  int nx = In.nav_x, ny = In.nav_y, tabs = tab_count(v);
  if (In.text[0] && gui_typing(v)) {
    for (const char *t = In.text; *t; t++) {
      gui_push_host(L0);
      lua_pushlstring(L0, t, 1);
      lua_setfield(L0, -2, "char");
      lua_pop(L0, 1);
      root_handler(v, "on-type");
    }
    nx = ny = 0;
  }
  int h = In.mouse_moved || In.click || In.held ? hit(v, mx, my) : -1,
      owner = h;
  while (owner >= 0 && v->b[owner].item < 0) owner = v->b[owner].parent;
  if (owner >= 0 && (In.mouse_moved || In.click)) v->sel = v->b[owner].item;
  if (In.click && h >= 0 && v->b[h].on[H_CLICK].a) {
    if (owner < 0 || !v->b[owner].disabled) fire(v, v->b[h].on[H_CLICK]);
    return false;
  }
  if ((In.click || In.held) && h >= 0 && v->b[h].on[H_DRAG].a) {
    host_num("u", clampf((mx - v->b[h].X) / fmaxf(v->b[h].W, 1), 0, 1));
    fire(v, v->b[h].on[H_DRAG]);
    return false;
  }
  int cur = item_box(v, v->sel);
  const Box *it = cur >= 0 ? &v->b[cur] : NULL;
  if (v->has_scroll) {
    v->scroll_to -= In.wheel * 90;
    if (v->nitem < 2)
      v->scroll_to += (float)(ny * 60 + (tabs ? 0 : In.nav_tab * 400));
    v->scroll_to = clampf(v->scroll_to, 0, v->scroll_max);
  }
  if (tabs && In.nav_tab) {
    tab_set(v, (tab_get(v) - 1 + In.nav_tab + tabs) % tabs + 1);
    tab_changed(v);
    return false;
  }
  if (ny && it) {
    int k = neighbour(v, cur, 0, ny);
    if (k >= 0) focus(v, k);
  } else if (nx && it && it->on[nx < 0 ? H_LEFT : H_RIGHT].a) {
    if (!it->disabled) fire(v, it->on[nx < 0 ? H_LEFT : H_RIGHT]);
    return false;
  } else if (nx) {
    int k = it ? neighbour(v, cur, nx, 0) : -1;
    if (k >= 0)
      focus(v, k);
    else if (tabs) {
      tab_set(v, (tab_get(v) - 1 + nx + tabs) % tabs + 1);
      tab_changed(v);
      return false;
    }
  }
  if (In.ok && it) {
    cur = item_box(v, v->sel);
    it = &v->b[cur];
    if (!it->disabled) fire(v, it->on[H_CLICK]);
    return false;
  }
  return In.back;
}
bool gui_back(View *v) { return root_handler(v, "on-back"); }
int gui_selected(View *v, char *out, size_t cap) {
  out[0] = 0;
  prepare(v);
  int it = item_box(v, v->sel);
  size_t n = 0;
  if (it < 0) return -1;
  for (int i = it + 1; i < v->nb && n + 1 < cap; i++)
    if (v->b[i].kind == E_TEXT && v->b[i].text) {
      int p = i;
      while (p >= 0 && p != it) p = v->b[p].parent;
      if (p == it)
        n += (size_t)snprintf(out + n, cap - n, "%s%s", n ? "\n" : "",
                              v->b[i].text);
    }
  return v->sel;
}
/* The place that an element really takes: a line of text can be longer than its
 * box */
static void extent(Box *b, float *x0, float *y0, float *x1, float *y1) {
  *x0 = b->X;
  *y0 = b->Y;
  *x1 = b->X + (b->kind == E_TEXT && !b->wrap ? text_w(b) : b->W);
  *y1 = b->Y + b->H;
}
/* the letters, without the room above and below them */
static bool on_top(float a0, float a1, float sa, float b0, float b1, float sb) {
  return fminf(a1 - 0.2f * sa, b1 - 0.2f * sb) -
             fmaxf(a0 + 0.2f * sa, b0 + 0.2f * sb) >
         3;
}
static bool seen(const View *v, int id) {
  for (int p = id; p >= 0; p = v->b[p].parent)
    if (v->b[p].opacity <= 0.05f || (p != id && v->b[p].kind == E_SCROLL))
      return false;
  return true;
}
int gui_fits(View *v) {
  int bad = 0;
  prepare(v);
  const float W = (float)ui_w * ui_unit(), H = (float)ui_h * ui_unit();
  for (int i = 0; i < v->nb; i++) {
    Box *b = &v->b[i];
    if ((b->kind != E_TEXT && b->kind != E_ITEM && b->kind != E_IMAGE &&
         b->kind != E_ACTOR) ||
        !seen(v, i) || (b->kind == E_TEXT && !*b->text))
      continue;
    const char *what = b->kind == E_TEXT ? b->text : ELEMS[b->kind];
    float x0, y0, x1, y1;
    extent(b, &x0, &y0, &x1, &y1);
    if (x0 < -1 || y0 < -1 || x1 > W + 1 || y1 > H + 1 || x1 - x0 < 0 ||
        (b->kind != E_TEXT && (b->W < 4 || b->H < 4))) {
      wf_log(
          "fits: %s: \"%.50s\" is at %.0f %.0f to %.0f %.0f, the window has %.0f x %.0f",
          v->id, what, x0, y0, x1, y1, W, H);
      bad++;
    }
    if (b->kind != E_TEXT) continue;
    for (int p = b->parent; p >= 0; p = v->b[p].parent) {
      const Box *q = &v->b[p];
      if (q->fit || q->kind == E_ROW ||
          !(q->skin || q->kind == E_ITEM || q->kind == E_ZONE))
        continue;
      if (x0 < q->X - 1 || x1 > q->X + q->W + 1 || y1 > q->Y + q->H + 8) {
        wf_log(
            "fits: %s: \"%.50s\" (%.0f %.0f to %.0f %.0f) sticks out of its %s (%.0f %.0f to %.0f %.0f)",
            v->id, what, x0, y0, x1, y1, q->skin ? q->skin : ELEMS[q->kind],
            q->X, q->Y, q->X + q->W, q->Y + q->H);
        bad++;
      }
      break;
    }
    for (int k = 0; k < i; k++) {
      Box *o = &v->b[k];
      if (o->kind != E_TEXT || !*o->text || !seen(v, k)) continue;
      float a0, b0, a1, b1;
      extent(o, &a0, &b0, &a1, &b1);
      if (fminf(x1, a1) - fmaxf(x0, a0) > 3 &&
          on_top(y0, y1, b->size, b0, b1, o->size)) {
        wf_log("fits: %s: \"%.40s\" lies on \"%.40s\"", v->id, what, o->text);
        bad++;
      }
    }
  }
  return bad;
}
void gui_focus(View *v, const char *id) {
  for (int i = 0; i < v->nb; i++)
    if (v->b[i].item >= 0 && v->b[i].id && !strcmp(v->b[i].id, id)) {
      focus(v, i);
      return;
    }
}

/* ---- opening and closing ---- */

static void start(View *v,
                  const Screen *s) { /* fresh variables, then the script.
                                        on-open comes after it. */
  v->root = s->root;
  snprintf(v->id, sizeof v->id, "%s", s->id);
  lua_newtable(L0);
  v->scopes = luaL_ref(L0, LUA_REGISTRYINDEX);
  lua_newtable(L0);
  v->strs = luaL_ref(L0, LUA_REGISTRYINDEX);
  push_env(set);
  lua_newtable(L0);
  inherit(-2);
  lua_pushvalue(L0, -1);
  v->state = luaL_ref(L0, LUA_REGISTRYINDEX);
  enter(v);
  host_num("time", 0);
  host_num("focus", 1);
  if (xml_attr(s->root, "tabs")) {
    lua_pushnumber(L0, 1);
    lua_setfield(L0, -2, "tab");
  }
  int before = set->errors;
  for (const XmlNode *n = s->root->child; n; n = n->next)
    if (n->tag == E_SCRIPT) run_script(set, n);
  G.errors += set->errors - before;
  lua_pop(L0, 2);
}
static void stop(View *v) {
  luaL_unref(L0, LUA_REGISTRYINDEX, v->state);
  luaL_unref(L0, LUA_REGISTRYINDEX, v->scopes);
  luaL_unref(L0, LUA_REGISTRYINDEX, v->strs);
}
View *gui_open(const char *id) {
  const Screen *s = screen_find(id);
  int k = 0;
  while (k < COUNT(views) && views[k]) k++;
  if (!s || k == COUNT(views)) return NULL;
  View *v = views[k] = calloc(1, sizeof *v);
  start(v, s);
  root_handler(v, "on-open");
  return v;
}
/* Builds the screens with ready-in="place" once without showing them, and loads
   the songs they name in ready-music. Their pictures and letters are there
   then, and opening one does not stop the game. */
void gui_ready(const char *place) {
  const size_t l = strlen(place);
  int songs[4], nsong = 0;
  for (int i = 0; l && set && i < set->nscreen; i++)
    for (const char *p = xml_get(set->screens[i].root, "ready-in", ""); *p;) {
      const size_t k = strcspn(p, " ");
      const bool here = k == l && !SDL_strncasecmp(p, place, l);
      p += k + (p[k] == ' ');
      if (!here) continue;
      View v = {0};
      start(&v, &set->screens[i]);
      prepare(&v);
      for (int n = 0; n < v.nb; n++) {
        const Box *b = &v.b[n];
        if (b->kind != E_TEXT) continue;
        if (b->wrap)
          text_block(b->font, b->size, 0, 0, S(b->W), b->text, b->color, 0,
                     true);
        else
          text_width(b->font, b->size, b->text);
      }
      stop(&v);
      free(v.b);
      ui_fit(0);
      const char *song = xml_get(set->screens[i].root, "ready-music", "");
      if (*song && nsong < COUNT(songs)) songs[nsong++] = atoi(song);
      break;
    }
  music_ready(songs, nsong);
}
void gui_close(View *v) {
  if (!v) return;
  for (int i = 0; i < COUNT(views); i++)
    if (views[i] == v) views[i] = NULL;
  stop(v);
  free(v->b);
  free(v);
}
const char *gui_id(const View *v) { return v->id; }
const char *gui_backdrop(const View *v, const char *attr) {
  for (const XmlNode *n = v->root->child; n; n = n->next)
    if (n->tag == E_BACKDROP) return xml_get(n, attr, "");
  return NULL;
}
bool gui_reload(void) {
  Set *n = load_all(), *old = set;
  if (!n) return false;
  set = n;
  for (int i = 0; i < COUNT(views); i++)
    if (views[i] &&
        !gui_has(views[i]->id)) { /* it is open, so its file has to stay */
      char m[160];
      snprintf(m, sizeof m, "screens/%s.xml is missing", views[i]->id);
      problem(m);
      set = old;
      set_free(n);
      return false;
    }
  for (int i = 0; i < COUNT(views); i++)
    if (views[i]) {
      stop(views[i]);
      views[i]->nb = 0;
      start(views[i], screen_find(views[i]->id));
      root_handler(views[i], "on-open");
    }
  set_free(old);
  return true;
}
void gui_eval(const char *s) {
  if (luaL_loadstring(L0, s)) {
    lua_problem();
    return;
  }
  push_env(set);
  lua_setfenv(L0, -2);
  if (lua_pcall(L0, 0, 0, 0)) lua_problem();
}
int gui_awards(void) { return set ? set->naward : 0; }
const XmlNode *gui_award(int i) { return set->awards[i]; }
static bool award_run(int results) {
  lua_rawgeti(L0, LUA_REGISTRYINDEX, set->award_env);
  lua_setfenv(L0, -2);
  if (!lua_pcall(L0, 0, results, 0)) return true;
  lua_problem();
  return false;
}
bool gui_award_due(int i) {
  XmlAttr *a = set->awards[i]->cond;
  if (a->broken || a->ref < 0) return false;
  lua_rawgeti(L0, LUA_REGISTRYINDEX, a->ref);
  /* said once */
  if (!award_run(1)) {
    a->broken = true;
    return false;
  }
  const bool due = lua_toboolean(L0, -1);
  lua_pop(L0, 1);
  return due;
}
void gui_award_call(const char *function) {
  if (!set) return;
  lua_rawgeti(L0, LUA_REGISTRYINDEX, set->award_env);
  lua_getfield(L0, -1, function);
  lua_remove(L0, -2);
  if (lua_isfunction(L0, -1))
    award_run(0);
  else
    lua_pop(L0, 1);
}
const char *gui_cheat_reply(const char *line) {
  static char b[256];
  if (!set) return NULL;
  push_env(set);
  lua_getfield(L0, -1, "cheat_reply");
  lua_remove(L0, -2);
  if (!lua_isfunction(L0, -1)) {
    lua_pop(L0, 1);
    return NULL;
  }
  lua_pushstring(L0, line);
  if (lua_pcall(L0, 1, 1, 0)) {
    lua_problem();
    return NULL;
  }
  snprintf(b, sizeof b, "%s", lua_isstring(L0, -1) ? lua_tostring(L0, -1) : "");
  lua_pop(L0, 1);
  return *b ? b : NULL;
}
void gui_quit(void) {
  for (int i = 0; i < COUNT(views); i++) gui_close(views[i]);
  if (set) set_free(set);
  set = NULL;
  host = LUA_NOREF;
}
