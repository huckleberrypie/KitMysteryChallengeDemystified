/* The profiler, see prof.h.

   Measuring   every frame gets a record. prof_switch() adds the time since the
   last call to the part that was at work until then. Graphics    gfx.c asks the
   graphics chip for its time. The answers come some frames later and are added
   to the frame they belong to. Showing     ten times in three seconds the
   records of the last second are summed up. In between, the finished picture of
   the numbers is drawn again, so that the profiler does not slow down what it
   measures. */
#include "prof.h"
#include "ui.h"
#include "gui.h"
#include "gfx.h"
#include "sound.h"
#include <SDL3/SDL.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#include <unistd.h>
#endif

static const char *const CPU[P_PARTS] = {
    "other",     "input", "logic",   "scripts", "animation", "scene",
    "interface", "sound", "loading", "disk",    "profiler",  "wait"};
static const char *const GPU[GPU_PARTS] = {"scene", "blur", "smoothing",
                                           "interface", "profiler"};
static const char *gpu_name(int i) {
  return i == GPU_SCENE && sys.whole_window ? "window" : GPU[i];
}

enum { FRAMES = 1024, BARS = 120, PLACES = 64 };
static const float
    SLOW = 25,
    HIGH = 50,
    FRESH = 0.3f; /* ms: a frame that comes one picture late at 60 Hz; a bar of
                     full height. Seconds between two looks at the numbers. */

/* timed: the graphics chip has answered */
typedef struct {
  float ms, cpu[P_PARTS], gpu[GPU_PARTS];
  bool timed;
  u8 place;
  int draws, tris;
  u32 reads, read, written, allocs;
} Frame;
typedef struct {
  char name[64];
  int n, timed, slow;
  double ms, work, gpu;
  float worst;
} Place;
/* of a slow frame */
typedef struct {
  float ms;
  char text[200];
} Story;
static struct {
  int mode;
  Frame *f;
  u32 n; /* the record that is being written is f[n % FRAMES] */
  int part;
  u64 at, began; /* what counts now, and since when; begin of this frame */
  char files[120];
  int nfile;
  Story worst,
      shown; /* files loaded in this frame; the slowest frame of this second of
                the file, and the last slow one for the screen */
  u32 allocs;
  FILE *file;
  u64 second, start;
  u32 since;
  Usage use;
  u64 asked, sound_was;
  double load, sound; /* parts of one processor core */
  View *v;
  float age;
  Place places[PLACES];
  int nplace;
} pr;
static SDL_AtomicInt sound_us;

bool prof_on;
static Frame *frame(u32 i) { return &pr.f[i % FRAMES]; }
int prof_switch(int part) {
  const u64 t = SDL_GetTicksNS();
  const int was = pr.part;
  frame(pr.n)->cpu[was] += (float)((double)(t - pr.at) * 1e-6);
  pr.at = t;
  pr.part = part;
  return was;
}
void prof_disk(size_t n, bool written) {
  if (!prof_on) return;
  Frame *f = frame(pr.n);
  if (written)
    f->written += (u32)n;
  else {
    f->reads++;
    f->read += (u32)n;
  }
}
void prof_loaded(const char *file) {
  if (prof_on && !pr.nfile++) snprintf(pr.files, sizeof pr.files, "%s", file);
}
void prof_sound(u64 ns) { SDL_AddAtomicInt(&sound_us, (int)(ns / 1000)); }

/* ---- what the system knows ---- */

static bool usage(Usage *u) {
  *u = (Usage){-1, -1, -1};
  if (sys.usage) return sys.usage(u);
#ifdef _WIN32
  FILETIME a, b, k, w;
  if (GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &w))
    u->cpu =
        ((double)k.dwLowDateTime + (double)w.dwLowDateTime +
         ((double)k.dwHighDateTime + (double)w.dwHighDateTime) * 4294967296.0) *
        1e-7;
  PROCESS_MEMORY_COUNTERS m;
  if (K32GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m))
    u->ram = (double)m.WorkingSetSize;
#elif defined(__unix__) || defined(__APPLE__)
  struct rusage r;
  if (!getrusage(RUSAGE_SELF, &r))
    u->cpu = (double)(r.ru_utime.tv_sec + r.ru_stime.tv_sec) +
             (double)(r.ru_utime.tv_usec + r.ru_stime.tv_usec) * 1e-6;
  FILE *f = fopen("/proc/self/statm", "r");
  long all, here;
  if (f && fscanf(f, "%ld %ld", &all, &here) == 2)
    u->ram = (double)here * (double)sysconf(_SC_PAGESIZE);
  if (f) fclose(f);
