/* The channel to RecompLauncher, for the achievements. It is written from the
   public description of the channel (SPEC.md of
   https://github.com/elripalda/RecompAchievements), and nothing of the library
   there is in it.

   The launcher starts the game with RL_SESSION: the name of a pipe on Windows,
   the path of a socket elsewhere. Both sides write lines with one JSON object
   each. The game says what was achieved. The only line from the other side that
   matters here is "quiet": the launcher shows the notices, so the game does
   not. All of it happens in a thread, because the launcher may be slow, or
   gone. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <unistd.h>
#else
#define NO_CHANNEL
#endif
#include "launcher.h"
#include <SDL3/SDL.h>
#ifndef KIT_VERSION
#define KIT_VERSION "0.0.0"
#endif

/* ---- the pipe or the socket ---- */

#ifdef _WIN32
typedef HANDLE Link;
static const Link NONE = INVALID_HANDLE_VALUE;
static Link link_open(const char *name) {
  return CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                     SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);
}
static void link_close(Link l) { CloseHandle(l); }
static bool link_write(Link l, const char *s, size_t n) {
  for (DWORD k; n; s += k, n -= k)
    if (!WriteFile(l, s, (DWORD)n, &k, NULL) || !k) return false;
  return true;
}
static int link_read(Link l, char *o,
                     size_t cap) { /* what is there, without waiting; -1: the
                                      other side is gone */
  DWORD k = 0;
  if (!PeekNamedPipe(l, NULL, 0, NULL, &k, NULL)) return -1;
  if (!k) return 0;
  return ReadFile(l, o, k < cap ? k : (DWORD)cap, &k, NULL) ? (int)k : -1;
}
#elif !defined(NO_CHANNEL)
typedef int Link;
enum { NONE = -1 };
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static Link link_open(const char *name) {
  struct sockaddr_un a = {.sun_family = AF_UNIX};
  if (strlen(name) >= sizeof a.sun_path) return NONE;
  strcpy(a.sun_path, name);
  const int l = socket(AF_UNIX, SOCK_STREAM, 0);
  if (l < 0) return NONE;
#ifdef SO_NOSIGPIPE
  setsockopt(l, SOL_SOCKET, SO_NOSIGPIPE, &(int){1},
             sizeof(int)); /* a socket that is gone must not end the game */
#endif
  if (connect(l, (struct sockaddr *)&a, sizeof a)) {
    close(l);
    return NONE;
  }
  return l;
}
static void link_close(Link l) { close(l); }
static bool link_write(Link l, const char *s, size_t n) {
  for (ssize_t k; n; s += k, n -= (size_t)k)
    if ((k = send(l, s, n, MSG_NOSIGNAL)) <= 0) return false;
  return true;
}
static int link_read(Link l, char *o, size_t cap) {
  struct pollfd p = {.fd = l, .events = POLLIN};
  if (poll(&p, 1, 0) <= 0) return 0;
  const ssize_t k = read(l, o, cap);
  return k > 0 ? (int)k : -1;
}
#endif

/* ---- the lines ---- */

static struct {
  const char *name;
  SDL_Mutex *lock;
  SDL_Condition *news;
  bool on, quit, over, quiet;
  char *text;
  size_t n; /* lines that still have to be sent */
} la;

