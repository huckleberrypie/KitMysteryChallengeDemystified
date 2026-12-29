/* The PS Vita's side of the game. Nothing in src/ knows about it: the linker
   sends some calls of SDL here instead (WRAPPED in ../build.zig). A function
   that takes the place of SDL_Something is called __wrap_SDL_Something, and
   __real_SDL_Something is the one of SDL.

   start.c   where the program begins: folders, log, what the system does not
   have window.c  the screen, and OpenGL through vitaGL gl.c      the part of
   OpenGL that src/gfx.c uses compile.c the one shader that is not compiled yet
   input.c   the rear touch pad as the buttons that the Vita does not have
   measure.c what the profiler asks: the graphics chip, the processor and the
   memory trophy.c  the achievements as trophies */
#ifndef VITA_H
#define VITA_H
#define ROOT                                                                   \
  "ux0:data/kit-mystery/" /* what belongs to the player: gamedata, mods, saves \
                           */
enum { SCREEN_W = 960, SCREEN_H = 544 };

void gl_start(void); /* once vitaGL runs */
void *gl_function(const char *name);
void *skin_shader(int *size, const char **why);
void measure_drawn(void); /* after everything that draws */
void measure_shown(void); /* after each frame */
bool trophy_frame(void); /* before each frame is shown; true if the system draws
                            a window into it */
bool trophy_earned(int number, const char *id, bool earlier); /* sys.achieved */
#endif
