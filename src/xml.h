/* A small XML reader: elements, attributes, text, comments, CDATA and entities,
 * with line numbers for messages. */
#ifndef XML_H
#define XML_H
#include "wf.h"

typedef struct XmlAttr {
  char *name, *value;
  int line;
  int id, ref;
  bool broken; /* for the reader's user (gui.c); ref starts as -2 */
  u8 known;
  /* the same: what the value means, so that it is read only once */
  union {
    double num;
    float rgba[4];
  } as;
} XmlAttr;

typedef struct XmlNode {
  char *name;
  XmlAttr *attr;
  int nattr;
  char *text;
  int text_line; /* all character data of the element, or NULL if there is only
                    white space */
  int line, tag;
  const char *file; /* tag: for the reader's user, like the next line */
  XmlAttr *cond, *each;
  struct XmlNode *child, *next, *parent;
} XmlNode;

typedef struct XmlDoc {
  XmlNode *root;
  char file[96];
  void *mem;
} XmlDoc;

/* Returns NULL and a message with file and line if the text is not well-formed.
 * src is not kept. */
XmlDoc *xml_parse(const char *file, const char *src, char *err, size_t errlen);
void xml_free(XmlDoc *d);
XmlAttr *xml_attr(const XmlNode *n, const char *name);
const char *xml_get(const XmlNode *n, const char *name, const char *otherwise);
#endif
