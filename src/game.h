/* The area runtime: actors, player physics, follow camera, taps, traps,
 * cutscenes and the script host. */
#ifndef GAME_H
#define GAME_H
#include "gfx.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

/* The original runs area logic at 15 Hz (every 4th vertical blank). This client
   runs it at 30 Hz and rescales every per-tick constant with TICK_R, see
   docs/engine-review.md. TICK_R = 1 is the original. */
#define TICK_HZ 30
#define TICK_DT (1.0 / TICK_HZ)
#define ORIG_HZ 15
#define TICK_R ((float)ORIG_HZ / TICK_HZ)

enum {
  MAX_ANIM = 24,
  MAX_CUT = 32,
  MAX_ACTOR = 48,
  MAX_TRAP = 64,
  MAX_TARGET = 256
};

typedef struct {
  char name[24];
  const Model *model;
  Scene scene;
  float len;
} Anim;

typedef enum {
  CUT_MOVE,
  CUT_FACE_NODE,
  CUT_FACE_ACTOR,
  CUT_LOOP,
  CUT_START,
  CUT_PLAY,
  CUT_PAUSE,
  CUT_SETNODE
} CutType;
typedef struct {
  CutType type;
  v3 target;
  char arg[48];
  float speed;
  int ticks;
  bool begun;
} Cut;

/* ax, ay: analogue, -1..1 */
typedef struct {
  bool up, down, left, right, run;
  float ax, ay;
} TankInput;

typedef struct {
  v3 vel;
  float yaw;
  m34 base;
  int anim; /* index chosen by the controller */
  bool grounded;
  float share, k; /* part of the speed carried over from the last tick; slowdown
                     per original tick */
} Tank;

typedef struct Actor {
  char name[48], type[48];
  Anim anims[MAX_ANIM];
  int nanim;
  int cur;
  double start;
  bool once;
  int old;
  double old_start;
  bool old_once;
  double fade_from; /* pose crossfade when the clip changes */
  m34 m, prev;
  float turn_vis, turn_vis_prev; /* turns still to be shown after the script
                                    snapped the heading */
  float rotate, walk, run, reverse, slowdown, height;
  float breadth; /* mean of width and depth when standing, for the shadow */
  float hull;    /* how far the box reaches that is in Kit's way and can be
                    clicked; 0: there is none */
  Tank tank;
  Cut cuts[MAX_CUT];
  int ncut;
} Actor;

typedef struct {
  char key[48];
  int node;
  m34 inv, m;
  v3 lo, hi;
  int usage;
  int last;
} Trap;
enum {
  USE_CONTINUOUS,
  USE_NONCONTINUOUS,
  USE_ONCE,
  USE_ACTIVATE,
  USE_ACTIVATEONCE
};

/* something with a tap handler */
typedef struct {
  char handler[80], label[64];
  int node;
  int actor;
  v3 pos;
} Target;

typedef enum {
  PH_OFF,
  PH_LOAD,
  PH_ONLOAD,
  PH_FADEIN,
  PH_POSTLOAD,
  PH_RUN,
  PH_FADEOUT,
  PH_EXIT
} Phase;

typedef enum {
  W_NONE,
  W_TICKS,
  W_CUT,
  W_DIALOG,
  W_KEY,
  W_SCREEN,
  W_FADE,
  W_FOREVER
} Wait;
/* result: what the function returned */
typedef struct {
  lua_State *L;
  int ref;
  bool active;
  Wait wait;
  int ticks;
  bool result;
  char what[96];
} Thread;

