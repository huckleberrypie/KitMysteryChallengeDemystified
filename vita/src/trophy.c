/* The achievements as trophies of the system. Number N of ui/achievements.xml,
   counted from 0, is trophy N + 1. Trophy 0 is the platinum one, and the system
   gives it by itself. What it reads about them is in TROPHY.TRP, which
   ../tools/trophies.c makes from the same file.

   The system takes trophies only from games with a signature of Sony, unless
   the player has installed the plugin NoTrpDrm. Without it the context cannot
   be created. Then there are no trophies, and the game shows its own notices as
   on a PC. The plugin runs on system software 3.60, 3.65, 3.67 and 3.68 only.

   What the system answers goes into the log, because nothing on the screen says
   why a trophy is missing. */
#include "ui.h"
#include "vita.h"
#include <SDL3/SDL.h>
#include <psp2/common_dialog.h>
#include <psp2/sysmodule.h>

/* VitaSDK has these functions, but no header for them. */
/* nine letters; behind them 0 and the number of the list, which is 0, too */
typedef struct {
  char name[12];
} CommId;
typedef struct {
  int sdk;
  SceCommonDialogParam common;
  int context, options;
  u8 reserved[128];
} SetupParam;
typedef struct {
  int result;
  u8 reserved[128];
} SetupResult;
int sceNpTrophyInit(void *options);
int sceNpTrophyCreateContext(int *context, const CommId *id,
                             const u8 signature[160], u64 options);
int sceNpTrophyCreateHandle(int *handle);
int sceNpTrophyDestroyHandle(int handle);
int sceNpTrophyGetTrophyUnlockState(int context, int handle, u32 bits[4],
                                    u32 *count);
int sceNpTrophyUnlockTrophy(int context, int handle, int trophy, int *platinum);
int sceNpTrophySetupDialogInit(SetupParam *p);
SceCommonDialogStatus sceNpTrophySetupDialogGetStatus(void);
int sceNpTrophySetupDialogGetResult(SetupResult *r);
int sceNpTrophySetupDialogTerm(void);

enum { MOST = 128 };
static enum { NEW, SETUP, READY, NONE } state;
static int context, handle;
static u32 listed; /* how many trophies the system knows of this game */
static bool wanted[MOST], done[MOST];
static SDL_Semaphore *news; /* the main thread sets wanted, the other one reads
                               it and says when to look */
static struct {
  int trophy, result, platinum, have;
} answers[MOST];
static SDL_AtomicInt
    answered; /* the other thread writes. The log belongs to the main one. */
static bool refused;

static int unlocked(
    bool has[MOST]) { /* how many, or an error. has: which ones, or NULL */
  u32 bits[4] = {0};
  const int r = sceNpTrophyGetTrophyUnlockState(context, handle, bits, &listed);
  int n = 0;
  if (r < 0) return r;
  for (int i = 0; i < MOST; i++) {
    const bool b = bits[i / 32] >> (i % 32) & 1;
    n += b;
    if (has) has[i] = b;
  }
  return n;
}
static int SDLCALL unlocker(
    void *u) { /* unlocking takes a while, and the game would stand still */
  (void)u;
  for (;;) {
    for (int i = 0; i < MOST; i++)
      if (wanted[i] && !done[i]) {
        const int n = SDL_GetAtomicInt(&answered);
        done[i] = true;
        answers[n].trophy = i;
        answers[n].platinum =
            -1; /* one that fails is tried again at the next start */
        answers[n].result =
            sceNpTrophyUnlockTrophy(context, handle, i, &answers[n].platinum);
        answers[n].have = unlocked(NULL);
        SDL_SetAtomicInt(&answered, n + 1);
      }
    SDL_WaitSemaphore(news);
  }
}
static void report(void) {
  static int told;
  for (const int n = SDL_GetAtomicInt(&answered); told < n; told++) {
    const int r = answers[told].result;
    if (r < 0) {
      refused = true;
      wf_log("warning: the system refused trophy %d (%08x)",
             answers[told].trophy, (unsigned)r);
      continue;
    }
    wf_log("trophy %d: unlocked%s, the system has %d of %u now",
           answers[told].trophy,
           answers[told].platinum >= 0 ? " with the platinum one" : "",
           answers[told].have, (unsigned)listed);
  }
}

static bool failed(const char *what, int r) {
  if (r >= 0) return false;
  wf_log("trophies: none, %s (%08x)", what, (unsigned)r);
  return true;
}
static bool begin(void) {
  static const CommId id = {.name = "KMCD00001"};
  static const u8 signature[160] = {
      0xb9, 0xdd, 0xe1, 0x3b, 0x01, 0x00}; /* only its beginning is looked at */
  if (failed("their module does not load",
             sceSysmoduleLoadModule(SCE_SYSMODULE_NP_TROPHY)) ||
      failed("their module does not start", sceNpTrophyInit(NULL)))
    return false;
  if (failed(
          "they need the plugin NoTrpDrm, and system software 3.60, 3.65, 3.67 or 3.68",
          sceNpTrophyCreateContext(&context, &id, signature, 0)))
    return false;
  static SetupParam p;
  memset(&p, 0, sizeof p);
  _sceCommonDialogSetMagicNumber(&p.common);
  p.sdk = PSP2_SDK_VERSION;
  p.context = context;
  return !failed("the system does not begin with their list",
                 sceNpTrophySetupDialogInit(&p));
}
static bool ready(void) { /* the window of the system has closed */
  SetupResult s = {0};
  int r = sceNpTrophySetupDialogGetResult(&s);
  sceNpTrophySetupDialogTerm();
  if (r >= 0 && s.result)
    r = s.result < 0 ? s.result : -1; /* 1: the player closed it */
  if (failed("the system did not take their list", r) ||
      failed("no handle", sceNpTrophyCreateHandle(&handle)))
    return false;
  const int have = unlocked(done);
  if (failed("the system does not say which ones it has", have)) return false;
  news = SDL_CreateSemaphore(0);
  SDL_Thread *t = news ? SDL_CreateThread(unlocker, "trophies", NULL) : NULL;
  if (!t) return false;
  SDL_DetachThread(t);
  wf_log("trophies: ready, the system has %d of %u", have, (unsigned)listed);
  return true;
}
/* Once for each picture. At the start the system gets its list ready and shows
 * that in a window. True: it draws into the picture. */
bool trophy_frame(void) {
  if (state == NEW) state = begin() ? SETUP : NONE;
  if (state == READY) report();
  if (state != SETUP) return false;
  if (sceNpTrophySetupDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING)
    return true;
  state = ready() ? READY : NONE;
  return false;
}
/* sys.achieved. The first ones come before there is a picture, and wait until
   the system is ready. False: the game shows its own notice, also once the
   system has refused a trophy. */
bool trophy_earned(int number, const char *id, bool earlier) {
  (void)id;
  (void)earlier;
  if (number + 1 < MOST) wanted[number + 1] = true;
  if (news) SDL_SignalSemaphore(news);
  return state == READY && !refused;
}
