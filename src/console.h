/* The console for trying things out, see console.c */
#ifndef CONSOLE_H
#define CONSOLE_H
#include <SDL3/SDL.h>

void console_terminal(void);                 /* the log goes to the terminal that the program was started from */
void console_window(void);                   /* --dev: opens a window that shows the log and takes commands */
void console_allow(void);                    /* --devtilde: the tilde key opens the console in the game */
bool console_developer(void);                /* the program was started with one of these two, so F3, F4 and F5 work */

bool console_event(const SDL_Event *e);      /* these three return true if it was for the console */
bool console_key(int scancode, bool shift, bool again);
bool console_text(const char *s);
bool console_open(void);                     /* it takes all input */
void console_scroll(float by);
void console_add(const char *line);          /* console_tick runs it */
void console_tick(void);
void console_draw(float dt);
void console_forget(void);                   /* before the scripts begin again */
#endif