/* Kit: Mystery Challenge, native client. Window, input, timing and the test
   driver. Logic runs at 30 Hz; every displayed frame interpolates between the
   last two ticks. */
#include "ui.h"
#include "gui.h"
#include "play.h"
#include "console.h"
#include "mods.h"
#include "sound.h"
#include "achieve.h"
#include "launcher.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

static SDL_Window *win;
static SDL_Gamepad *pads[8], *pad;
const char *pad_kind =
    "xbox"; /* every connected controller works; pad is the one used last */
static const char *a_data, *a_ui, *a_mods, *a_mod[16];
static int a_nmod;
static bool a_nomods;
static const char *a_area, *a_entry, *a_player, *a_auto;
static const char *a_mystery = "1";
static int a_seed = 1, a_controls = -1, a_w, a_h, a_scale, a_keep = -1;
static bool a_hidden, a_fast, a_check, a_menu, a_intro, a_dev;

/* ---- command line ---- */

static const char USAGE[] =
    "kit-mystery [options]\n"
    "  --data PATH      the game files: FileSystem.pak, or a folder with it or with the files from it (default: gamedata beside the program)\n"
    "  --area NAME      start in an area; also a path to a .dss file inside or outside the game files\n"
    "  --entry NODE     node to start at\n"
    "  --mystery N      1 to 6, which case's scripts to use; or the id of a package with a mystery, which begins at its own place then\n"
    "  --player ACTOR   Kit, KitOveralls, KitSchool, ...\n"
    "  --menu           start at the main menu, without the logos and the title\n"
    "  --size WxH       window size\n"
    "  --ui-scale N     size of the interface in percent, from 100\n"
    "  --profiler WHERE where the time of a frame goes, and more: screen, file (profile.csv beside the settings) or both; see docs/profiling.md\n"
    "  --dev            a console window beside the game, with the log and for commands\n"
    "  --devtilde       the tilde key (left of 1) opens a console in the game\n"
    "                   with either of them, F3 shows debug information, F4 the boxes of things, and F5 reads the interface and the packages again\n"
    "  --saves DIR      keep the save slots and the options in this folder\n"
    "  --auto \"...\"     scripted input for tests, see README.md; begins in the attic, with --menu at the main menu, with --intro at the logos\n"
    "  --play FILE      the automated player goes through this list of steps, see tests/play\n"
    "  --seed N         with --play: other luck\n"
    "  --controls KIND  with --play and --auto: buttons, clicks or classic\n"
    "  --hidden         no visible window          --fast   do not wait for real time\n"
    "  --quiet          no log; if something goes wrong, the last lines of it\n"
    "  --cpu-skins      the processor moves people and animals, not the graphics chip: slower, for comparisons\n"
    "  --keep MB        keep places that were left, as long as models and textures need no more than this, and read the archive ahead; 0: neither\n"
    "  --ui DIR         the interface files (default: ui beside the program)\n"
    "  --mod PATH       use this package too, a folder or a zip file; can be given several times\n"
    "  --no-mods        use no package\n"
    "  --mods DIR       the folder with the packages (default: mods beside the program)\n"
    "  --check          load every model, script and interface file, then quit; with --mod also look for mistakes in the packages\n";

static void args(int c, char **v) {
  for (int i = 1; i < c; i++) {
    const char *a = v[i], *n = i + 1 < c ? v[i + 1] : NULL;
#define ARG(s) (!strcmp(a, s) && n && ++i)
    if (ARG("--data"))
      a_data = n;
    else if (ARG("--ui"))
      a_ui = n;
    else if (ARG("--area"))
      a_area = n;
    else if (ARG("--entry"))
      a_entry = n;
    else if (ARG("--player"))
      a_player = n;
    else if (ARG("--mystery"))
      a_mystery = n;
    else if (ARG("--size"))
      SDL_sscanf(n, "%dx%d", &a_w, &a_h);
    else if (ARG("--ui-scale"))
      a_scale = SDL_atoi(n);
    else if (ARG("--keep"))
      a_keep = clampi(SDL_atoi(n), 0, 4096);
    else if (ARG("--profiler"))
      opt.given_profiler = 1 + (!strcmp(n, "screen") ? PROF_SCREEN
                                : !strcmp(n, "file") ? PROF_FILE
                                : !strcmp(n, "both") ? PROF_BOTH
                                                     : PROF_OFF);
    else if (ARG("--auto"))
      a_auto = n;
    else if (ARG("--play"))
      play_load(n);
    else if (ARG("--saves"))
      opt.save_dir = n;
    else if (ARG("--mods"))
      a_mods = n;
    else if (ARG("--mod")) {
      if (a_nmod < COUNT(a_mod)) a_mod[a_nmod++] = n;
    } else if (ARG("--seed"))
      a_seed = SDL_atoi(n);
    else if (ARG("--controls"))
      a_controls = !strcmp(n, "buttons")   ? MODERN_BUTTONS
                   : !strcmp(n, "clicks")  ? MODERN_CLICKS
                   : !strcmp(n, "classic") ? CLASSIC
                                           : -1;
    else if (!strcmp(a, "--hidden"))
      a_hidden = true;
    else if (!strcmp(a, "--fast"))
      a_fast = true;
    else if (!strcmp(a, "--check"))
      a_check = true;
    else if (!strcmp(a, "--menu"))
      a_menu = true;
    else if (!strcmp(a, "--intro"))
      a_intro = true;
    else if (!strcmp(a, "--no-mods"))
      a_nomods = true;
    else if (!strcmp(a, "--dev"))
      a_dev = true;
    else if (!strcmp(a, "--devtilde"))
      console_allow();
    else if (!strcmp(a, "--quiet"))
      wf_quiet(true);
    else if (!strcmp(a, "--cpu-skins"))
      gfx_cpu_skins = true;
    else {
      console_terminal();
      fputs(USAGE, stdout);
      exit(strcmp(a, "--help") ? 2 : 0);
    }
  }
}
/* The program needs nothing but the two folders beside it: gamedata and ui. A
 * third one, mods, holds packages. */
static const char *beside(const char *name) {
  static char p[2][1024];
  static int k;
  k ^= 1;
  const char *base = SDL_GetBasePath();
  snprintf(p[k], sizeof p[k], "%s%s", base ? base : "", name);
  return p[k];
}
static void find_data(void) {
  const char *p = a_data ? a_data : beside("gamedata"), *wrong = vfs_init(p);
  if (!wrong) return;
  wf_fatal(
      "%s\n%s%s", p, wrong,
      a_data
          ? ""
          : "\n\nThe files of the game belong into the folder gamedata beside this program: either FileSystem.pak or the files from it. The program kit-extract puts them there from a ROM.");
}
static const char *find_ui(void) {
  const char *p = a_ui ? a_ui : beside("ui");
  char t[1040];
  SDL_PathInfo pi;
  snprintf(t, sizeof t, "%s/theme.xml", p);
  if (!SDL_GetPathInfo(t, &pi))
    wf_fatal("%s\nThe interface files are missing: theme.xml is not there.%s",
             p, a_ui ? "" : "\n\nThe folder ui belongs beside this program.");
  return p;
}
/* --area may name a file: "areas/attic/attic.dss", or a model of your own with
 * its textures next to it. */
