/* What the profiler (src/prof.c) wants to know about a Vita.

   Graphics   gfx.c measures with the timers of OpenGL, which vitaGL does not
   have. The chip of the Vita works on whole pictures: everything that is drawn
   into one goes to it at once, in sceGxmEndScene(), and it can write a number
   into memory when it has finished. vitaGL already has it count the pictures
   that way (older versions do not, then it is done here), and a thread of its
   own looks when the number of each picture appears. A picture counts for the
   timer that was running when it was begun. The window is one picture, so the
   scene and the interface cannot be told apart (System.whole_window in
   src/ui.h). Processor  The system knows how long each core had nothing to do.
   Memory     What the C library and vitaGL have given away.

   While the profiler is off, all this costs one comparison for each picture. */
#include "ui.h"
#include "vita.h"
#include <vitaGL.h>
#include <malloc.h>
#include <psp2/gxm.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

/* ---- timers ---- */

/* 0 is no timer; there is room for 512 numbers, and the last ones are ours */
enum { TIMERS = 65, PICTURES = 64, FIRST = 512 - PICTURES, LOOK_US = 100 };
/* open: pictures that are not finished yet; ended: the frame in which gfx.c
 * stopped it */
typedef struct {
  u32 us, open, ended;
} Timer;
typedef struct {
  SceGxmNotification sign;
  u64 sent;
  u32 timer;
} Picture;
static Timer timers[TIMERS];
static Picture pictures[PICTURES];
static u32 sent, finished, serial, frame_no = 1, running, owner;
static SceUID something;

static u64 now(void) { return sceKernelGetProcessTimeWide(); }
static int wait_for_pictures(SceSize n, void *args) {
  (void)n;
  (void)args;
  for (u64 last = 0;;) {
    if (sceKernelWaitSema(something, 1, NULL) < 0) return 0;
    const Picture *p = &pictures[finished % PICTURES];
    while ((s32)(*p->sign.address - p->sign.value) < 0)
      sceKernelDelayThread(LOOK_US); /* not sceGxmNotificationWait: the number
                                        may be a higher one already */
    const u64 t = now(), from = p->sent > last ? p->sent : last;
    last = t; /* the chip begins with it when it has finished the one before */
    Timer *m = &timers[p->timer];
    __atomic_fetch_add(&m->us, (u32)(t - from), __ATOMIC_RELAXED);
    __atomic_fetch_add(&finished, 1, __ATOMIC_RELEASE);
    __atomic_fetch_sub(&m->open, 1, __ATOMIC_RELEASE);
  }
}
int __real_sceGxmEndScene(SceGxmContext *c, const SceGxmNotification *corners,
                          const SceGxmNotification *pixels);
int __wrap_sceGxmEndScene(SceGxmContext *c, const SceGxmNotification *corners,
                          const SceGxmNotification *pixels) {
  const u32 mine = owner;
  owner = 0;
  if (!mine || sent - __atomic_load_n(&finished, __ATOMIC_ACQUIRE) >= PICTURES)
    return __real_sceGxmEndScene(c, corners, pixels);
  Picture *p = &pictures[sent % PICTURES];
  p->timer = mine;
  if (pixels)
    p->sign = *pixels;
  else {
    p->sign.address = sceGxmGetNotificationRegion() + FIRST + sent % PICTURES;
    p->sign.value = ++serial;
  }
  __atomic_fetch_add(&timers[mine].open, 1, __ATOMIC_RELAXED);
  const int r = __real_sceGxmEndScene(c, corners, &p->sign);
  p->sent = now();
  sent++;
  sceKernelSignalSema(something, 1);
  return r;
}
/* after each draw: vitaGL has ended the picture before by now, if this one is
 * new */
void measure_drawn(void) {
  if (!owner) owner = running;
}
void measure_shown(void) { frame_no++; }

void gen_timers(GLsizei n,
                GLuint *id) { /* gfx.c wants them once, when the profiler is
                                 switched on for the first time */
  for (GLsizei i = 0; i < n; i++)
    id[i] = (GLuint)i + 1 < TIMERS ? (GLuint)i + 1 : 0;
  something = sceKernelCreateSema("pictures", 0, 0, PICTURES, NULL);
  const SceUID t = sceKernelCreateThread(
      "pictures", wait_for_pictures, 64, 0x4000, 0, 0,
      NULL); /* 64: before all others, or the time would be wrong */
  if (something < 0 || t < 0 || sceKernelStartThread(t, 0, NULL) < 0)
    wf_log("vita: the graphics chip cannot be measured");
}
void begin_timer(GLenum what, GLuint id) {
  (void)what;
  if (id < TIMERS) {
    timers[id].us = 0;
    running = id;
  }
}
void end_timer(GLenum what) {
  (void)what;
  timers[running].ended = frame_no;
  running = 0;
}
/* The window goes to the chip after the end of the frame, when it is shown. */
void timer_done(GLuint id, GLenum what, GLint *yes) {
  (void)what;
  *yes = frame_no != timers[id].ended &&
         !__atomic_load_n(&timers[id].open, __ATOMIC_ACQUIRE);
}
void timer_result(GLuint id, GLenum what, GLuint64 *ns) {
  (void)what;
  *ns = (GLuint64)timers[id].us * 1000;
}

/* ---- the system ---- */

/* vitaGL asks the system how full its memory is. An emulator may not know that
   and leave any number there, so the same question is put about a piece of
   memory of our own first. */
static bool counts_memory(void) {
  static _Alignas(16) u8 piece[4096];
  static int known = -1;
  if (known >= 0) return known;
  SceClibMspaceStats s = {0};
  const SceClibMspace m = sceClibMspaceCreate(piece, sizeof piece);
  if (m) sceClibMspaceMallocStats(m, &s);
  return known = s.capacity > 0 && s.capacity <= sizeof piece;
}
static double used(vglMemType t) {
  return counts_memory() ? (double)vglMemTotal(t) - (double)vglMemFree(t) : -1;
}
bool measure_system(Usage *u) {
  SceKernelSystemInfo i = {.size = sizeof i};
  const u64 t = now();
  u64 idle = 0;
  enum { CORES = 3 }; /* a game may use three of the four */
  const int r = sceKernelGetSystemInfo(&i);
  if (r >= 0)
    for (int c = 0; c < CORES; c++) idle += i.cpuInfo[c].idleClock;
  static bool told;
  if (!idle && !told) {
    told = true;
    wf_log("vita: the system does not say how busy the processor is (%x)",
           (unsigned)r);
  }
  if (idle) u->cpu = ((double)t * CORES - (double)idle) * 1e-6;
  const double ram = used(VGL_MEM_RAM);
  u->ram = (double)mallinfo().uordblks + (ram > 0 ? ram : 0);
  u->video = used(VGL_MEM_VRAM);
  return true;
}
