#include "xml.h"
#include <stdarg.h>

typedef struct Block {
  struct Block *next;
  size_t used, cap;
} Block;
typedef struct {
  XmlDoc *d;
  const char *p;
  int line;
  char *err;
  size_t errlen;
  bool failed;
} Parser;

static void *grab(XmlDoc *d,
                  size_t n) { /* freed all at once with the document */
  n = (n + 15) & ~(size_t)15;
  Block *b = d->mem;
  if (!b || b->used + n > b->cap) {
    size_t cap = n > 16384 ? n : 16384;
    b = calloc(1, sizeof(Block) + 16 + cap);
    b->cap = cap;
    b->next = d->mem;
    d->mem = b;
  }
  void *r = (char *)b + ((sizeof(Block) + 15) & ~(size_t)15) + b->used;
  b->used += n;
  return r;
}
static void fail(Parser *s, const char *fmt, ...) {
  if (s->failed) return;
  s->failed = true;
  int n = snprintf(s->err, s->errlen, "%s:%d: ", s->d->file, s->line);
  va_list a;
  va_start(a, fmt);
  if (n > 0 && (size_t)n < s->errlen)
    vsnprintf(s->err + n, s->errlen - (size_t)n, fmt, a);
  va_end(a);
}
static bool space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}
static bool name_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
         c == ':' || (u8)c >= 0x80;
}
static void step(Parser *s, size_t n) {
  while (n-- && *s->p)
    if (*s->p++ == '\n') s->line++;
}
static void skip(Parser *s) {
  while (space(*s->p)) step(s, 1);
}
static bool eat(Parser *s, const char *t) {
  size_t n = strlen(t);
  if (strncmp(s->p, t, n)) return false;
  step(s, n);
  return true;
}
static void past(Parser *s, const char *end, const char *what) {
  const char *e = strstr(s->p, end);
  if (!e) {
    fail(s, "%s is not closed", what);
    return;
  }
  step(s, (size_t)(e - s->p) + strlen(end));
}
static char *name(Parser *s) {
  const char *b = s->p;
  while (name_char(*s->p)) s->p++;
  if (s->p == b) {
    fail(s, "a name is missing here");
    return "";
  }
  char *r = grab(s->d, (size_t)(s->p - b) + 1);
  memcpy(r, b, (size_t)(s->p - b));
  return r;
}
/* Copies [b, e) and resolves entities. A code point never needs more bytes than
 * its entity. */
static char *unescape(Parser *s, const char *b, const char *e) {
  char *r = grab(s->d, (size_t)(e - b) + 1), *o = r;
  static const struct {
    const char *n;
    char c;
  } ent[] = {{"&lt;", '<'},
             {"&gt;", '>'},
             {"&amp;", '&'},
             {"&quot;", '"'},
             {"&apos;", '\''}};
  while (b < e) {
    if (*b == '\r') {
      b++;
      continue;
    }
    if (*b != '&') {
      *o++ = *b++;
      continue;
    }
    bool hit = false;
    for (int i = 0; i < COUNT(ent) && !hit; i++) {
      size_t n = strlen(ent[i].n);
      if ((size_t)(e - b) >= n && !strncmp(b, ent[i].n, n)) {
        *o++ = ent[i].c;
        b += n;
        hit = true;
      }
    }
    if (hit) continue;
    char *end = NULL;
    unsigned long c = b[1] == '#' ? strtoul(b + (b[2] == 'x' ? 3 : 2), &end,
                                            b[2] == 'x' ? 16 : 10)
                                  : 0;
    if (!c || c > 0x10ffff || *end != ';') {
      fail(s, "write &amp; for a plain &");
      return r;
    }
    if (c < 0x80)
      *o++ = (char)c;
    else if (c < 0x800) {
      *o++ = (char)(0xc0 | c >> 6);
      *o++ = (char)(0x80 | (c & 63));
    } else if (c < 0x10000) {
      *o++ = (char)(0xe0 | c >> 12);
      *o++ = (char)(0x80 | (c >> 6 & 63));
      *o++ = (char)(0x80 | (c & 63));
    } else {
      *o++ = (char)(0xf0 | c >> 18);
      *o++ = (char)(0x80 | (c >> 12 & 63));
      *o++ = (char)(0x80 | (c >> 6 & 63));
      *o++ = (char)(0x80 | (c & 63));
    }
    b = end + 1;
  }
  *o = 0;
  return r;
}
static void add_text(Parser *s, XmlNode *n, const char *t, int line) {
  if (!t[strspn(t, " \t\r\n")]) return;
  if (!n->text) {
    n->text = (char *)t;
    n->text_line = line;
    return;
  }
  char *j = grab(s->d, strlen(n->text) + strlen(t) + 1);
  strcpy(j, n->text);
  strcat(j, t);
  n->text = j;
}