static const char *area_name(const char *a) {
  static char n[48];
  const char *s = a;
  for (const char *p = a; *p; p++)
    if (*p == '/' || *p == '\\') s = p + 1;
  size_t l = strlen(s);
  bool file = l > 4 && !SDL_strcasecmp(s + l - 4, ".dss");
  snprintf(n, sizeof n, "%.*s", (int)(file ? l - 4 : l), s);
  if (file && !vfs_exists(a)) {
    char d[1024];
    snprintf(d, sizeof d, "%.*s", (int)(s - a), a);
    if (!d[0]) snprintf(d, sizeof d, "./");
    char m[96];
    snprintf(m, sizeof m, "areas/%s/", n);
    if (!vfs_mount(d, m)) wf_fatal("%s could not be read.", d);
  }
  const int k = area_by_name(n);
  if (k >= 0)
    snprintf(n, sizeof n, "%s", area_at(k)); /* the scripts' spelling */
  char f[128];
  snprintf(f, sizeof f, "areas/%s/%s.dss", n, n);
  if (!vfs_exists(f)) wf_fatal("There is no area \"%s\".", a);
  return n;
}

/* ---- the window ---- */

static double hz = 60; /* of the screen that shows the window */
static struct {
  int kind, w, h;
} shown;
static int full = BORDERLESS; /* what the window is now; the kind of full screen
                                 that was used last */
static void screen_rate(void) {
  const SDL_DisplayMode *m =
      SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win));
  hz = m && m->refresh_rate > 20 ? m->refresh_rate : 60;
}
static int add_size(int (*z)[2], int n, int max, int w, int h) {
  int i = 0;
  while (i < n && (z[i][0] < w || (z[i][0] == w && z[i][1] < h))) i++;
  if (n == max || (i < n && z[i][0] == w && z[i][1] == h)) return n;
  memmove(z + i + 1, z + i, sizeof *z * (size_t)(n - i));
  z[i][0] = w;
  z[i][1] = h;
  return n + 1;
}
int window_sizes(int kind, int (*z)[2], int max, int *now) {
  SDL_DisplayID d = SDL_GetDisplayForWindow(win);
  const SDL_DisplayMode *desk = SDL_GetDesktopDisplayMode(d);
  int n = 0, k = 0, w = desk ? desk->w : 1280, h = desk ? desk->h : 720;
  *now = 0;
  if (kind == WINDOW) {
    w = opt.window_w;
    h = opt.window_h;
  } else if (kind == EXCLUSIVE && opt.screen_w && opt.screen_h) {
    w = opt.screen_w;
    h = opt.screen_h;
  }
  n = add_size(z, n, max, w, h);
  if (kind == BORDERLESS) return n;
  SDL_Rect room;
  int top = 0;
  const bool limit = kind == WINDOW && SDL_GetDisplayUsableBounds(d, &room);
  if (limit) SDL_GetWindowBordersSize(win, &top, NULL, NULL, NULL);
  SDL_DisplayMode **m = SDL_GetFullscreenDisplayModes(d, &k);
  for (int i = 0; i < k; i++)
    if (m[i]->w >= 640 && m[i]->h >= 480 &&
        !(limit && (m[i]->w > room.w || m[i]->h > room.h - top)))
      n = add_size(z, n, max, m[i]->w, m[i]->h);
  SDL_free(m);
  for (int i = 0; i < n; i++)
    if (z[i][0] == w && z[i][1] == h) *now = i;
  return n;
}
/* Does what the options say. SDL gives the desktop its own resolution back when
 * the game ends or another window comes to the front. */
static void window_apply(void) {
  const int kind = opt.fullscreen,
            w = kind == EXCLUSIVE ? opt.screen_w
                : kind == WINDOW  ? opt.window_w
                                  : 0,
            h = kind == EXCLUSIVE ? opt.screen_h
                : kind == WINDOW  ? opt.window_h
                                  : 0;
  if (kind == shown.kind && w == shown.w && h == shown.h) return;
  const bool was = shown.kind != WINDOW;
  shown.kind = kind;
  shown.w = w;
  shown.h = h;
  SDL_DisplayID d = SDL_GetDisplayForWindow(win);
  if (kind == WINDOW) {
    if (was) {
      SDL_SetWindowFullscreen(win, false);
      SDL_SyncWindow(win);
    }
    int x, y;
    SDL_GetWindowSize(win, &x, &y);
    if (x != w || y != h) {
      SDL_RestoreWindow(win);
      SDL_SetWindowSize(win, w, h);
      SDL_SetWindowPosition(win, (int)SDL_WINDOWPOS_CENTERED_DISPLAY(d),
                            (int)SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    }
  } else {
    SDL_DisplayMode m, *use = NULL;
    const SDL_DisplayMode *desk = SDL_GetDesktopDisplayMode(d);
    full = kind;
    if (kind == EXCLUSIVE) {
      if (desk && SDL_GetClosestFullscreenDisplayMode(
                      d, w && h ? w : desk->w, w && h ? h : desk->h,
                      desk->refresh_rate, false, &m))
        use = &m; /* with the rate of the desktop, or what comes closest */
      else {
        wf_log("warning: this screen does not have %d x %d: %s", w, h,
               SDL_GetError());
        shown.kind = opt.fullscreen = BORDERLESS;
        shown.w = shown.h = 0;
      }
    }
    if (!SDL_SetWindowFullscreenMode(win, use) ||
        !SDL_SetWindowFullscreen(win, true))
      wf_log("warning: no full screen: %s", SDL_GetError());
    if (use)
      wf_log("full screen: %d x %d, %.0f Hz", use->w, use->h,
             use->refresh_rate);
  }
  SDL_SyncWindow(win);
  screen_rate();
}
static void window_toggle(void) {
  opt.fullscreen = opt.fullscreen ? WINDOW : full;
}
static void window_event(const SDL_Event *e) { /* the size is remembered if the
                                                  player drags an edge */
  if (e->type != SDL_EVENT_WINDOW_RESIZED) {
    screen_rate();
    return;
  }
  if (opt.fullscreen || shown.kind ||
      (SDL_GetWindowFlags(win) &
       (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)))
    return;
  opt.window_w = shown.w = e->window.data1;
  opt.window_h = shown.h = e->window.data2;
}

/* ---- input ---- */

/* In.pad says what was used last, the controller or keyboard and mouse: the
 * prompts show the buttons of that one. */
static float
    drift; /* of the mouse since then; a nudge of the table does not count */
static void pad_used(void) {
  In.pad = true;
  drift = 0;
}
/* The kinds are the folders in ui/buttons. A controller of another maker gets
 * the buttons of the Xbox, because most of them look like that. */
static const char *kind_of(SDL_Gamepad *g) {
  switch (SDL_GetGamepadType(g)) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE:
      return "xbox";
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
      return "playstation";
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE:
      return "nintendo";
    default:
      break;
  }
  /* a new model that SDL does not know yet */
  switch (SDL_GetGamepadVendor(g)) {
    case 0x054c:
      return "playstation";
    case 0x057e:
      return "nintendo";
    default:
      return "xbox";
  }
}
static void pad_named(void) {
  pad_kind = kind_of(pad);
  wf_log("controller: %s, buttons: %s",
         SDL_GetGamepadName(pad) ? SDL_GetGamepadName(pad) : "unknown",
         pad_kind);
}
static void pad_pick(SDL_Gamepad *g) {
  if (pad == g) return;
  pad = g;
  if (g) pad_named();
}
static void pad_open(SDL_JoystickID id) {
  for (int i = 0; i < COUNT(pads); i++)
    if (pads[i] && SDL_GetGamepadID(pads[i]) == id) return;
  for (int i = 0; i < COUNT(pads); i++)
    if (!pads[i]) {
      if ((pads[i] = SDL_OpenGamepad(id)) && !pad) pad_pick(pads[i]);
      return;
    }
}
static void pad_close(SDL_JoystickID id) {
  SDL_Gamepad *rest = NULL;
  bool used = false;
  for (int i = 0; i < COUNT(pads); i++)
    if (pads[i]) {
      if (SDL_GetGamepadID(pads[i]) != id) {
        rest = pads[i];
        continue;
      }
      used = pads[i] == pad;
      SDL_CloseGamepad(pads[i]);
      pads[i] = NULL;
    }
  if (used) {
    pad = NULL;
    pad_pick(rest);
    In.pad = false;
  }
}
/* Keyboards send single letters. The one on the screen of a console sends the
 * whole text when it closes. */