#endif
  return true;
}
static void ask(u64 t) { /* once a second */
  if (pr.asked && t - pr.asked < 1000000000) return;
  const Usage was = pr.use;
  const double s = (double)(t - pr.asked) * 1e-9;
  const u64 us = (u32)SDL_GetAtomicInt(&sound_us);
  usage(&pr.use);
  pr.load = pr.asked && pr.use.cpu >= 0 && was.cpu >= 0
                ? (pr.use.cpu - was.cpu) / s
                : -1;
  pr.sound = pr.asked ? (double)(u32)(us - pr.sound_was) * 1e-6 / s : 0;
  pr.sound_was = us;
  pr.asked = t;
}

/* ---- the last frames together ---- */

/* Everything is a mean of one frame, except for what is read and written: that
 * is for the whole time. */
typedef struct {
  int n, timed, slow;
  float ms, fps, p99, worst, work, gpu_all, cpu[P_PARTS], gpu[GPU_PARTS];
  double draws, tris, allocs, reads, read, written, disk_ms;
} Sum;
static int by_size(const void *a, const void *b) {
  const float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y);
}
static Sum sum_up(u32 first) { /* from this frame to the last finished one */
  static float ms[FRAMES];
  Sum s = {0};
  if (pr.n - first >= FRAMES) first = pr.n - FRAMES + 1;
  for (u32 i = first; i != pr.n; i++) {
    const Frame *f = frame(i);
    ms[s.n++] = f->ms;
    s.ms += f->ms;
    s.slow += f->ms > SLOW;
    s.worst = fmaxf(s.worst, f->ms);
    s.draws += f->draws;
    s.tris += f->tris;
    s.allocs += f->allocs;
    s.reads += f->reads;
    s.read += f->read;
    s.written += f->written;
    for (int k = 0; k < P_PARTS; k++) s.cpu[k] += f->cpu[k];
    if (f->timed) {
      s.timed++;
      for (int k = 0; k < GPU_PARTS; k++) s.gpu[k] += f->gpu[k];
    }
  }
  if (!s.n) return s;
  const float k = 1 / (float)s.n;
  s.disk_ms = s.cpu[P_DISK];
  s.ms *= k;
  s.fps = s.ms > 0 ? 1000 / s.ms : 0;
  s.draws *= k;
  s.tris *= k;
  s.allocs *= k;
  for (int i = 0; i < P_PARTS; i++) {
    s.cpu[i] *= k;
    if (i != P_SWAP) s.work += s.cpu[i];
  }
  for (int i = 0; i < GPU_PARTS; i++) {
    if (s.timed) s.gpu[i] /= (float)s.timed;
    s.gpu_all += s.gpu[i];
  }
  qsort(ms, (size_t)s.n, sizeof *ms, by_size);
  s.p99 = ms[(s.n - 1) * 99 / 100];
  return s;
}
static u32 back(float ms) {
  u32 i = pr.n;
  for (const u32 end = pr.n > FRAMES - 1 ? pr.n - (FRAMES - 1) : 0;
       i != end && ms > 0;)
    ms -= frame(--i)->ms;
  return i;
}

typedef struct {
  const char *name;
  double bytes;
} Bytes;
static int memory(
    Bytes *m) { /* the program as a whole, then what the game knows of */
  int n = 0;
  const Bytes all[] = {{"program", pr.use.ram},
                       {"video", pr.use.video},
                       {"models", (double)dss_bytes},
                       {"textures", (double)gfx_tex_bytes},
                       {"vertices", (double)gfx_buf_bytes},
                       {"sounds", (double)sound_bytes},
                       {"scripts", lua_gc(L0, LUA_GCCOUNT, 0) * 1024.0}};
  for (int i = 0; i < COUNT(all); i++)
    if (all[i].bytes >= 0) m[n++] = all[i];
  return n;
}
static const char *place(void) {
  static char b[64];
  const char *l = screen_layer();
  snprintf(b, sizeof b, "%s%s%s",
           screen_in_game() ? G.area
           : *screen_name() ? screen_name()
                            : "start",
           *l ? "/" : "", l);
  return b;
}
const char *prof_text(void) {
  static char b[600];
  if (!prof_on) return "the profiler is off";
  const Sum s = sum_up(back(1000));
  size_t n = (size_t)snprintf(
      b, sizeof b, "%s: %d frames, %.2f ms, 99 %% %.2f, longest %.2f; cpu %.2f",
      place(), s.n, s.ms, s.p99, s.worst, s.work);
  for (int i = 0; i < P_PARTS; i++)
    if (s.cpu[i] >= 0.005f)
      n += (size_t)snprintf(b + n, sizeof b - n, " %s %.2f", CPU[i], s.cpu[i]);
  n += (size_t)snprintf(b + n, sizeof b - n, "; gpu %.2f", s.gpu_all);
  for (int i = 0; i < GPU_PARTS; i++)
    if (s.gpu[i] >= 0.005f)
      n += (size_t)snprintf(b + n, sizeof b - n, " %s %.2f", gpu_name(i),
                            s.gpu[i]);
  n += (size_t)snprintf(b + n, sizeof b - n, "; %.0f draws %.0f triangles",
                        s.draws, s.tris);
  if (pr.load >= 0)
    n += (size_t)snprintf(b + n, sizeof b - n, "; load %.0f %%", pr.load * 100);
  if (pr.use.ram >= 0)
    snprintf(b + n, sizeof b - n, "; %.1f MB", pr.use.ram / (1 << 20));
  return b;
}

