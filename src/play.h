/* The automated player, see play.c and tests/play/README.md. */
#ifndef PLAY_H
#define PLAY_H
#include "game.h"

void play_load(const char *path);            /* reads a list of steps, and doors.txt beside it; several lists run one after the other */
bool play_on(void);                          /* there are steps, so this run belongs to the automated player */
bool play_over(void); bool play_failed(void);
bool play_walking(void);                     /* the game itself is running, no menu: not every tick has to be drawn */
void play_tick(void);                        /* sets the input of the next tick */
int play_reach(void);                        /* counts what can be used with a controller in this area, and returns how much cannot */
bool play_true(const char *expr);            /* a condition in Lua, with V for LuaVar */
extern const char *play_shot;                /* a picture is wanted under this name */

void pad_press(const char *name);            /* main.c: a button of the controller, SDL's name */
#endif