static void typed(const char *s) {
  if (console_text(s)) return;
  size_t n = strlen(In.text);
  for (; *s && n + 1 < sizeof In.text; s++)
    if ((*s >= 32 && *s < 127) || *s == 8) {
      In.text[n++] = *s;
      In.text[n] = 0;
    }
}
/* Text input is on only while a screen takes text, because the system may open
 * a keyboard on the screen with it. With a controller it should do so even if a
 * real keyboard is connected. */
static bool soft_keys; /* that keyboard is open: its keys do not turn the
                          prompts back to the keyboard */
static void text_input(void) {
  bool on = screen_typing() || console_open(), again = on && ui_keyboard;
  ui_keyboard = false;
  if (on == SDL_TextInputActive(win) && !again) return;
  if (!on) {
    SDL_StopTextInput(win);
    return;
  }
  if (In.pad)
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "1");
  else
    SDL_ResetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD);
  SDL_PropertiesID p = SDL_CreateProperties();
  SDL_SetNumberProperty(p, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER,
                        SDL_CAPITALIZE_NONE);
  SDL_SetBooleanProperty(p, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
  SDL_SetBooleanProperty(p, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN, false);
  SDL_StartTextInputWithProperties(win, p);
  SDL_DestroyProperties(p);
}
static void developer_key(int key) { /* only with --dev or --devtilde, so that
                                        nobody switches this on by accident */
  switch (key) {
    case SDL_SCANCODE_F3:
      G.show_debug = !G.show_debug;
      break;
    case SDL_SCANCODE_F4:
      G.show_traps = !G.show_traps;
      break;
    case SDL_SCANCODE_F5:
      if (screens_reload()) SDL_SetWindowTitle(win, gui_title());
      break;
    default:
      break;
  }
}
/* The names that the prompts show for these keys and buttons are in
 * ui/widgets.xml: CONTROLS. */
static void key_event(const SDL_KeyboardEvent *k) {
  if (console_key(k->scancode, k->mod & SDL_KMOD_SHIFT, k->repeat)) return;
  bool first = !k->repeat, letters = !screen_typing();
  if (!soft_keys) In.pad = false;
  switch (k->scancode) {
    case SDL_SCANCODE_W:
    case SDL_SCANCODE_A:
    case SDL_SCANCODE_S:
    case SDL_SCANCODE_D:
      if (!letters) return;
      break;
    default:
      break;
  }
  switch (k->scancode) {
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_W:
      In.nav_y = -1;
      break;
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_S:
      In.nav_y = 1;
      break;
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_A:
      In.nav_x = -1;
      break;
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_D:
      In.nav_x = 1;
      break;
    case SDL_SCANCODE_BACKSPACE:
      typed("\b");
      break;
    case SDL_SCANCODE_TAB:
      In.nav_tab = k->mod & SDL_KMOD_SHIFT ? -1 : 1;
      break;
    case SDL_SCANCODE_PAGEUP:
      In.nav_tab = -1;
      break;
    case SDL_SCANCODE_PAGEDOWN:
      In.nav_tab = 1;
      break;
    default:
      break;
  }
  if (!first) return;
  if ((k->mod & SDL_KMOD_ALT) && k->scancode == SDL_SCANCODE_RETURN) {
    window_toggle();
    return;
  }
  switch (k->scancode) {
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
      In.ok = In.advance = In.interact = true;
      break;
    case SDL_SCANCODE_SPACE:
      In.advance = true;
      break;
    case SDL_SCANCODE_E:
      In.interact = In.advance = true;
      break;
    case SDL_SCANCODE_ESCAPE:
      In.back = In.menu = true;
      break;
    case SDL_SCANCODE_F:
      In.first_person = true;
      break;
    case SDL_SCANCODE_J:
      In.journal = true;
      break;
    case SDL_SCANCODE_I:
      In.inventory = true;
      break;
    case SDL_SCANCODE_M:
      In.map = true;
      break;
    case SDL_SCANCODE_L:
      In.log = true;
      break;
    case SDL_SCANCODE_T:
      In.solve = true;
      break;
    case SDL_SCANCODE_F11:
      window_toggle();
      break;
    default:
      if (console_developer()) developer_key(k->scancode);
      break;
  }
}
static void pad_event(const SDL_GamepadButtonEvent *b) {
  for (int i = 0; i < COUNT(pads); i++)
    if (pads[i] && SDL_GetGamepadID(pads[i]) == b->which) pad_pick(pads[i]);
  pad_used();
  switch (b->button) {
    case SDL_GAMEPAD_BUTTON_SOUTH:
      In.ok = In.interact = In.advance = true;
      break;
    case SDL_GAMEPAD_BUTTON_EAST:
      In.back = true;
      break;
    case SDL_GAMEPAD_BUTTON_START:
      In.menu = true;
      break;
    case SDL_GAMEPAD_BUTTON_NORTH:
      In.first_person = true;
      break;
    case SDL_GAMEPAD_BUTTON_WEST:
      In.journal = true;
      break;
    case SDL_GAMEPAD_BUTTON_BACK:
      In.log = true;
      break;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK:
      In.solve = true;
      break;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
      In.map = true;
      break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
      In.inventory = true;
      In.nav_tab = -1;
      break; /* pages in menus */
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
      In.nav_tab = 1;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
      In.nav_y = -1;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
      In.nav_y = 1;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
      In.nav_x = -1;
      break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
      In.nav_x = 1;
      break;
    default:
      break;
  }
}
static float axis_of(SDL_Gamepad *g, SDL_GamepadAxis a) {
  float v = g ? (float)SDL_GetGamepadAxis(g, a) / 32767.f : 0, d = 0.18f;
  return fabsf(v) < d ? 0 : (v - (v > 0 ? d : -d)) / (1 - d);
}
static float axis(SDL_GamepadAxis a) { return axis_of(pad, a); }
static float drag_x, drag_y; /* of the mouse since the last tick */
static bool grabbed;         /* mouselook: no pointer, every movement counts */
/* for each step of the mouse */
static float mouse_turns(void) {
  return 0.024f / 360 * (float)opt.mouse_speed / area_zoom();
}
static void mouse_grab(void) {
  bool g = screen_mouselook() && !play_on() && !console_open();
  if (g != grabbed) {
    grabbed = g;
    SDL_SetWindowRelativeMouseMode(win, g);
    drag_x = drag_y = 0;
  }
}
static void mouse_look(void) {
  if (grabbed) {
    In.turn = -drag_x * mouse_turns();
    In.tilt = drag_y * mouse_turns();
  } else {
    float k = 0.07f * (float)opt.mouse_speed;
    In.look_x -= drag_x * k;
    In.look_y += drag_y * k;
  }
  drag_x = drag_y = 0;
}
static void held(void) { /* state at the moment of the tick */
  const bool *k = SDL_GetKeyboardState(NULL);
  SDL_MouseButtonFlags mb = SDL_GetMouseState(NULL, NULL);
  static const SDL_GamepadAxis moving[] = {
      SDL_GAMEPAD_AXIS_LEFTX,         SDL_GAMEPAD_AXIS_LEFTY,
      SDL_GAMEPAD_AXIS_RIGHTX,        SDL_GAMEPAD_AXIS_RIGHTY,
      SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_GAMEPAD_AXIS_LEFT_TRIGGER};
  bool idle = true;
  for (int i = 0; i < COUNT(moving); i++)
    if (axis(moving[i]) != 0) idle = false;
  for (int p = 0; idle && p < COUNT(pads); p++)
    for (int i = 0; i < COUNT(moving); i++)
      /* a worn stick that never rests at zero does not take over */
      if (pads[p] && fabsf(axis_of(pads[p], moving[i])) > 0.4f) {
        pad_pick(pads[p]);
        idle = false;
      }
  if (!idle) pad_used();
#define DOWN(x) k[SDL_SCANCODE_##x]
#define PAD(x) (pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_##x))
  In.up = DOWN(W) || DOWN(UP) || PAD(DPAD_UP);
  In.down = DOWN(S) || DOWN(DOWN) || PAD(DPAD_DOWN);
  In.left = DOWN(A) || DOWN(LEFT) || PAD(DPAD_LEFT);
  In.right = DOWN(D) || DOWN(RIGHT) || PAD(DPAD_RIGHT);
  In.run = DOWN(LSHIFT) || DOWN(RSHIFT) || PAD(RIGHT_SHOULDER) ||
           axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.3f;
  In.closer = DOWN(Z) || (mb & SDL_BUTTON_MMASK) ||
              axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 0.3f;
  In.ax = axis(SDL_GAMEPAD_AXIS_LEFTX);
  In.ay = -axis(SDL_GAMEPAD_AXIS_LEFTY);
  In.look_x = -axis(SDL_GAMEPAD_AXIS_RIGHTX);
  In.look_y = axis(SDL_GAMEPAD_AXIS_RIGHTY);
  mouse_look();
  In.held = (mb & SDL_BUTTON_LMASK) != 0;
  In.rclick |= (mb & SDL_BUTTON_RMASK) != 0;
}
void input_used(void) {
  float mx = In.mx, my = In.my;
  bool p = In.pad;
  memset(&In, 0, sizeof In);
  In.mx = mx;
  In.my = my;
  In.pad = p;
}