#ifndef NO_CHANNEL
/* {"t":"quiet"}, with or without spaces */
static bool is_quiet(const char *s) {
  const char *p = strstr(s, "\"t\"");
  if (!p) return false;
  p += 3;
  p += strspn(p, " \t:");
  return !strncmp(p, "\"quiet\"", 7);
}
static bool hear(
    Link l) { /* false: the other side is gone. Of a long line, such as the list
                 of achievements, the beginning is enough. */
  static char line[128];
  static size_t n;
  char b[1024];
  int k;
  while ((k = link_read(l, b, sizeof b)) > 0)
    for (int i = 0; i < k; i++) {
      if (b[i] != '\n') {
        if (n + 1 < sizeof line) line[n++] = b[i];
        continue;
      }
      line[n] = 0;
      n = 0;
      if (is_quiet(line)) {
        SDL_LockMutex(la.lock);
        la.quiet = true;
        SDL_UnlockMutex(la.lock);
      }
    }
  if (k < 0) n = 0;
  return k >= 0;
}
static int SDLCALL talk(void *u) {
  static const char HELLO[] =
      "{\"t\":\"hello\",\"sdk\":\"kit-mystery " KIT_VERSION
      "\",\"console\":\"\",\"memory\":false,\"game\":\"kit-mystery-challenge-demystified\",\"version\":\"" KIT_VERSION
      "\"}\n";
  (void)u;
  Link l = NONE;
  SDL_LockMutex(la.lock);
  for (;;) { /* locked, except while it reads or writes. It does not write into
                the log, which belongs to the main thread. */
    if (l == NONE) {
      SDL_UnlockMutex(la.lock);
      l = link_open(la.name);
      if (l != NONE && !link_write(l, HELLO, sizeof HELLO - 1)) {
        link_close(l);
        l = NONE;
      }
      SDL_LockMutex(la.lock);
    }
    bool fine = true;
    if (l != NONE) {
      const size_t n = la.n;
      char *s = n ? SDL_malloc(n) : NULL;
      if (s) memcpy(s, la.text, n); /* new lines can be added in the meantime */
      SDL_UnlockMutex(la.lock);
      fine = hear(l) && (!s || link_write(l, s, n));
      SDL_LockMutex(la.lock);
      /* otherwise all of them go again. The launcher does not mind a line that
       * comes twice. */
      if (fine && s) {
        la.n -= n;
        memmove(la.text, la.text + n, la.n);
      }
      SDL_free(s);
    }
    if (!fine) {
      link_close(l);
      l = NONE;
      la.quiet = false;
    }
    if (la.quit && (!la.n || l == NONE)) break;
    if (!(fine && la.n))
      SDL_WaitConditionTimeout(la.news, la.lock, l == NONE ? 2000 : 250);
  }
  if (l != NONE) link_close(l);
  la.over = true;
  SDL_BroadcastCondition(la.news);
  SDL_UnlockMutex(la.lock);
  return 0;
}
#endif
static void say(const char *line) {
  if (!la.on) return;
  SDL_LockMutex(la.lock);
  const size_t l = strlen(line);
  char *t = la.n < 1 << 16 ? SDL_realloc(la.text, la.n + l) : NULL;
  if (t) {
    la.text = t;
    memcpy(t + la.n, line, l);
    la.n += l;
  }
  SDL_SignalCondition(la.news);
  SDL_UnlockMutex(la.lock);
}
static unsigned frame(void) { return (unsigned)(SDL_GetTicks() * 60 / 1000); }

void launcher_start(void) {
#ifndef NO_CHANNEL
  la.name = SDL_getenv("RL_SESSION");
  if (!la.name || !*la.name) return;
  la.lock = SDL_CreateMutex();
  la.news = SDL_CreateCondition();
  la.on = la.lock && la.news;
  SDL_Thread *t = la.on ? SDL_CreateThread(talk, "launcher", NULL) : NULL;
  if (t)
    SDL_DetachThread(t);
  else
    la.on = false;
  if (la.on) wf_log("RecompLauncher hears of achievements");
#endif
}
bool launcher_event(const char *id, bool earlier) {
  char b[160];
  if (!la.on) return false;
  snprintf(b, sizeof b, "{\"t\":\"event\",\"name\":\"%s\",\"frame\":%u%s}\n",
           id, frame(), earlier ? ",\"earlier\":true" : "");
  say(b);
  SDL_LockMutex(la.lock);
  const bool quiet = la.quiet;
  SDL_UnlockMutex(la.lock);
  return quiet;
}
void launcher_save_loaded(void) {
  char b[80];
  snprintf(b, sizeof b, "{\"t\":\"save_loaded\",\"frame\":%u}\n", frame());
  say(b);
}
void launcher_casual(const char *reason) {
  static bool said;
  char b[120];
  if (said) return;
  said = la.on;
  snprintf(b, sizeof b, "{\"t\":\"casual\",\"reason\":\"%s\"}\n", reason);
  say(b);
}
void launcher_quit(void) {
  if (!la.on) return;
  SDL_LockMutex(la.lock);
  la.quit = true;
  SDL_SignalCondition(la.news);
  const Uint64 end = SDL_GetTicks() + 500;
  while (!la.over && SDL_GetTicks() < end)
    SDL_WaitConditionTimeout(la.news, la.lock, 100);
  SDL_UnlockMutex(la.lock);
  la.on = false;
}
