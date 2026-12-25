/* The profiler: where the time of a frame goes, and what the game needs of the machine.

   It is off unless the line "profiler" in settings.txt, --profiler or the console (opt.profiler) says otherwise. Then each place that is measured costs one
   comparison. On the screen it is drawn by ui/screens/profiler.xml. The file is profile.csv beside the settings, with one line for each second.
   docs/profiling.md explains the numbers. */
#ifndef PROF_H
#define PROF_H
#include "wf.h"

enum { PROF_OFF, PROF_SCREEN, PROF_FILE, PROF_BOTH };

/* What the main thread does. Exactly one part counts at any moment. A place that is measured looks like this:

       const int was = prof(P_DISK); ... prof(was); */
enum { P_OTHER, P_INPUT, P_LOGIC, P_SCRIPTS, P_ANIMATION, P_SCENE, P_INTERFACE, P_SOUND, P_LOADING, P_DISK, P_PROFILER, P_SWAP, P_PARTS }; /* swap: waiting for the graphics chip and the screen */
extern bool prof_on; int prof_switch(int part);
static inline int prof(int part) { return prof_on ? prof_switch(part) : P_OTHER; }

void prof_disk(size_t bytes, bool written);
void prof_loaded(const char *file);   /* for the story of a slow frame */
void prof_sound(u64 ns);              /* time that the thread of the sound has worked */

void prof_frame(void);                /* a frame is over */
void prof_draw(float dt);             /* the numbers, over everything else */
void prof_forget(void);               /* the interface is about to go */
void prof_quit(void);
const char *prof_text(void);          /* the last second in one line */

/* What the system says about the whole program. Below 0: this system does not say. */
typedef struct {
    double cpu;                       /* seconds of work so far, of all threads together */
    double ram, video;                /* bytes in use; video: memory of the graphics chip, if it has its own */
} Usage;
#endif