void pad_press(const char *name) {
  SDL_GamepadButtonEvent p = {0};
  p.button = (Uint8)SDL_GetGamepadButtonFromString(name);
  pad_event(&p);
}

/* ---- scripted input, see README.md: "area:Attic:1 skip:60 up:30 tap:Desk
 * skip:20 shot:x.png" ---- */

static bool
    au_axes; /* "axis:" was used: read the controller as if somebody played */
static const char *au;
static int au_left;
static char au_tok[128];
static bool au_shot, au_done;
static int au_wait, au_type;
static int au_fail;
static float au_x, au_y, au_to[4];
static int au_ticks;
static char au_kind[16], au_hold[32];
static bool is(const char *p) { return !strncmp(au_tok, p, strlen(p)); }
static void au_fits(const char *what) {
  int bad = screen_fits();
  wf_log("%s %s at %d x %d", bad ? "FAIL: does not fit:" : "fits:", what, ui_w,
         ui_h);
  au_fail += bad != 0;
}
static bool au_texts;
static int au_ntext; /* "fits:texts": from here on, every text that somebody
                        says is looked at, too */
static void au_look(void) {
  static char last[1024];
  const char *t = dialog_text();
  if (!strncmp(t, last, sizeof last - 1)) return;
  snprintf(last, sizeof last, "%s", t);
  if (!*t) return;
  au_ntext++;
  if (screen_fits()) {
    wf_log("FAIL: does not fit: %.200s", t);
    au_fail++;
  }
}
/* "tour" taps every target of the area and puts Kit into every trap. Scripts
 * that wait forever are reported. */
