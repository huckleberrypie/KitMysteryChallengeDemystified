/* The native interface.

   ui/           XML files: what the screens look like and what their buttons do
   (see ui/README.md) gui.c         reads those files: elements, layout, focus,
   input. Knows nothing about the game. screens.c     answers every .sdf movie
   that main.lua asks for with a screen, keeps the layers over the running area,
   and gives the XML files their functions and data dialog.c      state of
   conversations, toasts and the area title backdrop.c    the 3D place behind
   the menus ui.c          text and pictures

   The screens honour the same LuaVar contract as the movies (StateNext,
   ExitFlash, ...), so the game's own state machine stays in charge. */
#ifndef UI_H
#define UI_H
#include "game.h"
#include "prof.h"

/* The mouse turns the view and only buttons use things; the mouse points at
 * things and clicks on them; the original's steering, where left and right turn
 * Kit. */
enum { MODERN_BUTTONS, MODERN_CLICKS, CLASSIC };
/* Full screen: a window without a frame that covers the desktop, or the game
 * alone has the screen and sets its resolution. */
enum { WINDOW, BORDERLESS, EXCLUSIVE };
typedef struct {
  int music, sound, text_speed;
  bool smooth_sound, smooth_tex, highlight, vsync, fps, hints;
  int fullscreen, window_w, window_h, screen_w,
      screen_h; /* WINDOW ...; size of the window; resolution of the exclusive
                   full screen, 0: that of the desktop */
  int given_w, given_h, own_w,
      own_h; /* --size is for one run: as long as the window has the given size,
                the settings keep the own one */
  int given_scale, own_scale;   /* the same for --ui-scale */
  int profiler, given_profiler; /* PROF_OFF ... of prof.h. Not in the options of
                                   the game: it is set in settings.txt or in the
                                   console. given: 1 + what --profiler wants */
  int antialias;                /* AA_OFF ... of gfx.h */
  int ui_scale; /* how large the interface is, in percent, from 100 */
  int controls, mouse_speed; /* MODERN_BUTTONS ...; 1 to 10 */
  bool nosave, in_memory;
  const char *save_dir; /* command line; in_memory: slots and options are lost
                           at the end */
  bool no_intro;        /* straight to the main menu */
  bool
      visiting; /* in Free Play, or started with --area: slots are left alone */
  bool anywhere; /* started with --area, or sent somewhere from the console:
                    Free Play offers every place */
  bool unsaved;  /* saving fails, and the player has chosen to play on */
} Options;
extern Options opt;
/* What the system has. The start code of a port says what is missing or
 * different, and the files in ui/ ask for it: system.window and so on. */
typedef struct {
  bool window;  /* a choice of windows, resolutions and anti-aliasing */
  bool mouse;   /* a mouse and a keyboard. Without them the prompts always show
                   the buttons of the controller. */
  bool corners; /* L2, R2, L3 and R3 are the corners of a rear touch pad */
  bool whole_window; /* the graphics chip draws the window in one go, so nobody
                        can tell how long it works on the scene and on the
                        interface */
  int keep; /* MB. Files are slow, and there is memory: the archive is read
               ahead, and places that were left stay in memory up to this
               (gfx_keep). 0: neither */
  bool (*usage)(Usage *u); /* for the profiler, if prof.c does not know how to
                              ask this system */
  bool (*achieved)(
      int number, const char *id,
      bool earlier); /* the system keeps achievements itself: this one, counted
                        from 0, is earned. Those from earlier come at every
                        start. True: it also shows them. */
} System;
extern System sys;
extern int ui_w, ui_h; /* drawable size in pixels */

/* main.c: what there is to choose from, sorted, and which of them is set; at
 * most max. The main loop does what opt says. */
int window_sizes(int kind, int (*sizes)[2], int max, int *now);

/* ui.c. All sizes are in units; S() converts to pixels. The window is UI_HIGH
   units high, or fewer if the player wants the interface larger (opt.ui_scale).
   ui_fit() sets that for what is drawn next and returns it: never fewer than
   least, which is as low as a screen can be, and never so few that the window
   has less than UI_LEAST_WIDE units from side to side. */
enum { UI_HIGH = 1080, UI_LEAST_WIDE = 1280 };
float ui_fit(float least);
float ui_unit(void); /* units of one pixel */
/* the scripts' <font=...> markup uses the first three */
enum { F_BODY, F_SEMI, F_BOLD, F_OTHER, F_MAX = 12 };
extern Col C_RED, C_GREEN,
    C_CREAM; /* used by the markup and by C code; the theme sets them */
