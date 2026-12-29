/* Where the program begins on a PS Vita. It gets the folders ready and calls
 * main() of src/main.c, which is named game_main here. */
#include "ui.h"
#include "gfx.h"
#include "vita.h"
#include <psp2/io/stat.h>
#include <psp2/power.h>

unsigned int sceUserMainThreadStackSize =
    2 << 20; /* the default of 256 KB is too little for Lua and stb_truetype */
int _newlib_heap_size_user =
    128 << 20; /* the most the game itself may use; it needs about 20 MB. vitaGL
                  gets the rest. */

int game_main(int argc, char **argv);
bool measure_system(Usage *u);

/* A Vita has no command line. For tests, ROOT options.txt holds what would be
 * on it; "..." keeps spaces together. */
static int more_options(char **v, int n, int max) {
  static char text[4096];
  FILE *f = fopen(ROOT "options.txt", "rb");
  if (!f) return n;
  text[fread(text, 1, sizeof text - 1, f)] = 0;
  fclose(f);
  for (char *p = text; n < max;) {
    p += strspn(p, " \t\r\n");
    if (!*p) break;
    const bool quoted = *p == '"';
    p += quoted;
    v[n++] = p;
    p += strcspn(p, quoted ? "\"" : " \t\r\n");
    if (*p) *p++ = 0;
  }
  return n;
}

int main(void) {
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);
  static const char *const folders[] = {"ux0:data", "ux0:data/kit-mystery",
                                        ROOT "gamedata", ROOT "mods",
                                        ROOT "saves"};
  for (int i = 0; i < COUNT(folders); i++) sceIoMkdir(folders[i], 0777);
  if (!freopen(ROOT "log.txt", "w", stderr)) return 1;

  /* One screen of one size, touched with a finger, and buttons. The interface
   * leaves out the rest. */
  sys = (System){.window = false,
                 .mouse = false,
                 .corners = true,
                 .whole_window = true,
                 .keep = 48,
                 .usage = measure_system,
                 .achieved = trophy_earned};
  opt.fullscreen = BORDERLESS;
  opt.antialias = AA_OFF;
  opt.ui_scale = 150; /* the screen has 5 inches */

  static char *v[64] = {"kit-mystery", "--data",  ROOT "gamedata", "--mods",
                        ROOT "mods",   "--saves", ROOT "saves"};
  int n = 0;
  while (v[n]) n++;
  return game_main(more_options(v, n, COUNT(v) - 1), v);
}