static struct {
  bool on, busy;
  int i, n, ntap, t, wait, ran_tap, ran_trap, count0;
  char what[320][80], area[48], entry[48], mystery[32];
} tr;
static void tour_start(void) {
  memset(&tr, 0, sizeof tr);
  tr.on = true;
  tr.i = -1;
  snprintf(tr.area, sizeof tr.area, "%s", G.area);
  snprintf(tr.entry, sizeof tr.entry, "%s", G.entry);
  snprintf(tr.mystery, sizeof tr.mystery, "%s", lv_str("Number_Mystery"));
  for (int i = 0; i < G.ntarget && tr.n < 256; i++)
    snprintf(tr.what[tr.n++], 80, "%s", G.targets[i].handler);
  tr.ntap = tr.n;
  for (int i = 0; i < G.ntrap; i++)
    snprintf(tr.what[tr.n++], 80, "%s", G.traps[i].key);
}
static void tour_tick(void) {
  if (tr.wait > 0) {
    tr.wait--;
    return;
  }
  if (tr.busy && ++tr.t > 6000) {
    wf_log("FAIL: %s %s: %s never ends (waits for %s, screen %s)", tr.area,
           tr.i < tr.ntap ? "tap" : "trap", tr.what[tr.i],
           t_cb.active ? t_cb.what : "nothing", screen_name());
    au_fail++;
    tr.busy = false;
    screen_goto(tr.area, tr.entry, tr.mystery);
    tr.wait = 3;
    return;
  }
  if (!screen_in_game()) {
    const char *s = screen_name();
    if (!strcmp(s, "LoadGame") || !strcmp(s, "MainMenu") ||
        !strcmp(s, "SlotMenu")) {
      screen_goto(tr.area, tr.entry, tr.mystery);
      tr.wait = 3;
    } else {
      In.back = true;
      tr.wait = 2;
    }
    return;
  }
  In.advance = (G.tick & 1) != 0;
  /* a Continuous trap runs as long as she stands in it */
  if (tr.busy && tr.i >= tr.ntap && G.trap_count > tr.count0 + 600 &&
      !strcmp(G.area, tr.area)) {
    Actor *p = actor_find("Player");
    int e = area_node(tr.entry);
    m34 at;
    if (p && e) {
      scene_node_world(&G.scene, e, &at);
      p->m = p->prev = at;
    }
  }
  if (!area_idle()) return;
  if (tr.busy && tr.i >= tr.ntap) {
    if (G.trap_count > tr.count0)
      tr.ran_trap++;
    else
      for (int k = 0; k < G.ntrap; k++)
        if (!strcmp(G.traps[k].key, tr.what[tr.i])) {
          v3 q = m_pt(&G.traps[k].inv, actor_find("Player")->m.t),
             h = G.traps[k].hi;
          wf_log(
              "tour: trap %s of %s did not react: Kit at %.2f %.2f %.2f in a box of %.2f %.2f %.2f",
              tr.what[tr.i], G.area, q.x, q.y, q.z, h.x, h.y, h.z);
        }
  }
  tr.busy = false;
  if (strcmp(G.area, tr.area)) {
    screen_goto(tr.area, tr.entry, tr.mystery);
    tr.wait = 3;
    return;
  }
  if (++tr.i >= tr.n) {
    wf_log("tour: %s, mystery %s: %d of %d taps, %d of %d traps", tr.area,
           tr.mystery, tr.ran_tap, tr.ntap, tr.ran_trap, tr.n - tr.ntap);
    tr.on = false;
    return;
  }
  const char *w = tr.what[tr.i];
  tr.t = 0;
  In.advance = false;
  if (tr.i < tr.ntap) {
    tr.busy = area_tap_name(w);
    tr.ran_tap += tr.busy;
    return;
  }
  for (int k = 0; k < G.ntrap; k++)
    if (!strcmp(G.traps[k].key, w)) {
      Actor *p = actor_find("Player");
      const Trap *t = &G.traps[k];
      v3 at = m_pt(&t->m, V3(0, 0, fminf(0.05f, t->hi.z * 0.5f)));
      p->m.t = p->prev.t = at;
      p->tank.anim = -1;
      tr.count0 = G.trap_count;
      tr.busy = true;
      tr.wait = 1;
      In.interact = t->usage >= USE_ACTIVATE;
      return;
    }
}
static void auto_tick(void) {
  if (tr.on) {
    tour_tick();
    return;
  }
  if (au_left > 0) au_left--;
  while (au_left <= 0 && !au_shot) {
    while (*au == ' ') au++;
    if (!*au) {
      au_done = true;
      return;
    }
    size_t l = strcspn(au, " ");
    snprintf(au_tok, sizeof au_tok, "%.*s", (int)l, au);
    au += l;
    const char *v = strchr(au_tok, ':');
    v = v ? v + 1 : "";
    char b[128];
    if (is("shot:"))
      au_shot = true;
    else if (is("tap:")) {
      if (!area_tap_name(v)) {
        wf_log("auto: tap %s had no effect", v);
        au_fail++;
      }
      au_left = 1;
    } else if (is("area:")) {
      snprintf(b, sizeof b, "%s", v);
      char *m = strchr(b, ':'), *e = NULL;
      if (m) {
        *m++ = 0;
        e = strchr(m, ':');
        if (e) *e++ = 0;
      }
      screen_goto(b, e ? e : "", m ? m : a_mystery);
      au_left = 2;
    } else if (is("eval:") || is("ui:")) {
      snprintf(b, sizeof b, "%s", v);
      for (char *p = b; *p; p++)
        if (*p == '~') *p = ' ';
      if (is("ui:"))
        gui_eval(b);
      else
        script_eval(b);
    } else if (is("tour") || is("reach")) {
      if (!area_idle()) {
        In.advance = (G.tick & 1) != 0;
        au_left = 1;
        au -= l;
        if (++au_wait > 9000) {
          wf_log("FAIL: %s never gives control (%s waits for %s)", G.area,
                 G.last_callback, t_cb.active ? t_cb.what : "nothing");
          au_fail++;
          au += l;
          au_wait = 0;
        }
        return;
      }
      au_wait = 0;
      if (is("reach")) {
        au_fail += play_reach();
        return;
      }
      tour_start();
      return;
    } else if (is("trace:"))
      G.trace = SDL_atoi(v);
    else if (is("say:"))
      wf_log("auto: %s", v);
    else if (is("mem"))
      wf_log("memory: %s", memory_text());
    else if (is("profile"))
      wf_log("profile: %s", prof_text());
    else if (is("state")) {
      Actor *p = actor_find("Player");
      wf_log(
          "state: area=%s phase=%d callback=%s active=%d wait=%d what=%s pos=%.3f,%.3f,%.3f facing=%.3f view=%.3f room=%.2f eyes=%d grab=%d use=%s typing=%d errors=%d warnings=%d",
          G.area, G.phase, G.last_callback, t_cb.active,
          t_cb.active ? (int)t_cb.wait : -1, t_cb.active ? t_cb.what : "",
          p ? p->m.t.x : 0, p ? p->m.t.y : 0, p ? p->m.t.z : 0,
          p ? area_heading(&p->m) : 0, G.cam.yaw, G.cam.dist,
          G.cam.first_person, grabbed,
          G.hover >= 0 && G.hover < G.ntarget ? G.targets[G.hover].handler
                                              : "-",
          SDL_TextInputActive(win), G.errors, wf_warnings);
    } else if (is("expect:")) {
      snprintf(b, sizeof b, "%s", v);
      for (char *p = b; *p; p++)
        if (*p == '~') *p = ' ';
      char c[200];
      snprintf(c, sizeof c, "return %s", b);
      bool ok = !luaL_loadstring(L0, c);
      /* sees opt, movie and hud too */
      if (ok) {
        gui_push_host(L0);
        lua_setfenv(L0, -2);
        ok = !lua_pcall(L0, 0, 1, 0) && lua_toboolean(L0, -1);
      }
      lua_pop(L0, 1);
      wf_log("%s %s", ok ? "pass:" : "FAIL:", b);
      if (!ok) au_fail++;
    } else if (is("click:") || is("point:")) {
      /* 0..1 of the window */
      float x = 0, y = 0;
      SDL_sscanf(v, "%f,%f", &x, &y);
      In.mx = x * (float)ui_w;
      In.my = y * (float)ui_h;
      In.mouse_moved = true;
      In.click = is("click:");
      au_left = 1;
      return;
    } else if (is("key:")) {
      SDL_KeyboardEvent k = {0};
      k.scancode = SDL_GetScancodeFromName(v);
      key_event(&k);
      au_left = 1;
      return;
    } else if (is("pad:")) {
      pad_press(v);
      au_left = 1;
      return;
    } else if (is("kind:")) {
      snprintf(au_kind, sizeof au_kind, "%s", v);
      pad_kind = au_kind;
    } else if (is("axis:")) { /* moves a stick or trigger of the connected
                                 virtual controller and leaves it there */
      char name[24] = "";
      float to = 0;
      SDL_sscanf(v, "%23[a-z],%f", name, &to);
      au_axes = true;
      SDL_GamepadAxis a = SDL_GetGamepadAxisFromString(name);
      SDL_Joystick *j = pad ? SDL_GetGamepadJoystick(pad) : NULL;
      bool trigger = a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ||
                     a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
      if (a == SDL_GAMEPAD_AXIS_INVALID ||
          !SDL_SetJoystickVirtualAxis(
              j, a, (Sint16)(32767 * (trigger ? 2 * to - 1 : to)))) {
        wf_log("auto: axis %s: %s", v, SDL_GetError());
        au_fail++;
      }
    } else if (is("connect:")) { /* a controller that only exists in the
                                    program: maker:model. A hidden window has no
                                    focus, and without that SDL does not listen
                                    to it. */
      SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
      unsigned maker = 0, model = 0;
      SDL_sscanf(v, "%x:%x", &maker, &model);
      SDL_VirtualJoystickDesc j;
      SDL_INIT_INTERFACE(&j);
      j.type = SDL_JOYSTICK_TYPE_GAMEPAD;
      j.vendor_id = (Uint16)maker;
      j.product_id = (Uint16)model;
      j.naxes = SDL_GAMEPAD_AXIS_COUNT;
      j.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
      SDL_JoystickID id = SDL_AttachVirtualJoystick(&j);
      pad_open(id);
      SDL_Gamepad *g = SDL_GetGamepadFromID(id);
      if (g) {
        pad_pick(g);
        pad_used();
      } else {
        wf_log("auto: no controller %s: %s", v, SDL_GetError());
        au_fail++;
      }
    } else if (is("open:"))
      screen_show(v);
    else if (is("sound"))
      wf_log("sound: %s", sound_text());
    /* what is to be heard from now on */
    else if (is("wav:")) {
      if (!sound_record(v)) {
        wf_log("FAIL: %s cannot be written; it needs --hidden", v);
        au_fail++;
      }
    } else if (!strcmp(au_tok, "fits:texts"))
      au_texts = true;
    else if (is("fits"))
      au_fits(*v ? v : screen_name());
    /* one letter in each tick */
    else if (is("type:")) {
      typed((char[]){v[au_type] == '~' ? ' ' : v[au_type], 0});
      if (*v && v[++au_type])
        au -= l;
      else
        au_type = 0;
      au_left = 1;
      return;
    }
    /* at once, like the keyboard of a console */
    else if (is("text:")) {
      static char t[128];
      snprintf(t, sizeof t, "%s", v);
      for (char *p = t; *p; p++)
        if (*p == '~') *p = ' ';
      SDL_Event e = {.text = {.type = SDL_EVENT_TEXT_INPUT, .text = t}};
      SDL_PushEvent(&e);
      au_left = 1;
      return;
    } else if (is("hold:"))
      snprintf(au_hold, sizeof au_hold, "%s", v);
    else if (is("mouse:") || is("rdrag:")) {
      float x = 0, y = 0;
      int t = 1;
      SDL_sscanf(v, "%f,%f,%d", &x, &y, &t);
      au_x = x;
      au_y = y;
      au_left = t;
    } else if (is("stick:") || is("look:")) {
      float x = 0, y = 0;
      int t = 1;
      SDL_sscanf(v, "%f,%f,%d", &x, &y, &t);
      au_x = x;
      au_y = y;
      au_left = t;
    } else if (is("drag:")) {
      au_ticks = 1;
      SDL_sscanf(v, "%f,%f,%f,%f,%d", &au_to[0], &au_to[1], &au_to[2],
                 &au_to[3], &au_ticks);
      au_left = au_ticks;
      In.click = true;
    } else if (*v)
      au_left = SDL_atoi(v);
    else
      au_left = 1;
  }
  if (is("mouse:") || is("rdrag:")) {
    SDL_Event e = {.motion = {.type = SDL_EVENT_MOUSE_MOTION,
                              .xrel = au_x,
                              .yrel = au_y,
                              .state = is("rdrag:") ? SDL_BUTTON_RMASK : 0}};
    SDL_PushEvent(&e);
    In.rclick = is("rdrag:");
  }
  In.up |= strstr(au_hold, "up") != NULL;
  In.down |= strstr(au_hold, "down") != NULL;
  In.left |= strstr(au_hold, "left") != NULL;
  In.right |= strstr(au_hold, "right") != NULL;
  In.run |= strstr(au_hold, "run") != NULL;
  In.closer |= strstr(au_hold, "closer") != NULL;
  if (is("stick:")) {
    In.ax = au_x;
    In.ay = au_y;
    pad_used();
  }
  if (is("look:")) {
    In.look_x = au_x;
    In.look_y = au_y;
    pad_used();
  }
  if (is("drag:")) {
    float p =
        au_ticks > 1 ? (float)(au_ticks - au_left) / (float)(au_ticks - 1) : 1;
    In.mx = (au_to[0] + (au_to[2] - au_to[0]) * p) * (float)ui_w;
    In.my = (au_to[1] + (au_to[3] - au_to[1]) * p) * (float)ui_h;
    In.held = In.mouse_moved = true;
  }
  if (is("up:")) In.up = true;
  if (is("down:")) In.down = true;
  if (is("left:")) In.left = true;
  if (is("right:")) In.right = true;
  if (is("run:")) In.up = In.run = true;
  if (is("skip:")) In.advance = (G.tick & 1) != 0;
  if (is("ok")) In.advance = In.interact = true;
}