typedef struct {
  m34 m, prev;
  float yaw, pitch, dist, side;
  bool cut;
  v3 side_off;
  bool attached;
  int node;
  bool first_person; /* the view is that of Kit's eyes, because one of these
                        wants it, or the right mouse button: */
  bool switched,
      close; /* it was switched on; the closer look: a button is held to aim at
                things and zoom in, with any kind of controls */
  float zoom, zoom_prev;
  bool drawn; /* 0 to 1; the closer look has drawn the camera in, and it is not
                 back yet */
  float top;  /* how high the camera may rise here, in turns, because of the
                 ceiling */
  float room, speed, wait;  /* how far away it could be; units per second on its
                               way back out; seconds until it goes */
  float orbit, orbit_pitch; /* player's own look-around; with classic controls
                               it returns to 0 when Kit walks */
  float rest;  /* original ticks until the camera may follow again after the
                  player has turned it */
  bool settle; /* a script was in charge: turn behind Kit until the player moves
                  or looks around */
  bool eyes, back_out; /* mouselook: Kit's eyes were used in the last tick; the
                          camera is on its way out of them */
  bool live;
  float yaw_lag, pitch_lag, orbit_lag, dist_prev, drop, drop_prev;
  v3 side_prev; /* mouselook: what the last tick changed by itself, see cam_live
                 */
} FollowCam;

typedef struct {
  bool up, down, left, right, run, first_person, interact, back, menu, journal,
      inventory, map, log, advance, solve, closer; /* closer: is held */
  float ax, ay, look_x, look_y;
  float mx, my;
  bool click, held, rclick, mouse_moved;
  float wheel;
  float turn, tilt; /* mouselook, in turns: to the left, down */
  int nav_x, nav_y, nav_tab;
  bool ok;
  char text[64];
  bool pad; /* text: typed since the last tick, 8 is Backspace */
} Input;

typedef struct {
  /* time */
  double time;
  int tick;
  float alpha;
  double render_time;
  /* area */
  Phase phase;
  char area[48], entry[48];
  const Model *model;
  Scene scene;
  bool loaded;
  char next_area[48], next_entry[48];
  bool go;
  m34 saved_player;
  bool have_saved, fresh; /* fresh: read all files of the next place again */
  float proj[16];
  Col clear;
  float fade, fade_target, fade_step;
  Actor *actors[MAX_ACTOR];
  int nactor;
  Trap traps[MAX_TRAP];
  int ntrap;
  int trap_gen;
  Target targets[MAX_TARGET];
  int ntarget;
  int hover;
  bool hover_mouse,
      hover_pointed; /* the mouse is in use; it points at the target */
  bool batching;
  bool exit_flash;
  FollowCam cam;
  Cam view;
  bool paused, show_debug, show_traps, wire, god_noclip;
  int walk_ticks;
  char last_callback[96];
  int errors;
  int trace; /* for tests: prints this vertex of Kit in every frame */
  int trap_count, trap_last;
  char trap_key[48]; /* trap fired last, for the debug overlay and the automated
                        player */
} Game;
extern Game G;
extern Input In;
extern const char *pad_kind; /* "xbox", "playstation" or "nintendo": what the
                                buttons are called */
void input_used(void); /* presses last for one tick; what was used last and
                          where the mouse is stay */

/* script.c */
extern lua_State *L0;
extern Thread t_main, t_cb;
void script_init(void);
bool script_core(void); /* loads the scripts that every place needs */
bool script_boot(void); /* runs the engine's start-up chunk and OnStartup;
                           false: a package was in the way, begin again */
void script_quit(
    void); /* everything of Lua goes, for a new start with other packages */
extern u32 script_allocs; /* how often Lua has asked for memory so far */
void script_budget(void); /* once for each tick and each picture: what scripts
                             may do until the next one */
void script_area(const char *area);
void script_area_texts(
    const char *area); /* what belongs to a place, with the part of the mystery
                          that is being played */
bool script_dofile(lua_State *L, const char *path, bool must_exist);
void script_patches(
    const char *dir); /* reads patches.lua, before script_boot */
bool script_start(
    const char *table, const char *fn,
    const char *arg); /* starts t_cb; false if there is no such function */
