/* The screen of the Vita. SDL gives the window for the input, vitaGL draws. */
#include "wf.h"
#include "vita.h"
#include <SDL3/SDL.h>
#include <vitaGL.h>
#include <psp2/message_dialog.h>

SDL_Window *__real_SDL_CreateWindow(const char *title, int w, int h,
                                    SDL_WindowFlags flags);
SDL_Window *__wrap_SDL_CreateWindow(const char *title, int w, int h,
                                    SDL_WindowFlags flags) {
  (void)w;
  (void)h;
  (void)flags;
  return __real_SDL_CreateWindow(title, SCREEN_W, SCREEN_H,
                                 SDL_WINDOW_FULLSCREEN);
}

static void screen_on(void) {
  enum { MB = 1 << 20 };
  static bool on;
  if (on) return;
  on = true;
  vglSetCircularPoolSize(4 * MB); /* corners of one frame. The game needs less
                                     than 1 MB, and vitaGL would take 32. */
  vglInitExtended(
      0, SCREEN_W, SCREEN_H, 16 * MB,
      SCE_GXM_MULTISAMPLE_NONE); /* 16 MB stay free for the system */
}
/* Shown when the game cannot start, for example because its files are missing.
 * SDL would bring display code of its own, next to that of vitaGL. */
bool __wrap_SDL_ShowSimpleMessageBox(SDL_MessageBoxFlags flags,
                                     const char *title, const char *text,
                                     SDL_Window *win) {
  (void)flags;
  (void)title;
  (void)win;
  screen_on();
  SceMsgDialogUserMessageParam say = {
      .msg = (const SceChar8 *)text,
      .buttonType = SCE_MSG_DIALOG_BUTTON_TYPE_OK};
  SceMsgDialogParam p;
  sceMsgDialogParamInit(&p);
  p.mode = SCE_MSG_DIALOG_MODE_USER_MSG;
  p.userMsgParam = &say;
  if (sceMsgDialogInit(&p) < 0) return false;
  while (sceMsgDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) {
    glClear(GL_COLOR_BUFFER_BIT);
    vglSwapBuffers(GL_TRUE);
  }
  sceMsgDialogTerm();
  return true;
}

bool __wrap_SDL_GL_SetAttribute(SDL_GLAttr attr, int value) {
  (void)attr;
  (void)value;
  return true;
}
SDL_GLContext __wrap_SDL_GL_CreateContext(SDL_Window *win) {
  (void)win;
  screen_on();
  gl_start();
  return (SDL_GLContext)&gl_start; /* only has to be something */
}
SDL_FunctionPointer __wrap_SDL_GL_GetProcAddress(const char *name) {
  return (SDL_FunctionPointer)gl_function(name);
}
bool __wrap_SDL_GL_SetSwapInterval(int n) {
  vglWaitVblankStart(n != 0);
  return true;
}
/* the system draws its keyboard into the picture, and its windows */
bool __wrap_SDL_GL_SwapWindow(SDL_Window *win) {
  const bool dialog = trophy_frame();
  vglSwapBuffers(dialog || SDL_ScreenKeyboardShown(win));
  measure_shown();
  return true;
}