/* ---- --check: everything that can be tested without playing ---- */

static int check(void) {
  int n = 0, bad = 0, lua = 0;
  lundump_text = gui_text_seen;
  for (int i = 0; i < vfs_count(); i++) {
    const char *f = vfs_name(i);
    size_t l = strlen(f);
    if (!strncmp(f, "mod:", 4)) continue; /* mods.c has looked at them */
    if (l > 4 && !strcmp(f + l - 4, ".dss")) {
      char d[128];
      const char *s = strrchr(f, '/');
      if (!s) continue;
      snprintf(d, sizeof d, "%.*s", (int)(s - f), f);
      const Model *m = dss_load(d, s + 1);
      n++;
      if (!m) {
        bad++;
        continue;
      }
      for (int k = 1; k <= m->n; k++)
        if (m->nodes[k].type == 0x92) {
          char p[256];
          const char *t = m->nodes[k].tex;
          snprintf(p, sizeof p, "%s/%s%s", d, t,
                   strchr(t, '.') ? "" : ".dstex");
          int w, h;
          bool tr;
          u8 *px = dstex_decode(p, &w, &h, &tr);
          if (!px) {
            wf_log("bad texture %s in %s", p, f);
            bad++;
          }
          free(px);
        }
      dss_sweep(NULL, NULL);
    }
    if (l > 4 && !strcmp(f + l - 4, ".lua")) {
      size_t z;
      u8 *d = vfs_read(f, &z);
      lua++;
      if (!vfs_owner(f) && luaL_loadbuffer(L0, (const char *)d, z, f)) {
        wf_log("bad script %s: %s", f, lua_tostring(L0, -1));
        bad++;
      }
      lua_settop(L0, 0);
      SDL_free(d);
    }
  }
  wf_log("check: %d models and %d scripts, %d problems", n, lua, bad);
  wf_log("check: %d screens", gui_screen_count());
  bad += sound_check();
  lundump_text = NULL;
  bad += gui_text_report();
  if (a_nmod) bad += mods_check();
  return bad + G.errors != 0;
}
static bool flat(void *ud, v3 o, v3 d, float max, float *t, v3 *n) {
  (void)ud;
  if (d.z >= -0.5f || o.z < 0 || o.z > max) return false;
  *t = o.z;
  *n = V3(0, 0, 1);
  return true;
}
static int check_speed(
    void) { /* the 30 Hz controller has to reach the original's speeds */
  static const TankParams kit = {0.02783203125f, 0.059814453125f,
                                 0.119873046875f, -0.059814453125f, 0.7f};
  int bad = 0;
  for (int run = 0; run < 2; run++) {
    float v[3], w[3];
    static const float rs[3] = {1, 0.5f, 0.25f};
    for (int k = 0; k < 3; k++) {
      float r = rs[k];
      m34 m = m_id();
      Tank t;
      tank_init(&t, &m);
      TankInput in = {.up = true, .run = run};
      int n = (int)(4 * ORIG_HZ / r);
      v3 a = {0, 0, 0};
      for (int i = 0; i < 2 * n; i++) {
        if (i == n) a = m.t;
        tank_tick(&t, &m, &kit, &in, r, flat, NULL);
      }
      v[k] = len(sub(m.t, a)) / 4;
      tank_init(&t, &(m34){{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}});
      m = m_id();
      in = (TankInput){.left = true};
      for (int i = 0; i < n / 8; i++)
        tank_tick(&t, &m, &kit, &in, r, flat, NULL);
      w[k] = t.yaw / ((float)(n / 8) * r / ORIG_HZ);
    }
    bool ok = fabsf(v[1] - v[0]) < 0.01f * v[0] &&
              fabsf(v[2] - v[0]) < 0.01f * v[0] &&
              fabsf(w[1] - w[0]) < 0.01f * w[0];
    bad += !ok;
    wf_log(
        "check: %s speed at 15/30/60 Hz: %.3f %.3f %.3f units/s, turning %.3f %.3f %.3f turns/s %s",
        run ? "run" : "walk", v[0], v[1], v[2], w[0], w[1], w[2],
        ok ? "ok" : "MISMATCH");
  }
  return bad;
}

