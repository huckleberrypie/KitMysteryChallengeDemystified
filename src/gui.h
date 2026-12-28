/* XML interface toolkit. A screen file is a tree of elements; every frame it is turned into boxes, laid out and
   drawn. Values in braces and on-... attributes are Lua. The format is described in ui/README.md. */
#ifndef GUI_H
#define GUI_H
#include "game.h"

typedef struct View View;                                  /* an open screen */

bool gui_init(const char *dir);                            /* reads theme.xml, widgets.xml and screens; false after logging what is wrong */
bool gui_reload(void);                                     /* reads the files again and refreshes open views; keeps the old ones if there is a mistake */
int gui_screen_count(void);
const char *gui_path(const char *file);                    /* a file in the ui folder */
u8 *gui_file(const char *file, size_t *n);                 /* the same file, or that of a package; SDL_free() */
bool gui_there(const char *file);
void gui_eval(const char *lua);                             /* runs a line with the names that the interface files see, for tests */
const char *gui_cheat_reply(const char *line);             /* what widgets.xml says to a line of the console, if it is a cheat code of another game; or NULL */
void gui_quit(void);                                       /* closes everything, for a new start */
void gui_problem(const char *msg);                         /* shows it over the picture for some seconds */
const char *gui_error(bool recent);                        /* the last problem; "" if there is none, or if it is older than 10 seconds */
bool gui_has(const char *id);
const char *gui_for_movie(const char *movie);              /* id of the screen whose movie="..." fits best, or NULL */

View *gui_open(const char *id);                            /* runs the screen's script and on-open; NULL if there is no such screen */
void gui_close(View *v);
void gui_ready(const char *place);                         /* gets the screens ready that can open in this place, while it loads: <screen ready-in="..."> */
const char *gui_id(const View *v);
const char *gui_backdrop(const View *v, const char *attr); /* attribute of the screen's <backdrop>, NULL if there is no <backdrop> */
void gui_draw(View *v, float dt);
float gui_high(const View *v);                             /* how many units the window is high for this screen, see ui_fit() */

/* One tick of input. Handlers only queue what they want (see screens.c), so the view stays valid during the call. */
void gui_tick(View *v);                                    /* runs on-tick */
bool gui_input(View *v);                                   /* true if the player wants to go back */
bool gui_keys(View *v);                                    /* only the <on key="..."> elements; true if one ran */
bool gui_back(View *v);                                    /* runs on-back; false if the screen has none */
void gui_focus(View *v, const char *item_id);
bool gui_typing(const View *v);                            /* the screen takes text */
int gui_selected(View *v, char *out, size_t cap);          /* number of the item that has the focus and its texts, one in each line; -1 if there is none */

int gui_fits(View *v);                                     /* for tests: logs the elements that stick out of the window, and texts that lie on each other or do not fit into what they stand in; returns how many */

void gui_push_host(lua_State *L);                          /* table whose fields every screen file can read */

/* achievements.xml, see achieve.c. Its Lua sees the names of widgets.xml. */
struct XmlNode; int gui_awards(void); const struct XmlNode *gui_award(int i); /* the <achievement> elements */
bool gui_award_due(int i);                                 /* the condition of one is true */
void gui_award_call(const char *function);                 /* a function of the script in that file, if it is there */

typedef struct { char src[96]; float size, strength; } Shadow; /* of theme.xml: under every character, size in widths of the character */
float gui_zoom(void);                                      /* <zoom> of theme.xml: how many times larger the closer look shows things */
float gui_near(void); float gui_ceiling(void);             /* <camera> of theme.xml: the near plane at most, or 0; room below a ceiling, or -1 */
float gui_out(void); float gui_wait(void);                 /* and how it moves back out: units per second, after so many seconds */
const Shadow *gui_shadow(void);                            /* NULL if there is no <shadow> */

/* texts.xml: new wording for lines and names of the original. Everything that the screens show goes through it. */
char *gui_reword(const char *s);                           /* a new text for free(), or NULL if nothing has to be replaced */
const char *gui_title(void);                               /* for the title bar of the window */
const char *gui_name(const char *node);                    /* what a thing is called on the screen, or NULL */
void gui_text_seen(const char *s);                         /* for --check: call it with every text of the scripts, */
int gui_text_report(void);                                 /* then this logs what does not fit and returns how much */
#endif