/* ---- the file ---- */

static void file_begin(void) {
  char p[1100];
  snprintf(p, sizeof p, "%sprofile.csv", slot_path(-1));
  pr.file = fopen(p, "wb");
  if (!pr.file) {
    wf_log("warning: %s cannot be written, so the profiler has no file", p);
    return;
  }
  wf_log("profiler: %s", p);
  fprintf(
      pr.file,
      "second,place,frames,fps,frame_ms,frame_ms_99,frame_ms_longest,slow_frames,cpu_ms");
  for (int i = 0; i < P_PARTS; i++) fprintf(pr.file, ",cpu_%s_ms", CPU[i]);
  fprintf(pr.file, ",gpu_ms");
  for (int i = 0; i < GPU_PARTS; i++)
    fprintf(pr.file, ",gpu_%s_ms", gpu_name(i));
  fprintf(
      pr.file,
      ",cpu_load_percent,sound_load_percent,program_mb,video_mb,models_mb,textures_mb,vertices_mb,sounds_mb,scripts_mb,draws,triangles,script_allocations,disk_reads,disk_read_kb,disk_read_ms,disk_written_kb,longest_frame\n");
}
static void file_second(u64 t) {
  const Sum s = sum_up(pr.since);
  const double mb = 1 << 20;
  if (!s.n) return;
  fprintf(pr.file, "%.1f,%s,%d,%.1f,%.2f,%.2f,%.2f,%d,%.2f",
          (double)(t - pr.start) * 1e-9, place(), s.n, s.fps, s.ms, s.p99,
          s.worst, s.slow, s.work);
  for (int i = 0; i < P_PARTS; i++) fprintf(pr.file, ",%.3f", s.cpu[i]);
  if (s.timed) {
    fprintf(pr.file, ",%.2f", s.gpu_all);
    for (int i = 0; i < GPU_PARTS; i++) fprintf(pr.file, ",%.3f", s.gpu[i]);
  } else
    for (int i = 0; i <= GPU_PARTS; i++) fputc(',', pr.file);
  if (pr.load >= 0)
    fprintf(pr.file, ",%.1f", pr.load * 100);
  else
    fputc(',', pr.file);
  fprintf(pr.file, ",%.1f", pr.sound * 100);
  for (int i = 0; i < 2; i++) {
    const double v = i ? pr.use.video : pr.use.ram;
    if (v >= 0)
      fprintf(pr.file, ",%.1f", v / mb);
    else
      fputc(',', pr.file);
  }
  fprintf(
      pr.file,
      ",%.2f,%.2f,%.2f,%.2f,%.2f,%.0f,%.0f,%.0f,%.0f,%.1f,%.2f,%.1f,\"%s\"\n",
      (double)dss_bytes / mb, (double)gfx_tex_bytes / mb,
      (double)gfx_buf_bytes / mb, (double)sound_bytes / mb,
      lua_gc(L0, LUA_GCCOUNT, 0) / 1024.0, s.draws, s.tris, s.allocs, s.reads,
      s.read / 1024, s.disk_ms, s.written / 1024, pr.worst.text);
  fflush(pr.file); /* a console ends the program without asking */
}

/* ---- once a frame ---- */

