/* Music and sounds, see sound.h. The songs are patterns of notes and effects in the manner of Impulse Tracker, with ten channels; six more are
   for sounds. SDL asks for the mixed sound in a thread of its own. Files are only read in the main thread, and whatever that thread uses is
   changed between lock() and unlock(). */
#include "sound.h"
#include "xml.h"
#include "prof.h"
#include <SDL3/SDL.h>

enum { RATE = 48000, CHANNELS = 10, SOUNDS = 6, IDS = 256, ORDER = 256, OFF = 255 };

typedef struct { bool there, held; char name[32], file[96]; int rate, loop, n; s16 *pcm; } Sample; /* loop: -1 if there is none; held: SoundLoad wants it to stay; pcm: from -1 to n + 2 */
typedef struct { bool there; char name[32], file[96]; int tempo, speed, norder; u8 order[ORDER]; } Song;
typedef struct { Song songs[IDS]; Sample ins[IDS], sounds[IDS]; float gain; int tap; } Table; /* tap: number of a sound, or -1 */

typedef struct { const Sample *s; u64 pos, step; float l, r, gl, gr, yl, yr; } Voice; /* pos, step: 32.32; l, r: how loud; gl, gr: on the way there; yl, yr: what came out last */
typedef struct { u8 flags, again, note, ins, vol, fx, val; } Cell; /* one entry of a row. Everything but the flags is remembered for later rows. */
typedef enum { STILL, DELAY, VOLUME, DOWN, UP, GLIDE, VIBRATO, RETRIGGER } Run; /* what an effect does in the later ticks of a row */
typedef struct {
    Voice v; Cell c; Run run; int vol, pan, count, slide; double pitch, heard, target; /* 1.0: the sample at its own rate; heard: with the vibrato */
    u8 by_volume, by_pitch, by_ticks; int speed, depth, phase;                         /* the last values of the effects, and the vibrato */
} Channel;
typedef struct { const u8 *d; size_t n, at; bool over; } Reader;

static Table *tab; static char table_file[1200]; static SDL_AudioStream *out; static bool want_out;
static struct { int id; const Song *song; u8 *data; size_t size; Channel ch[CHANNELS]; Reader in; int at, row, rows, tick, tempo, speed, rounds; double left; } mu = { .id = -1 };
static Voice fx[SOUNDS]; static int vol_music = 4, vol_sounds = 7; static bool smooth = true; static float tail_l, tail_r; /* what is left of a note that was cut off */
size_t sound_bytes;

static void lock(void) { if (out) SDL_LockAudioStream(out); }
static void unlock(void) { if (out) SDL_UnlockAudioStream(out); }

/* ---- sounds.xml ---- */

