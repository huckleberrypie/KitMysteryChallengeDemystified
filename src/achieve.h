/* The achievements, see achieve.c and docs/achievements.md */
#ifndef ACHIEVE_H
#define ACHIEVE_H
#include "wf.h"

void achieve_load(void);              /* after the interface has been read, also when it is read again */
void achieve_tick(void);
void achieve_draw(float dt);          /* the notice, over the screens */
void achieve_saving(int slot);        /* a notebook is about to be saved, 1 to 3; behind them are the mysteries of packages */
void achieve_loaded(int slot);        /* one has been loaded */
void achieve_forget(void);            /* the running game ends */
#endif