static void tell(Story *o,
                 const Frame *f) { /* "48.2 ms: loading 30.1, disk 9.0;
                                      areas/attic/attic.dss and 12 more" */
  size_t n = (size_t)snprintf(o->text, sizeof o->text, "%.1f ms:", f->ms);
  bool told[P_PARTS] = {0};
  o->ms = f->ms;
  for (int k = 0; k < 3; k++) {
    int m = -1;
    for (int i = 0; i < P_PARTS; i++)
      if (!told[i] && (m < 0 || f->cpu[i] > f->cpu[m])) m = i;
    told[m] = true;
    if (f->cpu[m] >= 0.05f)
      n += (size_t)snprintf(o->text + n, sizeof o->text - n, "%s %s %.1f",
                            k ? "," : "", CPU[m], f->cpu[m]);
  }
  if (pr.nfile)
    n += (size_t)snprintf(o->text + n, sizeof o->text - n, "; %s", pr.files);
  if (pr.nfile > 1)
    snprintf(o->text + n, sizeof o->text - n, " and %d more", pr.nfile - 1);
}
static int place_number(void) {
  const char *p = place();
  static int last;
  if (last < pr.nplace && !strcmp(pr.places[last].name, p)) return last;
  for (int i = 0; i < pr.nplace; i++)
    if (!strcmp(pr.places[i].name, p)) return last = i;
  /* the last one takes the rest */
  if (pr.nplace < PLACES) {
    Place *n = &pr.places[pr.nplace++];
    *n = (Place){0};
    snprintf(n->name, sizeof n->name, "%s", p);
  }
  return last = pr.nplace - 1;
}
static void tell_places(void) {
  for (int i = 0; i < pr.nplace; i++) {
    const Place *p = &pr.places[i];
    if (p->n)
      wf_log(
          "profile: %-28s %6d frames  %6.2f ms  cpu %6.2f  gpu %6.2f  longest %7.1f  %d slow",
          p->name, p->n, p->ms / p->n, p->work / p->n,
          p->timed ? p->gpu / p->timed : 0, p->worst, p->slow);
  }
}
static void change(int mode) {
  const bool file = mode & PROF_FILE;
  pr.mode = mode;
  if (pr.file && !file)
    file_second(SDL_GetTicksNS()); /* what is left of the last second */
  if (mode && !prof_on) {
    pr.f = calloc(FRAMES, sizeof *pr.f);
    pr.n = pr.since = 0;
    pr.part = P_OTHER;
    pr.at = pr.began = pr.start = pr.second = SDL_GetTicksNS();
    pr.asked = 0;
    pr.allocs = script_allocs;
    pr.worst = pr.shown = (Story){0};
    pr.nplace = 0;
    pr.nfile = 0;
    gfx_clocks(true, sys.whole_window);
    prof_on = true;
  } else if (!mode && prof_on) {
    tell_places();
    prof_on = false;
    gfx_clocks(false, false);
    free(pr.f);
    pr.f = NULL;
  }
  if (file && !pr.file) {
    file_begin();
    pr.since = pr.n;
    pr.second = SDL_GetTicksNS();
  } else if (!file && pr.file) {
    fclose(pr.file);
    pr.file = NULL;
  }
  if (!(mode & PROF_SCREEN)) prof_forget();
}
void prof_frame(void) {
  const int mode = opt.given_profiler ? opt.given_profiler - 1 : opt.profiler;
  if (mode != pr.mode) change(mode);
  if (!prof_on) return;
  prof_switch(P_PROFILER);
  const u64 t = pr.at;
  Frame *f = frame(pr.n);
  f->ms = (float)((double)(t - pr.began) * 1e-6);
  pr.began = t;
  f->draws = gfx_draws;
  f->tris = gfx_tris;
  f->allocs = script_allocs - pr.allocs;
  pr.allocs = script_allocs;
  f->place = (u8)place_number();
  float ms;
  u32 ago;
  for (int part; (part = gfx_clock_answer(&ms, &ago)) >= 0;)
    if (ago && ago <= pr.n + 1 && ago < FRAMES) {
      Frame *g = frame(pr.n + 1 - ago);
      Place *p = &pr.places[g->place];
      g->gpu[part] += ms;
      p->gpu += ms;
      if (!g->timed) {
        g->timed = true;
        p->timed++;
      }
    }
  Place *p = &pr.places[f->place];
  p->n++;
  p->ms += f->ms;
  p->slow += f->ms > SLOW;
  p->worst = fmaxf(p->worst, f->ms);
  for (int i = 0; i < P_PARTS; i++)
    if (i != P_SWAP) p->work += f->cpu[i];
  if (f->ms > pr.worst.ms) tell(&pr.worst, f);
  if (f->ms > SLOW) tell(&pr.shown, f);
  pr.nfile = 0;
  ask(t);
  *frame(++pr.n) = (Frame){0};
  if (pr.file && t - pr.second >= 1000000000) {
    file_second(t);
    pr.second = t;
    pr.since = pr.n;
    pr.worst.ms = 0;
  }
  prof_switch(P_OTHER);
}

