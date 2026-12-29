/* The shader for people and animals, ../shaders/skin_v.cg. The game brings it
   compiled, as skin_v.gxp. If somebody changes the source, those two do not
   belong together any more. Then it is compiled on the console, which needs
   Sony's shader compiler there, the file libshacccg.suprx. That one may not
   come with the game. It is asked only once: what it made is kept in ROOT
   shaders, under a name that changes with the source, and can become the new
   skin_v.gxp. Without any of this the game works too, but the processor has to
   move all people and animals. */
#include "gfx.h"
#include "vita.h"
#include <psp2/gxm.h>
#include <psp2/io/stat.h>
#include <vitashark.h>

static const char SOURCE[] = {
#embed "../shaders/skin_v.cg"
    , 0};
/* the sum of the source that skin_v.gxp was compiled from, as in the name of
 * the file from the console */
enum : u32 { MADE_FROM = 0x59bd0c21 };
static const alignas(16) u8 MADE[] = {
#embed "../shaders/skin_v.gxp"
};

static void said(const char *text, shark_log_level level, int line) {
  if (level != SHARK_LOG_INFO) wf_log("skin_v.cg, line %d: %s", line, text);
}

/* The compiled shader, or NULL with the reason in "why". The caller frees it.
 */
void *skin_shader(int *size, const char **why) {
  u32 sum = 2166136261u;
  for (const char *p = SOURCE; *p; p++)
    sum = (sum ^ (u8)*p) * 16777619u; /* FNV-1a */
  if (sum == MADE_FROM) {
    *size = sizeof MADE;
    return memcpy(malloc(sizeof MADE), MADE, sizeof MADE);
  }
  wf_log("skin_v.cg has changed, and skin_v.gxp is not made from it");
  sceIoMkdir(ROOT "shaders", 0777);
  char path[96];
  snprintf(path, sizeof path, ROOT "shaders/skin_v-%08x.gxp", (unsigned)sum);
  FILE *f = fopen(path, "rb");
  void *gxp = NULL;
  *size = 0;
  if (f) {
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    rewind(f);
    gxp = malloc((size_t)n + 1);
    const bool whole = n > 0 && fread(gxp, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    if (whole && !sceGxmProgramCheck(gxp)) {
      *size = (int)n;
      return gxp;
    }
    wf_log("%s is damaged and will be made again", path);
    free(gxp);
    gxp = NULL;
  }
  if (shark_init(NULL) < 0 &&
      shark_init("ur0:data/external/libshacccg.suprx") < 0) {
    *why = "ur0:data/libshacccg.suprx is not there";
    return NULL;
  }
  uint32_t n = sizeof SOURCE - 1;
  shark_install_log_cb(said);
  const void *made = shark_compile_shader(SOURCE, &n, SHARK_VERTEX_SHADER);
  if (made) {
    gxp = memcpy(malloc(n), made, n);
    *size = (int)n;
  } else
    *why = "libshacccg.suprx could not compile it";
  shark_clear_output();
  if (!gxp) return NULL;
  f = fopen(path, "wb");
  const bool kept = f && fwrite(gxp, 1, n, f) == n;
  if (f && (fclose(f) || !kept)) remove(path);
  wf_log("skin_v.cg compiled, %u bytes%s %s", (unsigned)n,
         kept ? ", kept as" : "; could not write", path);
  return gxp;
}