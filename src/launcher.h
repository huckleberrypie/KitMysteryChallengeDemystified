/* RecompLauncher, if it has started the game: it keeps achievements, too. See
 * launcher.c. Without it, all of this does nothing. */
#ifndef LAUNCHER_H
#define LAUNCHER_H
#include "wf.h"

void launcher_start(void);
bool launcher_event(
    const char *id,
    bool earlier); /* an achievement; earlier: the player had it before. True if
                      the launcher shows it to the player. */
void launcher_save_loaded(void);
void launcher_casual(const char *reason); /* what is achieved from now on does
                                             not count for its leaderboards */
void launcher_quit(void); /* gives the last lines a moment to get through */
#endif