/* The packages, then the scripts, then the interface. A package that keeps the
 * game from starting is switched off, and it is tried again without it. */
static void game_load(const char *ui) {
  script_init();
  script_patches(ui);
  screens_init(ui);
}
static void game_boot(const char *ui) {
  while (!script_boot()) {
    screens_quit();
    script_quit();
    game_load(ui);
    sound_reload();
  }
}
static void game_again(const char *ui) {
  ui_restart = false;
  screens_quit();
  script_quit();
  mods_start();
  if (sys.keep) vfs_ahead();
  game_load(ui);
  sound_reload();
  opt.no_intro = true;
  game_boot(ui);
  SDL_SetWindowTitle(win, gui_title());
}

/* On Windows the icon is in the program, see kit.rc. The programs of other
 * systems have no place for one, so the window gets it here. */
static void window_icon(void) {
#ifndef _WIN32
  SDL_Surface *icon = SDL_LoadPNG(gui_path("kit-mystery.png"));
  if (icon) SDL_SetWindowIcon(win, icon);
  SDL_DestroySurface(icon);
#endif
}
int main(int argc, char **argv) {
  args(argc, argv);
  if (a_dev)
    console_window();
  else if (a_check || a_auto || play_on())
    console_terminal();
  if (a_hidden || a_check) SDL_setenv_unsafe("WF_HEADLESS", "1", 1);
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
    wf_fatal("SDL: %s", SDL_GetError());
  const bool driven = a_auto || play_on();
  if (play_on())
    opt.in_memory = !opt.save_dir;
  else if ((driven && !opt.save_dir) || a_check)
    opt.nosave = true;
  find_data();
  const char *ui = find_ui();
  mods_find(a_mods ? a_mods : beside("mods"));
  settings_load();
  if (a_scale) {
    opt.own_scale = opt.ui_scale;
    opt.ui_scale = opt.given_scale = clampi(a_scale, 100, 200);
  }
  if (a_nomods) mods_none();
  for (int i = 0; i < a_nmod; i++) mods_add(a_mod[i]);
  if (!a_check) launcher_start();
  mods_start();
  if (a_keep >= 0) sys.keep = a_keep;
  gfx_keep = (size_t)sys.keep << 20;
  game_load(ui);
  sound_init(
      gui_path("sounds.xml"),
      !a_check &&
          ((!a_hidden && !a_fast) ||
           SDL_getenv("SDL_AUDIO_DRIVER"))); /* tests are silent, unless they
                                                ask for one of the drivers of
                                                SDL, for example dummy */
  if (a_check) return check() | check_speed();
  SDL_Rect room;
  if (a_w > 0 && a_h > 0) {
    opt.own_w = opt.window_w;
    opt.own_h = opt.window_h;
    opt.window_w = opt.given_w = a_w;
    opt.window_h = opt.given_h = a_h;
  } else if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room) &&
             /* of a larger screen */
             (opt.window_w > room.w || opt.window_h > room.h)) {
    opt.window_w = 1280;
    opt.window_h = 720;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,
                      SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
  SDL_WindowFlags wf = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                       SDL_WINDOW_HIGH_PIXEL_DENSITY |
                       (a_hidden ? SDL_WINDOW_HIDDEN : 0);
  win = SDL_CreateWindow(gui_title(), opt.window_w, opt.window_h, wf);
  if (!win) {
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    win = SDL_CreateWindow(gui_title(), opt.window_w, opt.window_h, wf);
  }
  SDL_GLContext gl = win ? SDL_GL_CreateContext(win) : NULL;
  if (!gl) wf_fatal("OpenGL 3.3 is not available: %s", SDL_GetError());
  if (!gfx_init((void *(*)(const char *))SDL_GL_GetProcAddress))
    wf_fatal("OpenGL 3.3 functions are missing.");
  window_icon();
  shown.w = opt.window_w;
  shown.h = opt.window_h;
  screen_rate();
  if (driven && a_controls >= 0) opt.controls = a_controls;
  if (play_on()) SDL_srand((Uint64)a_seed); /* the same luck in every run */
  const ModCase *own = mods_case_find(a_mystery);
  if (!own && !SDL_isdigit((u8)*a_mystery))
    wf_fatal(
        "--mystery %s\nNo package in use has a mystery with this id. Is --mod missing?",
        a_mystery);
  if (own && !a_area) {
    a_area = own->area;
    a_entry = a_entry ? a_entry : own->entry;
    a_player = a_player ? a_player : own->player;
  }
  if (a_area)
    ui_boot_area(area_name(a_area), a_entry, a_mystery, a_player);
  else if (a_auto && !a_menu && !a_intro)
    ui_boot_area("Attic", NULL, a_mystery, a_player);
  opt.no_intro = a_area || a_menu || (a_auto && !a_intro);
  au = a_auto;
  game_boot(ui);
  if (sys.keep)
    vfs_ahead(); /* not earlier, or it would keep the card from what the start
                    needs */

  double acc = 0;
  Uint64 last = SDL_GetPerformanceCounter();
  const double freq = (double)SDL_GetPerformanceFrequency();
  bool run = true, vs = !opt.vsync, sm = false;
  int aa = -1;
  double fps_t = 0;
  int fps_n = 0;
  float fps = 0;
  while (run && !ui_quit) {
    prof_frame();
    if (ui_restart) game_again(ui);
    if (vs != opt.vsync) {
      vs = opt.vsync;
      SDL_GL_SetSwapInterval(vs && !a_fast ? 1 : 0);
    }
    window_apply();
    if (sm != opt.smooth_tex) {
      sm = opt.smooth_tex;
      gfx_filter(sm);
    }
    if (aa != opt.antialias) {
      aa = opt.antialias;
      gfx_antialias(aa);
    }
    SDL_Event e;
    prof(P_INPUT);
    while (SDL_PollEvent(&e)) {
      if (console_event(&e)) continue;
      if (play_on() && e.type >= SDL_EVENT_MOUSE_MOTION &&
          e.type <= SDL_EVENT_MOUSE_WHEEL)
        continue; /* whoever watches does not disturb it */
      switch (e.type) {
        case SDL_EVENT_QUIT:
          run = false;
          break;
        case SDL_EVENT_KEY_DOWN:
          if (!driven) key_event(&e.key);
          break;
        case SDL_EVENT_TEXT_INPUT:
          typed(e.text.text);
          break;
        case SDL_EVENT_SCREEN_KEYBOARD_SHOWN:
        case SDL_EVENT_SCREEN_KEYBOARD_HIDDEN:
          soft_keys = e.type == SDL_EVENT_SCREEN_KEYBOARD_SHOWN;
          break;
        case SDL_EVENT_MOUSE_MOTION: {
          float d = SDL_GetWindowPixelDensity(win);
          In.mx = e.motion.x * d;
          In.my = e.motion.y * d;
          drift += fabsf(e.motion.xrel) + fabsf(e.motion.yrel);
          if (In.pad && drift < 12) break;
          In.mouse_moved = true;
          In.pad = false;
          if (grabbed || (e.motion.state & SDL_BUTTON_RMASK)) {
            drag_x += e.motion.xrel;
            drag_y += e.motion.yrel;
          }
          break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (e.button.button == SDL_BUTTON_LEFT && !driven) {
            In.click = true;
            In.mouse_moved = true;
          }
          if (e.button.button == SDL_BUTTON_RIGHT && !driven) In.rclick = true;
          In.pad = false;
          break;
        case SDL_EVENT_MOUSE_WHEEL:
          if (console_open())
            console_scroll(e.wheel.y);
          else
            In.wheel += e.wheel.y;
          break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
          window_event(&e);
          break;
        case SDL_EVENT_GAMEPAD_ADDED:
          pad_open(e.gdevice.which);
          break;
        case SDL_EVENT_GAMEPAD_REMAPPED:
        case SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED:
          if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) pad_named();
          break;
        case SDL_EVENT_GAMEPAD_REMOVED:
          pad_close(e.gdevice.which);
          break;
        case SDL_EVENT_AUDIO_DEVICE_ADDED:
          sound_device();
          break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
          if (!driven) pad_event(&e.gbutton);
          break;
        default:
          break;
      }
    }
    Uint64 now = SDL_GetPerformanceCounter();
    double dt = (double)(now - last) / freq;
    last = now;
    fps_t += dt;
    fps_n++;
    if (fps_t >= 0.5) {
      fps = (float)(fps_n / fps_t);
      fps_t = 0;
      fps_n = 0;
    }
    if (a_fast) dt = 1.0 / 60;
    /* a swap interval, without the timer's jitter */
    else {
      double f = dt * hz, r = floor(f + 0.5);
      if (r >= 1 && r <= 4 && fabs(f - r) < 0.2) dt = r / hz;
    }
    if (dt > 0.1) dt = 0.1;
    if (a_fast && (tr.on || is("tour") || play_walking() || sound_recording()))
      acc += 200 * TICK_DT; /* no need to draw every tick */
    const bool walking = play_walking();
    prof(P_LOGIC);
    for (acc += dt; acc >= TICK_DT - 1e-9 && run; acc -= TICK_DT) {
      SDL_GetWindowSizeInPixels(win, &ui_w, &ui_h);
      for (int k = 0; k < 8 && screen_wanted[0]; k++) {
        char n[64];
        snprintf(n, sizeof n, "%s", screen_wanted);
        screen_wanted[0] = 0;
        screen_open(n);
      }
      mouse_grab();
      if (play_on())
        play_tick();
      else if (a_auto) {
        if (au_axes) held();
        auto_tick();
        mouse_look();
      } else
        held();
      console_tick();
      if (console_open())
        input_used(); /* the game goes on, but it hears nothing */
      script_budget();
      screen_tick();
      achieve_tick();
      input_used();
      prof(P_SOUND);
      sound_options(opt.music, opt.sound, opt.smooth_sound);
      sound_run(TICK_DT);
      prof(P_LOGIC);
      if (au_texts) au_look();
      /* menus are drawn after every tick */
      if (au_done || au_shot || play_over() || play_shot ||
          (walking && !play_walking())) {
        acc = 0;
        break;
      }
    }
    prof(P_OTHER);
    if (acc < 0) acc = 0;
    text_input();
    mouse_grab();
    SDL_GetWindowSizeInPixels(win, &ui_w, &ui_h);
    if (ui_w < 1 || ui_h < 1) {
      SDL_Delay(20);
      continue;
    }
    gfx_draws = gfx_tris = 0;
    prof(P_SCENE);
    if (screen_in_game())
      area_render(ui_w, ui_h, G.paused ? 1 : (float)(acc / TICK_DT),
                  grabbed ? -drag_x * mouse_turns() : 0,
                  grabbed ? drag_y * mouse_turns() : 0);
    else
      backdrop_draw(ui_w, ui_h, (float)dt);
    prof(P_INTERFACE);
    gfx_2d_begin(ui_w, ui_h);
    script_budget();
    screen_draw((float)dt);
    achieve_draw((float)dt);
    console_draw((float)dt);
    if (opt.fps) {
      char b[32];
      snprintf(b, sizeof b, "%.0f fps", fps);
      text_shadow(F_SEMI, 26, S(20), (float)ui_h - S(44), b, C_CREAM);
    }
    prof_draw((float)dt);
    gfx_2d_end();
    gfx_clock(GPU_NOTHING);
    ui_images_sweep();
    figures_sweep((float)dt);
    prof(P_OTHER);
    if (au_shot) {
      const char *f = strchr(au_tok, ':') + 1;
      wf_log("%s %s",
             gfx_screenshot(f, ui_w, ui_h) ? "screenshot"
                                           : "warning: no screenshot",
             f);
      au_shot = false;
      au_tok[0] = 0;
    }
    if (play_shot) {
      wf_log("%s %s",
             gfx_screenshot(play_shot, ui_w, ui_h) ? "screenshot"
                                                   : "warning: no screenshot",
             play_shot);
      play_shot = NULL;
    }
    prof(P_SWAP);
    SDL_GL_SwapWindow(win);
    if (au_done || play_over()) run = false;
  }
  if (play_on())
    wf_log("play: %s, %d script errors, %d warnings",
           play_failed() ? "FAILED"
           : play_over() ? "all steps done"
                         : "stopped",
           G.errors, wf_warnings);
  else if (a_auto && au_texts)
    wf_log("auto: %d texts looked at", au_ntext);
  if (a_auto && !play_on())
    wf_log("auto: finished, %d failures, %d script errors, %d warnings",
           au_fail, G.errors, wf_warnings);
  const bool bad =
      au_fail || (driven && G.errors) ||
      (play_on() && (!play_over() || play_failed() || wf_warnings));
  if (bad) wf_quiet(false);
  prof_quit();
  settings_save();
  launcher_quit();
  sound_quit();
  vfs_quit();
  SDL_Quit();
  return bad;
}