static XmlNode *element(Parser *s, XmlNode *parent,
                        int depth) { /* s->p is behind '<' */
  XmlNode *n = grab(s->d, sizeof *n);
  n->line = s->line;
  n->file = s->d->file;
  n->parent = parent;
  n->name = name(s);
  if (depth > 60) {
    fail(s, "too many elements inside each other");
    return n;
  }
  XmlAttr tmp[48];
  int k = 0;
  bool closed = false;
  while (!s->failed) {
    skip(s);
    if (eat(s, "/>")) {
      closed = true;
      break;
    }
    if (*s->p == '>' || !*s->p) break;
    if (k == COUNT(tmp)) {
      fail(s, "too many attributes");
      break;
    }
    XmlAttr *a = &tmp[k];
    *a = (XmlAttr){.line = s->line, .ref = -2};
    a->name = name(s);
    skip(s);
    if (!eat(s, "=")) {
      fail(s, "attribute %s needs a value: %s=\"...\"", a->name, a->name);
      break;
    }
    skip(s);
    char q = *s->p;
    if (q != '"' && q != '\'') {
      fail(s, "the value of %s needs quotes", a->name);
      break;
    }
    step(s, 1);
    a->line = s->line;
    const char *b = s->p, *e = strchr(b, q);
    if (!e) {
      fail(s, "the value of %s has no closing quote", a->name);
      break;
    }
    if (memchr(b, '<', (size_t)(e - b))) {
      fail(s,
           "%s: write &lt; for < inside a value (or turn the comparison round)",
           a->name);
      break;
    }
    a->value = unescape(s, b, e);
    step(s, (size_t)(e - b) + 1);
    for (int i = 0; i < k; i++)
      if (!strcmp(tmp[i].name, a->name)) fail(s, "%s is given twice", a->name);
    k++;
  }
  n->attr = grab(s->d, sizeof *n->attr * (size_t)(k + 1));
  memcpy(n->attr, tmp, sizeof *n->attr * (size_t)k);
  n->nattr = k; /* one spare for gui.c */
  if (s->failed || closed) return n;
  if (!eat(s, ">")) {
    fail(s, "<%s> is not closed", n->name);
    return n;
  }
  XmlNode **last = &n->child;
  while (!s->failed) {
    const char *b = s->p;
    int line = s->line;
    size_t l = strcspn(b, "<");
    step(s, l);
    if (l) add_text(s, n, unescape(s, b, b + l), line);
    if (!*s->p) {
      s->line = n->line;
      fail(s, "<%s> has no </%s>", n->name, n->name);
      break;
    }
    if (eat(s, "<!--")) {
      past(s, "-->", "a comment");
      continue;
    }
    if (eat(s, "<![CDATA[")) {
      b = s->p;
      line = s->line;
      past(s, "]]>", "CDATA");
      if (s->failed) break;
      l = (size_t)(s->p - b) - 3;
      char *t = grab(s->d, l + 1), *o = t;
      for (size_t i = 0; i < l; i++)
        if (b[i] != '\r') *o++ = b[i];
      add_text(s, n, t, line);
      continue;
    }
    if (eat(s, "</")) {
      char *e = name(s);
      skip(s);
      if (!s->failed && strcmp(e, n->name))
        fail(s, "</%s> closes <%s> of line %d", e, n->name, n->line);
      if (!eat(s, ">")) fail(s, "</%s> is not closed", n->name);
      break;
    }
    step(s, 1);
    *last = element(s, n, depth + 1);
    last = &(*last)->next;
  }
  return n;
}

XmlDoc *xml_parse(const char *file, const char *src, char *err, size_t errlen) {
  XmlDoc *d = calloc(1, sizeof *d);
  snprintf(d->file, sizeof d->file, "%s", file);
  Parser s = {d, src, 1, err, errlen, false};
  if (!strncmp(src, "\xef\xbb\xbf", 3)) s.p += 3;
  for (;;) {
    skip(&s);
    if (eat(&s, "<?"))
      past(&s, "?>", "<?xml");
    else if (eat(&s, "<!--"))
      past(&s, "-->", "a comment");
    else if (eat(&s, "<!"))
      past(&s, ">", "<!");
    else
      break;
    if (s.failed) break;
  }
  if (!s.failed) {
    if (eat(&s, "<"))
      d->root = element(&s, NULL, 0);
    else
      fail(&s, "there is no element in this file");
  }
  while (!s.failed) {
    skip(&s);
    if (eat(&s, "<!--"))
      past(&s, "-->", "a comment");
    else {
      if (*s.p) fail(&s, "only one outermost element is allowed");
      break;
    }
  }
  if (s.failed) {
    xml_free(d);
    return NULL;
  }
  return d;
}
void xml_free(XmlDoc *d) {
  if (!d) return;
  for (Block *b = d->mem, *n; b; b = n) {
    n = b->next;
    free(b);
  }
  free(d);
}
XmlAttr *xml_attr(const XmlNode *n, const char *name) {
  for (int i = 0; i < n->nattr; i++)
    if (!strcmp(n->attr[i].name, name)) return &n->attr[i];
  return NULL;
}
const char *xml_get(const XmlNode *n, const char *name, const char *otherwise) {
  XmlAttr *a = xml_attr(n, name);
  return a ? a->value : otherwise;
}
