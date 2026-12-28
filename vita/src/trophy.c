/* The achievements as trophies of the system. Number N of ui/achievements.xml, counted from 0, is trophy N + 1. Trophy 0 is the platinum one, and the system gives
   it by itself. What it reads about them is in TROPHY.TRP, which ../tools/trophies.c makes from the same file.

   The system takes trophies only from games with a signature of Sony, unless the player has installed the plugin NoTrpDrm. Without it the context cannot be
   created. Then there are no trophies, and the game shows its own notices as on a PC. */
#include "ui.h"
#include "vita.h"
#include <SDL3/SDL.h>
#include <psp2/common_dialog.h>
#include <psp2/sysmodule.h>

/* VitaSDK has these functions, but no header for them. */
typedef struct { char name[12]; } CommId; /* nine letters; behind them 0 and the number of the list, which is 0, too */
typedef struct { int sdk; SceCommonDialogParam common; int context, options; u8 reserved[128]; } SetupParam;
int sceNpTrophyInit(void *options);
int sceNpTrophyCreateContext(int *context, const CommId *id, const u8 signature[160], u64 options);
int sceNpTrophyCreateHandle(int *handle);
int sceNpTrophyDestroyHandle(int handle);
int sceNpTrophyGetTrophyUnlockState(int context, int handle, u32 bits[4], u32 *count);
int sceNpTrophyUnlockTrophy(int context, int handle, int trophy, int *platinum);
int sceNpTrophySetupDialogInit(SetupParam *p);
SceCommonDialogStatus sceNpTrophySetupDialogGetStatus(void);
int sceNpTrophySetupDialogTerm(void);

enum { MOST = 128 };
static enum { NEW, SETUP, READY, NONE } state; static int context;
static bool wanted[MOST]; static SDL_Semaphore *news; /* the main thread sets, the other one reads and says when to look */

static int SDLCALL unlocker(void *u) { /* unlocking takes a while, and the game would stand still */
    (void)u; bool done[MOST] = { 0 }; int h; u32 bits[4] = { 0 }, count = 0; if (sceNpTrophyCreateHandle(&h) < 0) return 0;
    if (sceNpTrophyGetTrophyUnlockState(context, h, bits, &count) >= 0) for (int i = 0; i < MOST; i++) done[i] = bits[i / 32] >> (i % 32) & 1;
    for (;;) {
        for (int i = 0; i < MOST; i++) if (wanted[i] && !done[i]) { int platinum = -1; sceNpTrophyUnlockTrophy(context, h, i, &platinum); done[i] = true; } /* one that fails is tried again at the next start */
        SDL_WaitSemaphore(news);
    }
}
static bool begin(void) {
    static const CommId id = { .name = "KMCD00001" }; static const u8 signature[160] = { 0xb9, 0xdd, 0xe1, 0x3b, 0x01, 0x00 }; /* only its beginning is looked at */
    if (sceSysmoduleLoadModule(SCE_SYSMODULE_NP_TROPHY) < 0 || sceNpTrophyInit(NULL) < 0) return false;
    const int r = sceNpTrophyCreateContext(&context, &id, signature, 0); if (r < 0) { wf_log("trophies: none (%08x). They need the plugin NoTrpDrm.", (unsigned)r); return false; }
    static SetupParam p; memset(&p, 0, sizeof p); _sceCommonDialogSetMagicNumber(&p.common); p.sdk = PSP2_SDK_VERSION; p.context = context; return sceNpTrophySetupDialogInit(&p) >= 0;
}
/* Once for each picture. At the start the system gets its list ready and shows that in a window. True: it draws into the picture. */
bool trophy_frame(void) {
    if (state == NEW) state = begin() ? SETUP : NONE;
    if (state != SETUP) return false;
    if (sceNpTrophySetupDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) return true;
    sceNpTrophySetupDialogTerm(); news = SDL_CreateSemaphore(0); SDL_Thread *t = news ? SDL_CreateThread(unlocker, "trophies", NULL) : NULL; if (t) SDL_DetachThread(t);
    state = t ? READY : NONE; if (t) wf_log("trophies: ready"); return false;
}
/* sys.achieved. The first ones come before there is a picture, and wait until the system is ready. */
bool trophy_earned(int number, const char *id, bool earlier) {
    (void)id; (void)earlier; if (number + 1 < MOST) wanted[number + 1] = true;
    if (news) SDL_SignalSemaphore(news);
    return state == READY;
}
