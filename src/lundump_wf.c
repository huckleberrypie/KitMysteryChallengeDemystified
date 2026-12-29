/* Replaces lundump.c of Lua 5.1.5.
   The game's bytecode is stock 5.1 with 4-byte sizes, and its numbers are 20.12
   fixed point (int32 / 4096). They become doubles here, so the rest of the VM
   is unmodified Lua. */
#include <string.h>
#define lundump_c
#define LUA_CORE
#include "lua.h"
#include "ldebug.h"
#include "ldo.h"
#include "lfunc.h"
#include "lmem.h"
#include "lobject.h"
#include "lstring.h"
#include "lundump.h"
#include "lzio.h"

typedef struct {
  lua_State *L;
  ZIO *Z;
  Mbuffer *b;
  const char *name;
} LoadState;

void (*lundump_text)(const char *s);

static void bad(LoadState *S, const char *why) {
  luaO_pushfstring(S->L, "%s: %s in precompiled chunk", S->name, why);
  luaD_throw(S->L, LUA_ERRSYNTAX);
}
static void block(LoadState *S, void *b, size_t n) {
  if (luaZ_read(S->Z, b, n) != 0) bad(S, "unexpected end");
}
static int byte(LoadState *S) {
  unsigned char c;
  block(S, &c, 1);
  return c;
}
static unsigned u32le(LoadState *S) {
  unsigned char c[4];
  block(S, c, 4);
  return (unsigned)c[0] | (unsigned)c[1] << 8 | (unsigned)c[2] << 16 |
         (unsigned)c[3] << 24;
}
static int integer(LoadState *S) {
  int x = (int)u32le(S);
  if (x < 0) bad(S, "bad integer");
  return x;
}
static TString *string(LoadState *S) {
  unsigned n = u32le(S);
  char *s;
  if (n == 0) return NULL;
  if (n > 1u << 24) bad(S, "bad string");
  s = luaZ_openspace(S->L, S->b, n);
  block(S, s, n);
  return luaS_newlstr(S->L, s, n - 1);
}

static Proto *function(LoadState *S, TString *parent) {
  Proto *f;
  int i, n;
  lua_State *L = S->L;
  if (++L->nCcalls > LUAI_MAXCCALLS) bad(S, "code too deep");
  f = luaF_newproto(L);
  setptvalue2s(L, L->top, f);
  incr_top(L);
  f->source = string(S);
  if (f->source == NULL) f->source = parent;
  f->linedefined = integer(S);
  f->lastlinedefined = integer(S);
  f->nups = (lu_byte)byte(S);
  f->numparams = (lu_byte)byte(S);
  f->is_vararg = (lu_byte)byte(S);
  f->maxstacksize = (lu_byte)byte(S);
  n = integer(S);
  f->code = luaM_newvector(L, n, Instruction);
  f->sizecode = n;
  for (i = 0; i < n; i++) f->code[i] = u32le(S);
  n = integer(S);
  f->k = luaM_newvector(L, n, TValue);
  f->sizek = n;
  for (i = 0; i < n; i++) setnilvalue(&f->k[i]);
  for (i = 0; i < n; i++) {
    TValue *o = &f->k[i];
    int t = byte(S);
    switch (t) {
      case LUA_TNIL:
        setnilvalue(o);
        break;
      case LUA_TBOOLEAN:
        setbvalue(o, byte(S) != 0);
        break;
      case LUA_TNUMBER:
        setnvalue(o, (double)(int)u32le(S) / 4096.0);
        break;
      case LUA_TSTRING:
        setsvalue2n(L, o, string(S));
        if (lundump_text) lundump_text(svalue(o));
        break;
      default:
        bad(S, "bad constant");
    }
  }
  n = integer(S);
  f->p = luaM_newvector(L, n, Proto *);
  f->sizep = n;
  for (i = 0; i < n; i++) f->p[i] = NULL;
  for (i = 0; i < n; i++) f->p[i] = function(S, f->source);
  n = integer(S);
  f->lineinfo = luaM_newvector(L, n, int);
  f->sizelineinfo = n;
  for (i = 0; i < n; i++) f->lineinfo[i] = (int)u32le(S);
  n = integer(S);
  f->locvars = luaM_newvector(L, n, LocVar);
  f->sizelocvars = n;
  for (i = 0; i < n; i++) f->locvars[i].varname = NULL;
  for (i = 0; i < n; i++) {
    f->locvars[i].varname = string(S);
    f->locvars[i].startpc = integer(S);
    f->locvars[i].endpc = integer(S);
  }
  n = integer(S);
  f->upvalues = luaM_newvector(L, n, TString *);
  f->sizeupvalues = n;
  for (i = 0; i < n; i++) f->upvalues[i] = NULL;
  for (i = 0; i < n; i++) f->upvalues[i] = string(S);
  if (!luaG_checkcode(f)) bad(S, "bad code");
  L->top--;
  L->nCcalls--;
  return f;
}

Proto *luaU_undump(lua_State *L, ZIO *Z, Mbuffer *buff, const char *name) {
  static const char want[LUAC_HEADERSIZE] = {0x1b, 'L', 'u', 'a', 0x51, 0,
                                             1,    4,   4,   4,   4,    0};
  LoadState S;
  char h[LUAC_HEADERSIZE];
  S.name = *name == '@' || *name == '=' ? name + 1
           : *name == LUA_SIGNATURE[0]  ? "binary string"
                                        : name;
  S.L = L;
  S.Z = Z;
  S.b = buff;
  block(&S, h, sizeof h);
  if (memcmp(h, want, sizeof h) != 0) bad(&S, "not a Webfoot header");
  return function(&S, luaS_newliteral(L, "=?"));
}

/* Only ldump.c uses this, and dumping is not supported here. */
void luaU_header(char *h) { memset(h, 0, LUAC_HEADERSIZE); }