static bool whole(const XmlNode *n, const char *name, int lo, int hi, int *v) { const char *s = xml_get(n, name, ""); char *e; long x = strtol(s, &e, 10); *v = (int)x; return *s && !*e && x >= lo && x <= hi; }
static Table *table_read(void) {
    char err[300]; char *src = (char *)file_load(table_file, NULL); if (!src) { wf_log("warning: %s cannot be read, so there is no sound", table_file); return NULL; }
    XmlDoc *d = xml_parse("sounds.xml", src, err, sizeof err); SDL_free(src); if (!d) { wf_log("warning: %s", err); return NULL; }
    Table *t = calloc(1, sizeof *t); int bad = 0; t->gain = 1; t->tap = -1;
#define WRONG(...) (snprintf(err, sizeof err, __VA_ARGS__), wf_log("warning: sounds.xml:%d: %s", n->line, err), bad++)
    for (const XmlNode *n = d->root->child; n; n = n->next) {
        const bool song = !strcmp(n->name, "song"), ins = !strcmp(n->name, "instrument"); int id, x;
        if (!strcmp(n->name, "output")) { t->gain = (float)SDL_atof(xml_get(n, "gain", "")); if (!(t->gain > 0 && t->gain <= 4)) WRONG("gain has to be above 0, up to 4"); continue; }
        if (!strcmp(n->name, "tap")) { if (!whole(n, "sound", 0, IDS - 1, &t->tap)) WRONG("sound has to be the number of a sound"); continue; }
        if (!song && !ins && strcmp(n->name, "sound")) { WRONG("<output>, <tap>, <song>, <instrument> and <sound> belong here, not <%s>", n->name); continue; }
        for (int i = 0; i < n->nattr; i++) { char k[48]; snprintf(k, sizeof k, " %s ", n->attr[i].name); if (!strstr(song ? " id name file tempo speed order " : " id name file rate loop ", k)) WRONG("<%s> has no %s", n->name, n->attr[i].name); }
        if (!whole(n, "id", 0, IDS - 1, &id)) { WRONG("id has to be a number from 0 to %d", IDS - 1); continue; }
        const char *file = xml_get(n, "file", ""); if (!*file || strlen(file) > 95) { WRONG("file is missing or too long"); continue; }
        if (song) {
            Song *s = &t->songs[id]; if (s->there) WRONG("there are two songs %d", id);
            s->there = true; snprintf(s->file, sizeof s->file, "%s", file); snprintf(s->name, sizeof s->name, "%s", xml_get(n, "name", ""));
            if (!whole(n, "tempo", 16, 1000, &s->tempo)) WRONG("tempo has to be from 16 to 1000");
            if (!whole(n, "speed", 1, 255, &s->speed)) WRONG("speed has to be from 1 to 255");
            const char *p = xml_get(n, "order", ""); for (char *e; *p && s->norder < ORDER; p = e) { long v = strtol(p, &e, 10); if (e == p || v < 0 || v > 254) { s->norder = 0; break; } s->order[s->norder++] = (u8)v; e += strspn(e, " \t\r\n"); }
            if (!s->norder || s->norder == ORDER) WRONG("order has to be 1 to %d numbers from 0 to 254", ORDER - 1);
        } else {
            Sample *s = ins ? &t->ins[id] : &t->sounds[id]; if (s->there) WRONG("there are two of <%s> %d", n->name, id);
            s->there = true; snprintf(s->file, sizeof s->file, "%s", file); snprintf(s->name, sizeof s->name, "%s", xml_get(n, "name", ""));
            if (!whole(n, "rate", 1000, 192000, &s->rate)) WRONG("rate has to be from 1000 to 192000");
            s->loop = -1; if (xml_attr(n, "loop")) { if (whole(n, "loop", 0, 1 << 28, &x)) s->loop = x; else WRONG("loop has to be the number of a sample"); }
        }
    }
    xml_free(d); if (bad) { free(t); return NULL; }
    return t;
}

/* ---- files ---- */