/* ---- on the screen ---- */

static void number(const char *k, double v) {
  lua_pushnumber(L0, v);
  lua_setfield(L0, -2, k);
}
static void list(
    const char *k, int n, const char *const *names,
    const float *v) { /* { { name = "scripts", value = 0.4 }, ... } */
  lua_createtable(L0, n, 0);
  for (int i = 0; i < n; i++) {
    lua_newtable(L0);
    lua_pushstring(L0, names[i]);
    lua_setfield(L0, -2, "name");
    number("value", v[i]);
    lua_rawseti(L0, -2, i + 1);
  }
  lua_setfield(L0, -2, k);
}
static void bars(const char *k,
                 bool work) { /* for <graph>: one letter for each frame */
  char b[BARS + 1];
  for (int i = 0; i < BARS; i++) {
    float v = 0;
    if (pr.n + (u32)i >= BARS) {
      const Frame *f = frame(pr.n + (u32)i - BARS);
      v = f->ms;
      if (work) {
        v = 0;
        for (int j = 0; j < P_PARTS; j++)
          if (j != P_SWAP) v += f->cpu[j];
      }
    }
    b[i] = (char)(' ' + (int)(clampf(v / HIGH, 0, 1) * ('~' - ' ') + 0.5f));
  }
  b[BARS] = 0;
  lua_pushstring(L0, b);
  lua_setfield(L0, -2, k);
}
static void publish(void) {
  const Sum s = sum_up(back(1000));
  Bytes m[8];
  const int nm = memory(m);
  const char *names[P_PARTS];
  float v[P_PARTS];
  gui_push_host(L0);
  lua_newtable(L0);
  number("fps", s.fps);
  number("frame", s.ms);
  number("p99", s.p99);
  number("longest", s.worst);
  number("slow", s.slow);
  number("work", s.work);
  number("gpu_work", s.timed ? s.gpu_all : -1);
  number("load", pr.load);
  number("sound", pr.sound);
  number("draws", s.draws);
  number("triangles", s.tris);
  number("textures", gfx_ntex);
  number("allocations", s.allocs);
  number("reads", s.reads);
  number("read", s.read);
  number("read_ms", s.disk_ms);
  number("written", s.written);
  number("high", HIGH);
  lua_pushstring(L0, place());
  lua_setfield(L0, -2, "place");
  lua_pushstring(L0, pr.shown.text);
  lua_setfield(L0, -2, "story");
  lua_pushboolean(L0, pr.file != NULL);
  lua_setfield(L0, -2, "file");
  list("cpu", P_PARTS, CPU, s.cpu);
  int n = 0;
  for (int i = 0; i < GPU_PARTS; i++)
    if (!sys.whole_window || i <= GPU_BLUR) {
      names[n] = gpu_name(i);
      v[n++] = s.gpu[i];
    }
  list("gpu", s.timed ? n : 0, names, v);
  for (int i = 0; i < nm; i++) {
    names[i] = m[i].name;
    v[i] = (float)(m[i].bytes / (1 << 20));
  }
  list("memory", nm, names, v);
  bars("frames", false);
  bars("busy", true);
  lua_setfield(L0, -2, "profile");
  lua_pop(L0, 1);
}
void prof_forget(void) {
  if (pr.v) gui_close(pr.v);
  pr.v = NULL;
  pr.age = 0;
}
void prof_draw(float dt) {
  if (!(pr.mode & PROF_SCREEN)) return;
  const int was = prof(P_PROFILER);
  gfx_clock(GPU_PROFILER);
  if (!pr.v && !(pr.v = gui_open("profiler"))) {
    wf_log("warning: ui/screens/profiler.xml is missing");
    opt.given_profiler = 1 + (pr.mode & ~PROF_SCREEN);
    prof(was);
    return;
  }
  if ((pr.age -= dt) <= 0 || !gfx_2d_again()) {
    pr.age = FRESH;
    publish();
    gfx_2d_keep(true);
    gui_draw(pr.v, dt);
    gfx_2d_keep(false);
  }
  prof(was);
}
void prof_quit(void) {
  if (prof_on) change(PROF_OFF);
}