float S(float v);
bool ui_font(int slot, const char *file); /* loads a TrueType file */
void ui_fonts_changed(void);              /* forgets all rendered letters */
/* x, y in pixels: top left. reveal < 0 shows everything, otherwise that many
 * characters. */
void text_draw(int font, float size, float x, float y, const char *s, Col c,
               int reveal);
void text_shadow(int font, float size, float x, float y, const char *s, Col c);
float text_width(int font, float size, const char *s);
/* Word-wrapped text with the scripts' <font=...> markup. Returns the height. */
float text_block(int font, float size, float x, float y, float w, const char *s,
                 Col c, int reveal, bool measure);
int text_length(const char *s); /* characters without the markup */
Tex ui_image(const char *src);  /* "menus/Trunk.tbf#4",
                                   "AdvancedSprites/chickencoop.bin#Egg": art of
                                   the original; "logo.png", "logo.svg#200"
                                   (pixels high): a file in the ui folder */
u32 ui_symbol(const char *src); /* a letter that is shown as this SVG picture,
                                   in any text; 0 if there are too many */
u8 *svg_pixels(char *text, int h, int *w,
               bool *all); /* svg.c: RGBA, or NULL; free(). all: false if a
                              filter was left out */
void ui_images_changed(void);
void ui_images_sweep(void); /* once after each frame */

/* dialog.c */
void dialog_say(const char *s);
void dialog_note(const char *s);
void dialog_clear(void);
bool dialog_active(void);
void dialog_tick(void);
const char *dialog_text(
    void); /* what is being said or noted, "" if nothing is */
void dialog_capture(char *out,
                    size_t cap); /* notes go into out until called with NULL */
int dialog_log_count(void);
const char *dialog_log_line(int i);
void toast(const char *s);
void toast_item(const char *item, int n);
void area_title(const char *area);
void dialog_animate(float dt);     /* once per frame */
void dialog_publish(lua_State *L); /* writes the fields dialog, toasts and title
                                      of the table on top of the stack */

/* backdrop.c */
void backdrop_capture(
    void); /* takes over the area's scene, so that menus keep showing it */
void backdrop_place(const char *model, const char *camera, const char *hide,
                    v3 eye, v3 at); /* does nothing if it is there already */
void backdrop_shot(v3 eye, v3 at, bool cut); /* where the camera glides to */
void backdrop_blur(
    float to, bool cut); /* in units of 1/1080 of the window height, 0: sharp */
void backdrop_draw(int w, int h, float dt);
void backdrop_drop(void); /* the game goes on, so nobody sees it any more */

/* screens.c */
void screens_init(const char *ui_dir);
bool screens_reload(void);
void settings_load(void);
void settings_save(void); /* the options, in settings.txt; writes only if
                             something is different */
void screen_open(const char *movie);
void screen_tick(void);
void screen_draw(float dt);
bool screen_in_game(void);
const char *screen_name(void);
const char *memory_text(void); /* what models, textures and scripts need now */
bool screen_mouselook(
    void); /* the mouse belongs to the view now, there is no pointer */
bool screen_typing(void); /* letters are text now, not directions */
int screen_selected(char *out,
                    size_t cap); /* what has the focus, see gui_selected */
int screen_fits(void); /* for tests: logs what sticks out of the window or lies
                          on something else, and counts it */
void screen_show(const char *id); /* opens a screen as a layer, for tests */
void screen_goto(
    const char *area, const char *entry,
    const char *mystery); /* "1" to "6", or the id of a package with a mystery;
                             NULL: the same as now */
void ui_boot_area(const char *area, const char *entry, const char *mystery,
                  const char *player);
const char *screen_layer(
    void); /* the id of the screen that lies over the movie, or "" */
int area_count(void);
const char *area_at(int i);
int area_by_name(
    const char *name); /* the places of the game in the spelling of its scripts,
                          then those of the packages; -1 */
void screens_quit(void);            /* ends the running game, for a new start */
void screen_lost(const char *area); /* a place could not be loaded */
extern bool ui_quit, ui_restart;    /* restart: other packages were chosen */
extern bool ui_keyboard; /* a screen wants the keyboard of the system again */
#endif