/* IMA ADPCM: a header with the first value and the step, then 4 bits for each sample, the lower half of a byte first */
static s16 *adpcm(const u8 *d, size_t size, int loop, int *count) {
    static const s16 STEP[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
        724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
    static const s8 NEXT[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
    if (size < 5 || size > 1 << 26) return NULL;
    const int n = (int)(size - 4) * 2; s16 *o = malloc(((size_t)n + 4) * sizeof *o); if (!o) return NULL;
    int v = (s16)(d[0] | d[1] << 8), k = d[2] > 88 ? 88 : d[2]; o[0] = 0; o++;
    for (int i = 0; i < n; i++) {
        int c = d[4 + i / 2] >> (i & 1) * 4 & 15, s = STEP[k], x = s >> 3; if (c & 4) x += s; if (c & 2) x += s >> 1; if (c & 1) x += s >> 2;
        v = clampi(c & 8 ? v - x : v + x, -32767, 32767); k = clampi(k + NEXT[c & 7], 0, 88); o[i] = (s16)v;
    }
    for (int i = 0; i < 3; i++) o[n + i] = loop >= 0 && loop < n ? o[loop + i % (n - loop)] : 0; /* the curve between two samples also needs their neighbours */
    *count = n; return o;
}
static bool sample_load(Sample *s) {
    if (!s->there) return false;
    if (s->pcm) return true;
    size_t size; int n = 0; u8 *d = vfs_read(s->file, &size); s16 *p = d ? adpcm(d, size, s->loop, &n) : NULL; SDL_free(d); if (!p) { wf_log("warning: %s is %s", s->file, d ? "damaged" : "missing"); return false; }
    if (s->loop >= n) { wf_log("warning: %s is shorter than its loop says", s->file); s->loop = -1; }
    lock(); s->n = n; s->pcm = p; unlock(); sound_bytes += (size_t)n * sizeof *p; return true;
}
static void sample_free(Sample *s) { if (!s->pcm) return; free(s->pcm - 1); s->pcm = NULL; sound_bytes -= (size_t)s->n * sizeof(s16); }

/* ---- the mixer ---- */

static void cut(Voice *v) { if (v->s && smooth) { tail_l += v->yl; tail_r += v->yr; } v->s = NULL; } /* fades out quickly instead of a click */
static void start(Voice *v, const Sample *s) { cut(v); if (!s->pcm) return; v->s = s; v->pos = 0; v->yl = v->yr = 0; v->gl = v->gr = -1; }
static void level(Voice *v, int vol, int pan) { float g = (float)vol / 128, p = (float)(pan >= 127 ? 128 : pan < 0 ? 0 : pan) / 128; v->l = g * (1 - p); v->r = g * p; if (v->gl < 0) { v->gl = v->l; v->gr = v->r; } }
static void rate(Voice *v, double pitch) { v->step = (u64)(clampf((float)pitch, 1 / 256.f, 64) * (double)v->s->rate / RATE * 4294967296.0); }
/* o: pairs of values, or NULL if nobody listens */
static void voice_mix(Voice *v, float *o, int n) {
    const Sample *s = v->s; const u64 end = (u64)(s->loop < 0 ? s->n : s->n + 1) << 32, len = s->loop < 0 ? 0 : (u64)(s->n - s->loop) << 32; const float glide = 1 / 96.f;
    for (int i = 0; i < n; i++) {
        if (!o) { v->pos += v->step * (u64)n; i = n; }
        if (v->pos >= end) { if (!len) { v->s = NULL; return; } v->pos -= ((v->pos - end) / len + 1) * len; }
        if (!o) return;
        const s16 *p = s->pcm + (v->pos >> 32); float y = p[0];
        if (smooth) {
            const float t = (float)(u32)v->pos * (1 / 4294967296.f), a = p[-1], c = p[1], d = p[2]; y = (((0.5f * (d - a) + 1.5f * (y - c)) * t + a - 2.5f * y + 2 * c - 0.5f * d) * t + 0.5f * (c - a)) * t + y;
            v->gl += (v->l - v->gl) * glide; v->gr += (v->r - v->gr) * glide;
        } else { v->gl = v->l; v->gr = v->r; }
        *o++ += v->yl = y * v->gl; *o++ += v->yr = y * v->gr; v->pos += v->step;
    }
}
static int loud(int vol, int option) { int m = option * 8 > 63 ? 63 : option * 8; return vol * m >> 5; } /* 0 to 126 of 128, as in the original */

/* ---- songs ---- */

static int get(Reader *r) { if (r->at < r->n) return r->d[r->at++]; r->over = true; return 0; }
static void read_row(Reader *r, Cell *cells[CHANNELS]) {
    /* A row is a list of entries that ends with 0. The first byte has the channel and which parts follow: a number of this list, or 1: the same as last time, or 0: the flags come as a byte. */
    static const u8 FLAGS[14] = { 0x04, 0x84, 0x08, 0x80, 0x25, 0x34, 0x61, 0x70, 0x07, 0x69, 0xc0, 0x40, 0x0c, 0x0f }; Cell none = { 0 };
    for (int i = 0; i < CHANNELS; i++) cells[i]->flags = 0;
    for (int b; (b = get(r));) {
        const int k = (b & 15) - 1, h = b >> 4; Cell *c = k >= 0 && k < CHANNELS ? cells[k] : &none;
        c->flags = h > 1 ? FLAGS[h - 2] : h ? c->again : (c->again = (u8)get(r));
        if (c->flags & 1) c->note = (u8)get(r);
        if (c->flags & 2) c->ins = (u8)get(r);
        if (c->flags & 4) c->vol = (u8)get(r);
        if (c->flags & 8) { c->fx = (u8)get(r); c->val = (u8)get(r); }
    }
}
static u32 le32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static bool pattern(Reader *r, const u8 *d, size_t n, int i, int *rows) { /* goes to part i of a song */
    if (n < 4 || (u32)i >= le32(d) || (size_t)i * 4 + 8 > n) return false;
    *r = (Reader){ .d = d, .n = n, .at = le32(d + 4 + i * 4) }; *rows = get(r); return !r->over;
}
static bool song_read(const Song *s, u8 *d, size_t n, bool used[IDS]) { /* whether it is complete, and which instruments it needs */
    for (int i = 0; i < s->norder; i++) {
        Cell c[CHANNELS] = { 0 }, *p[CHANNELS]; Reader r; int rows; for (int k = 0; k < CHANNELS; k++) p[k] = &c[k];
        if (!pattern(&r, d, n, s->order[i], &rows)) return false;
        while (rows--) { read_row(&r, p); for (int k = 0; k < CHANNELS; k++) if (c[k].flags & 2) used[c[k].ins] = true; }
        if (r.over) return false;
    }
    return true;
}
static void note(Channel *c) { /* starts the note of this row, or only sets the volume if there is none */
    const Cell *e = &c->c; if (!(e->flags & 0x11)) { if (e->flags & 0x44) c->vol = e->vol; return; }
    if (e->note == OFF) { cut(&c->v); return; }
    const Sample *s = e->flags & 0x20 && c->v.s ? c->v.s : &tab->ins[e->ins];
    c->vol = e->vol; c->pitch = exp2((e->note - 60) / 12.0); start(&c->v, s);
}
static void shake(Channel *c) { c->phase = (c->phase + c->speed) & 63; int s = (int)lrint(64 * sin(c->phase * M_PI / 32)); c->heard = c->pitch * exp2((c->depth * s >> 6) / 768.0); }
static void louder(Channel *c, int by) { c->vol = clampi(c->vol + by, 0, 64); }
static void effect(Channel *c) { /* the first tick of a row. The numbers are the letters of Impulse Tracker. */
    const int k = c->c.flags & 0x88 ? c->c.fx : 0, x = c->c.val, hi = x >> 4, lo = x & 15;
    c->run = STILL; c->heard = c->pitch; if (!c->c.flags) return;
    if (k == 27) { c->count = x; c->run = DELAY; return; }
    if (k == 7) { /* G: slides from the last note to this one */
        if (x) c->by_pitch = (u8)x;
        if (!c->v.s) return;
        if (c->c.flags & 0x11 && c->c.note != OFF) c->target = exp2((c->c.note - 60) / 12.0);
        if (c->c.flags & 0x44) c->vol = c->c.vol;
        if (c->target > 0) c->run = GLIDE;
        return;
    }
    note(c); c->heard = c->pitch;
    switch (k) {
    case 1: if (x) mu.speed = x; break;                          /* A */
    case 2: mu.at = x - 1; mu.row = mu.rows; break;               /* B: goes on at this place of the order */
    case 4: {                                                    /* D */
        if (x) c->by_volume = (u8)x;
        const int u = c->by_volume >> 4, d = c->by_volume & 15;
        if (!d || !u) { c->slide = u - d; c->run = VOLUME; if (u + d == 15) louder(c, c->slide); }
        else if (d == 15) louder(c, u); else if (u == 15) louder(c, -d);
        break;
    }
    case 5: case 6: {                                            /* E down, F up */
        if (x) c->by_pitch = (u8)x;
        const int s = c->by_pitch, d = k == 5 ? -(s & 15) : s & 15; if (!c->v.s) break;
        if (s < 0xe0) c->run = k == 5 ? DOWN : UP; else c->heard = c->pitch *= exp2(d / (s >= 0xf0 ? 192.0 : 768.0));
        break;
    }
    case 8: case 21:                                             /* H, U: the same in small */
        if (!c->v.s) break;
        if (c->c.flags & 0x11) c->phase = 0;
        if (lo) c->depth = k == 8 ? lo << 2 : lo;
        if (hi) c->speed = hi;
        c->run = VIBRATO; shake(c); break;
    case 17: if (x) c->by_ticks = (u8)x; c->count = c->by_ticks & 15; c->run = RETRIGGER; break; /* Q */
    case 20: if (x >= 16) mu.tempo = x; break;                   /* T */
    case 24: c->pan = x; break;                                  /* X */
    default: break;
    }
}
static void later(Channel *c) { /* the other ticks */
    if (c->run == DELAY) { if (--c->count == 0) { note(c); c->heard = c->pitch; } return; }
    if (!c->v.s) return;
    const double by = c->by_pitch / 192.0;
    switch (c->run) {
    case VOLUME: louder(c, c->slide); break;
    case DOWN: c->heard = c->pitch *= exp2(-by); break;
    case UP: c->heard = c->pitch *= exp2(by); break;
    case GLIDE: c->heard = c->pitch = c->pitch < c->target ? fmin(c->target, c->pitch * exp2(by)) : fmax(c->target, c->pitch * exp2(-by)); break;
    case VIBRATO: shake(c); break;
    case RETRIGGER: if (--c->count == 0) { start(&c->v, c->v.s); c->count = c->by_ticks & 15; } break;
    default: break;
    }
}
static void next_row(void) {
    for (int i = 0; mu.row >= mu.rows; i++) { /* the next part */
        if (++mu.at < 0 || mu.at >= mu.song->norder) { mu.at = 0; mu.rounds++; }
        mu.row = 0; if (!pattern(&mu.in, mu.data, mu.size, mu.song->order[mu.at], &mu.rows) || i > mu.song->norder) return; /* a song without a single row */
    }
    Cell *p[CHANNELS]; for (int i = 0; i < CHANNELS; i++) p[i] = &mu.ch[i].c;
    mu.row++; read_row(&mu.in, p); for (int i = 0; i < CHANNELS; i++) effect(&mu.ch[i]);
}
static void music_tick(void) {
    if (--mu.tick > 0) for (int i = 0; i < CHANNELS; i++) later(&mu.ch[i]); else { next_row(); mu.tick = mu.speed; }
    for (int i = 0; i < CHANNELS; i++) { Channel *c = &mu.ch[i]; if (!c->v.s) continue; rate(&c->v, c->heard); level(&c->v, loud(c->vol, vol_music), clampi(c->pan, 0, 127)); }
}

/* o: n pairs from -1 to 1, or NULL */
static void mix_all(float *o, int n) {
    if (o) memset(o, 0, sizeof *o * 2 * (size_t)n);
    for (int at = 0, k; at < n; at += k) {
        k = n - at; if (mu.data) { if (mu.left <= 0) { music_tick(); mu.left += 2.5 / mu.tempo * RATE; } int l = (int)ceil(mu.left); if (l < k) k = l; }
        for (int i = 0; i < CHANNELS + SOUNDS; i++) { Voice *v = i < CHANNELS ? &mu.ch[i].v : &fx[i - CHANNELS]; if (v->s) voice_mix(v, o ? o + at * 2 : NULL, k); }
        mu.left -= k;
    }
    if (!o) { tail_l = tail_r = 0; return; }
    for (int i = 0; i < n; i++) { o[i * 2] += tail_l; o[i * 2 + 1] += tail_r; tail_l *= 0.985f; tail_r *= 0.985f; }
    if (fabsf(tail_l) + fabsf(tail_r) < 1e-2f) tail_l = tail_r = 0;
    static float turned = 1; const float g = tab->gain / 32768; /* what would be too loud turns everything down, and that wears off in a quarter of a second */
    for (int i = 0; i < n; i++) {
        float *p = o + i * 2, a = g * fmaxf(fabsf(p[0]), fabsf(p[1])); turned += (1 - turned) * (4.f / RATE); if (a * turned > 1) turned = 1 / a;
        p[0] *= g * turned; p[1] *= g * turned;
    }
}

/* ---- the loudspeaker, or a file ---- */

static void SDLCALL feed(void *u, SDL_AudioStream *s, int more, int all) {
    (void)u; (void)all; static float b[1024]; const int size = 2 * sizeof *b; const u64 began = SDL_GetTicksNS();
    for (int n = (more + size - 1) / size; n > 0;) { int k = n < COUNT(b) / 2 ? n : COUNT(b) / 2; mix_all(b, k); SDL_PutAudioStreamData(s, b, k * size); n -= k; }
    prof_sound(SDL_GetTicksNS() - began);
}
void sound_device(void) {
    if (out || !want_out || !tab) return;
    const SDL_AudioSpec a = { SDL_AUDIO_F32, 2, RATE }; out = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &a, feed, NULL);
    if (!out || !SDL_ResumeAudioStreamDevice(out)) { wf_log("sound: no loudspeaker (%s)", SDL_GetError()); if (out) SDL_DestroyAudioStream(out); out = NULL; return; }
    wf_log("sound: %s", SDL_GetCurrentAudioDriver());
}
static struct { FILE *f; u32 n; double rest; } rec;
static void head(void) { /* of the WAV file */
    u32 h[11] = { 0x46464952, 36 + rec.n * 4, 0x45564157, 0x20746d66, 16, 1 | 2 << 16, RATE, RATE * 4, 4 | 16 << 16, 0x61746164, rec.n * 4 }; fseek(rec.f, 0, SEEK_SET); fwrite(h, 1, sizeof h, rec.f);
}
bool sound_recording(void) { return rec.f; }
static void record_end(void) { if (!rec.f) return; head(); fclose(rec.f); rec.f = NULL; }
bool sound_record(const char *file) { record_end(); if (out || !(rec.f = fopen(file, "wb"))) return false; rec.n = 0; head(); return true; }
void sound_run(double seconds) {
    if (out || !tab) return;
    rec.rest += seconds * RATE; int n = (int)rec.rest; rec.rest -= n; if (!rec.f) { mix_all(NULL, n); return; }
    while (n > 0) {
        float b[1024]; s16 w[1024]; int k = n < 512 ? n : 512; mix_all(b, k); for (int i = 0; i < k * 2; i++) w[i] = (s16)lrintf(b[i] * 32767);
        fwrite(w, 4, (size_t)k, rec.f); rec.n += (u32)k; n -= k;
    }
}

/* ---- commands ---- */

static void music_drop(void) { /* the song ends. Its instruments stay, because the next one uses many of them. */
    u8 *d = mu.data; lock(); for (int i = 0; i < CHANNELS; i++) cut(&mu.ch[i].v);
    mu.data = NULL; mu.song = NULL; mu.id = -1; mu.at = mu.row = 0; mu.left = 0; unlock(); sound_bytes -= d ? mu.size : 0; SDL_free(d);
}
static bool in_use[IDS], kept[IDS]; /* the instruments of the song that is played, and of those that may come next */
static struct { int id; u8 *d; size_t n; } next[4]; static int nnext; /* the files of the latter */
static void ins_sweep(void) { for (int i = 0; i < IDS; i++) if (!in_use[i] && !kept[i]) sample_free(&tab->ins[i]); }
static u8 *song_load(const Song *s, size_t *n, bool used[IDS]) { /* the file, and which instruments it needs */
    u8 *d = vfs_read(s->file, n); if (d && song_read(s, d, *n, used)) return d;
    wf_log("warning: %s is %s", s->file, d ? "damaged" : "missing"); SDL_free(d); memset(used, 0, sizeof *used * IDS); return NULL;
}
static void ins_load(const Song *s, const bool used[IDS]) { for (int i = 0; i < IDS; i++) if (used[i] && !sample_load(&tab->ins[i]) && !tab->ins[i].there) wf_log("warning: %s needs instrument %d, which sounds.xml does not have", s->file, i); }
static void next_forget(void) { while (nnext) { nnext--; if (next[nnext].d) sound_bytes -= next[nnext].n; SDL_free(next[nnext].d); } memset(kept, 0, sizeof kept); }
void music_ready(const int *id, int n) {
    if (!tab) return;
    next_forget(); for (int i = 0; i < n && nnext < COUNT(next); i++) {
        if (id[i] < 0 || id[i] >= IDS || !tab->songs[id[i]].there) { wf_log("warning: there is no music %d", id[i]); continue; }
        const Song *s = &tab->songs[id[i]]; size_t size = 0; bool used[IDS] = { 0 }; u8 *d = song_load(s, &size, used); if (!d) continue;
        next[nnext].id = id[i]; next[nnext].d = d; next[nnext++].n = size; sound_bytes += size; ins_load(s, used); for (int k = 0; k < IDS; k++) kept[k] |= used[k];
    }
    ins_sweep();
}
void music_stop(void) { if (mu.id < 0 || !tab) return; wf_log("music off"); music_drop(); memset(in_use, 0, sizeof in_use); ins_sweep(); }
static void music_begin(int id) {
    const Song *s = &tab->songs[id]; size_t n = 0; u8 *d = NULL; bool used[IDS] = { 0 };
    for (int i = 0; i < nnext; i++) if (next[i].id == id && next[i].d) { d = next[i].d; n = next[i].n; next[i].d = NULL; sound_bytes -= n; song_read(s, d, n, used); break; }
    if (!d) d = song_load(s, &n, used);
    music_drop(); memcpy(in_use, used, sizeof in_use); ins_sweep(); ins_load(s, used);
    lock(); memset(mu.ch, 0, sizeof mu.ch); for (int i = 0; i < CHANNELS; i++) { mu.ch[i].pan = 64; mu.ch[i].pitch = mu.ch[i].heard = 1; }
    mu.song = s; mu.size = n; mu.at = -1; mu.row = mu.rows = mu.rounds = 0; mu.tick = 1; mu.tempo = s->tempo; mu.speed = s->speed; mu.left = 0; mu.id = id; mu.data = d; unlock(); if (d) sound_bytes += n;
}
void music_play(int id) {
    if (id == mu.id || !tab) return;
    if (id < 0 || id >= IDS || !tab->songs[id].there) { wf_log("warning: there is no music %d", id); return; }
    wf_log("music %d", id); music_begin(id);
}
static Sample *sound_of(int id) { return tab && id >= 0 && id < IDS && tab->sounds[id].there ? &tab->sounds[id] : NULL; }
void sound_load(int id) { Sample *s = sound_of(id); if (s) s->held = sample_load(s); }
void sound_stop(int id) { const Sample *s = sound_of(id); lock(); for (int i = 0; s && i < SOUNDS; i++) if (fx[i].s == s) cut(&fx[i]); unlock(); }
void sound_free(int id) { Sample *s = sound_of(id); if (!s) return; sound_stop(id); s->held = false; sample_free(s); }
void sound_cue(int id) {
    Sample *s = sound_of(id); if (!s) { if (tab) wf_log("warning: there is no sound %d", id); return; }
    if (!sample_load(s)) return;
    lock(); int i = 0; while (i < SOUNDS && fx[i].s) i++;
    if (i < SOUNDS) { start(&fx[i], s); rate(&fx[i], 1); level(&fx[i], loud(64, vol_sounds), 64); } /* if all are busy, it is not heard */
    unlock();
}
void sound_play(int id) { wf_log("sound %d", id); sound_cue(id); }
void sound_tap(void) { if (tab && tab->tap >= 0) sound_cue(tab->tap); }
void sound_leave(void) { if (!tab) return; lock(); for (int i = 0; i < SOUNDS; i++) cut(&fx[i]); unlock(); for (int i = 0; i < IDS; i++) if (!tab->sounds[i].held) sample_free(&tab->sounds[i]); }
void sound_options(int music, int sounds, bool even) {
    music = clampi(music, 0, 7); sounds = clampi(sounds, 0, 7); if (music == vol_music && sounds == vol_sounds && even == smooth) return;
    lock(); vol_music = music; vol_sounds = sounds; smooth = even;
    for (int i = 0; i < CHANNELS; i++) if (mu.ch[i].v.s) level(&mu.ch[i].v, loud(mu.ch[i].vol, music), clampi(mu.ch[i].pan, 0, 127)); /* a long note, too */
    for (int i = 0; i < SOUNDS; i++) if (fx[i].s) level(&fx[i], loud(64, sounds), 64);
    unlock();
}
const char *sound_text(void) {
    static char b[160]; int m = 0, e = 0; lock(); for (int i = 0; i < CHANNELS; i++) m += mu.ch[i].v.s != NULL; for (int i = 0; i < SOUNDS; i++) e += fx[i].s != NULL;
    const int id = mu.id, at = mu.at, row = mu.row; unlock(); snprintf(b, sizeof b, "music %d %s  place %d row %d  %d notes  %d sounds%s", id, id >= 0 ? tab->songs[id].name : "off", at, row, m, e, out ? "" : "  no loudspeaker"); return b;
}

/* ---- begin and end ---- */

static void drop_all(void) { if (!tab) return; music_drop(); next_forget(); memset(in_use, 0, sizeof in_use); ins_sweep(); for (int i = 0; i < IDS; i++) tab->sounds[i].held = false; sound_leave(); }
bool sound_init(const char *table, bool device) {
    snprintf(table_file, sizeof table_file, "%s", table); tab = table_read();
    if (device) { want_out = SDL_InitSubSystem(SDL_INIT_AUDIO); if (want_out) sound_device(); else wf_log("sound: %s", SDL_GetError()); }
    return tab;
}
bool sound_reload(void) {
    Table *t = table_read(); if (!t) return false;
    if (!tab) { tab = t; sound_device(); return true; }
    const int id = mu.id; bool held[IDS]; for (int i = 0; i < IDS; i++) held[i] = tab->sounds[i].held;
    drop_all(); Table *old = tab; lock(); tab = t; unlock(); free(old); for (int i = 0; i < IDS; i++) if (held[i]) sound_load(i);
    if (id >= 0) music_play(id);
    return true;
}
void sound_quit(void) { record_end(); if (out) SDL_DestroyAudioStream(out); out = NULL; drop_all(); free(tab); tab = NULL; }

int sound_check(void) {
    if (!tab) return 1;
    int bad = 0, count[3] = { 0 }; const int before = wf_warnings;
    for (int i = 0; i < IDS; i++) {
        if (tab->ins[i].there) { count[1]++; bad += !sample_load(&tab->ins[i]); }
        if (tab->sounds[i].there) { count[2]++; bad += !sample_load(&tab->sounds[i]); }
    }
    const double mb = (double)sound_bytes / (1 << 20);
    for (int i = 0; i < IDS; i++) if (tab->songs[i].there) {
        count[0]++; music_begin(i);
        double t = 0; while (mu.data && !mu.rounds && t < 1200) { float b[2048]; if ((int)t % 8) mix_all(NULL, 1024); else mix_all(b, 1024); const int at = mu.at; t += 1024.0 / RATE; if (mu.at < at) break; }
        if (!mu.data) bad++;
    }
    drop_all(); bad += wf_warnings - before > bad ? wf_warnings - before - bad : 0;
    wf_log("check: %d songs, %d instruments and %d sounds, %.1f MB, %d problems", count[0], count[1], count[2], mb, bad); return bad;
}