bool script_has(const char *table, const char *fn);
void script_songs(void); /* tells the scripts the numbers of the songs again */
void script_eval(const char *code);
void script_wake(Wait w); /* resumes the threads that wait for this */
void script_tick(void);   /* counts down W_TICKS */
void script_kill(Thread *t);
double lv_num(const char *name);
bool lv_true(const char *name);
const char *lv_str(
    const char *name); /* "" if it is not a string; valid until the next call */
void lv_set_num(const char *name, double v);
void lv_set_str(const char *name, const char *v);
void lv_set_bool(const char *name, bool v);
const char *lua_global_str(const char *table, const char *key);
extern char screen_wanted[64]; /* set by Flash_DoFlashUI */

/* area.c */
void area_enter(void); /* MainGame.sdf: load LuaVar.AreaNext / EntryNext */
void area_go(const char *area, const char *entry);
void area_again(void);
void area_abort(
    void); /* drops a running callback, so that the area can be left */
bool area_idle(void);  /* the player has control and nothing is pending */
void area_leave(void); /* unload at once */
void area_tick(void);
void area_render(int w, int h, float alpha, float turn,
                 float tilt); /* turn, tilt: how far the mouse has moved since
                                 the last tick */
bool area_tap(v3 origin, v3 dir);
bool area_tap_name(
    const char *name); /* as if the node or actor had been tapped */
void area_pick(float mx, float my, int w, int h, v3 *o, v3 *d);
void area_targets(void);
bool area_fire_target(int i);
bool area_seen(int target, v3 eye, float max, v3 *at);
v3 area_eyes(const Actor *a);
float area_zoom(void); /* how many times larger things are now than usual */
int area_front(v3 at, v3 fwd);
void area_steer(float heading, float push);
void area_debug_draw(void);
bool figure_draw(
    const char *type, const char *clip, float turn, float x0, float y0,
    float x1,
    float y1); /* a character in a part of the window, facing the player; turn:
                  in turns, to her left. Between gfx_2d_begin and gfx_2d_end. */
void figures_sweep(float dt);
float area_heading(const m34 *m); /* in turns, 0 is +Y, counted to the left */
Actor *actor_find(const char *name);
Actor *actor_add(const char *type, const char *name, const m34 *m);
void actor_remove(const char *name);
int actor_anim(const Actor *a, const char *name);
void actor_play(Actor *a, int anim, bool once);
void actor_face(Actor *a, v3 p);
bool actor_in_node(const Actor *a, const char *node, bool *found);
void cut_push(Actor *a, Cut c); /* runs on the next tick */
bool cut_busy(void);
int area_node(const char *name);
void cam_attach(const char *node);
void cam_follow(const char *actor);

/* phys.c: the original player controller. ray() returns false if there is no
 * hit within max. */
typedef bool (*RayFn)(void *ud, v3 o, v3 d, float max, float *t, v3 *n);
typedef struct {
  float rotate, walk, run, reverse, k;
} TankParams;
typedef enum { TA_STAND, TA_WALK, TA_RUN, TA_REVERSE, TA_TURN } TankAnim;
void tank_init(Tank *t, const m34 *m);
TankAnim tank_tick(Tank *t, m34 *m, const TankParams *p, const TankInput *in,
                   float r, RayFn ray, void *ud);
void tank_turn(
    Tank *t, m34 *m,
    float turn); /* not in the original: for camera-relative steering */

/* lundump_wf.c: if set, it sees every text constant of a script that is loaded
 * (for --check) */
extern void (*lundump_text)(const char *s);

/* save.c */
int slot_save(const char *vars, int slot);
int slot_load(const char *vars, int slot);
void slot_erase(int slot);
enum { SLOT_NEW, SLOT_BEGUN, SLOT_SOLVED };
int slot_state(int slot);        /* for the mysteries of packages */
const char *slot_path(int slot); /* where the file is; the folder for -1 */
const char *save_mods_lost(
    void); /* packages that the loaded slot was played with and that are not in
              use now, "" if there are none */
bool save_write(const char *file, const char *text, size_t n);
char *save_read(const char *file,
                size_t *n); /* a file in the same folder; SDL_free */
#endif
