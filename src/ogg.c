/* Recorded music, see ogg.h. third_party/minivorbis.h is libogg and libvorbis
 * in one file; SDL brings what they decode to the rate of the mixer. */
#ifndef _WIN32
#define HAVE_ALLOCA_H
#endif
#define OGG_IMPL
#define VORBIS_IMPL
#define OV_EXCLUDE_STATIC_CALLBACKS
#include <stdint.h> /* on a Mac, libogg uses its types without asking for them */
#include "minivorbis.h"
#include "ogg.h"
#include <SDL3/SDL.h>

enum { PIECE = 1024, PAIR = 2 * sizeof(float) };
struct Ogg {
  OggVorbis_File f;
  const u8 *d;
  size_t n, at; /* the file, and how much of it has been read */
  SDL_AudioStream *turn;
  int from, to, channels; /* from the rate and the channels of the file to those
                             of the mixer */
  ogg_int64_t length, loop;
  double pos;
  int rounds;         /* in samples of the file */
  bool moved, broken; /* moved: pos was changed by ogg_skip */
};

static size_t bytes(void *to, size_t size, size_t count, void *u) {
  Ogg *o = u;
  size_t k = size * count;
  if (k > o->n - o->at) k = o->n - o->at;
  memcpy(to, o->d + o->at, k);
  o->at += k;
  return size ? k / size : 0;
}
static int seek(void *u, ogg_int64_t by, int whence) {
  Ogg *o = u;
  const ogg_int64_t to = by + (whence == SEEK_CUR   ? (ogg_int64_t)o->at
                               : whence == SEEK_END ? (ogg_int64_t)o->n
                                                    : 0);
  if (to < 0 || to > (ogg_int64_t)o->n) return -1;
  o->at = (size_t)to;
  return 0;
}
static long tell(void *u) { return (long)((const Ogg *)u)->at; }

/* A few bytes can ask the decoder for tables of gigabytes. Real files, whatever
 * their quality, need 11,813 entries and 63,654 values at most. */
enum { MOST_ENTRIES = 1 << 16, MOST_VALUES = 1 << 20 };
static int digits(long v) {
  int n = 0;
  while (v > 0) {
    v >>= 1;
    n++;
  }
  return n;
}
typedef enum { GOOD, BROKEN, GREEDY } Look;
static Look look_tables(
    const ogg_packet *p) { /* the third packet: it begins with the code books */
  oggpack_buffer b;
  oggpack_readinit(&b, p->packet, p->bytes);
  oggpack_adv(&b, 56);
  long entries = 0, values = 0;
  for (long books = oggpack_read(&b, 8); books >= 0; books--) {
    if (oggpack_read(&b, 24) != 0x564342) return BROKEN;
    const long dim = oggpack_read(&b, 16), n = oggpack_read(&b, 24);
    if (dim < 1 || n < 1) return BROKEN;
    if ((entries += n) > MOST_ENTRIES || (values += n * dim) > MOST_VALUES)
      return GREEDY;
    if (oggpack_read(&b, 1)) {
      oggpack_adv(&b, 5);
      for (long i = 0, k; i < n; i += k)
        if ((k = oggpack_read(&b, digits(n - i))) < 0) return BROKEN;
    } else {
      const bool some = oggpack_read(&b, 1) > 0;
      for (long i = 0; i < n; i++)
        if (!some || oggpack_read(&b, 1) > 0) oggpack_adv(&b, 5);
    }
    const long kind = oggpack_read(&b, 4);
    if (!kind) continue;
    oggpack_adv(&b, 32);
    oggpack_adv(&b, 32);
    const long bits = oggpack_read(&b, 4) + 1;
    oggpack_adv(&b, 1);
    long k = n * dim;
    if (kind == 1)
      for (k = 1; pow((double)(k + 1), (double)dim) <= (double)n;)
        k++; /* the values are shared by all directions */
    while (k--) oggpack_adv(&b, (int)bits);
  }
  return GOOD;
}
static Look look(
    const u8 *d,
    size_t n) { /* looks for the packet in the same way as libvorbis */
  enum { CHUNK = 1 << 16 };
  ogg_sync_state y;
  ogg_stream_state s;
  ogg_page g;
  ogg_packet p;
  bool begun = false;
  Look is = BROKEN;
  int packets = 0;
  size_t at = 0;
  ogg_sync_init(&y);
  while (packets < 3) {
    const int got = ogg_sync_pageout(&y, &g);
    if (got < 0) continue;
    if (!got) {
      const size_t k = n - at < CHUNK ? n - at : CHUNK;
      if (!k) break;
      memcpy(ogg_sync_buffer(&y, (long)k), d + at, k);
      ogg_sync_wrote(&y, (long)k);
      at += k;
      continue;
    }
    if (!begun) {
      if (!ogg_page_bos(&g) || g.body_len < 7 || memcmp(g.body, "\1vorbis", 7))
        continue;
      ogg_stream_init(&s, ogg_page_serialno(&g));
      begun = true;
    }
    ogg_stream_pagein(&s, &g);
    while (packets < 3 && ogg_stream_packetout(&s, &p) == 1)
      if (++packets == 3) is = look_tables(&p);
  }
  if (begun) ogg_stream_clear(&s);
  ogg_sync_clear(&y);
  return is;
}

static bool fits(Ogg *o, double loop, char *err, size_t max) {
  const vorbis_info *a = ov_info(&o->f, 0);
  if (!a) return snprintf(err, max, "is damaged"), false;
  o->from = (int)a->rate;
  o->channels = a->channels;
  o->length = ov_pcm_total(&o->f, -1);
  if (o->channels > 2)
    return snprintf(err, max, "has %d channels. One or two are possible",
                    o->channels),
           false;
  if (o->from < 8000 || o->from > 192000)
    return snprintf(err, max,
                    "has %d samples a second. 8000 to 192000 are possible",
                    o->from),
           false;
  if (ov_streams(&o->f) != 1)
    return snprintf(
               err, max,
               "holds several recordings, one after the other. Save it again as one"),
           false;
  if (o->length <= 0) return snprintf(err, max, "is empty"), false;
  const double at = loop * o->from;
  if (!(at >= 0 && at < (double)o->length))
    return snprintf(err, max,
                    "is %.1f seconds long, so it cannot go on at %.1f",
                    ogg_length(o), loop),
           false;
  float **p;
  int part;
  o->loop = (ogg_int64_t)at;
  if (ov_read_float(&o->f, &p, PIECE, &part) <= 0 || ov_pcm_seek(&o->f, 0))
    return snprintf(err, max, "is damaged"),
           false; /* the decoder builds its tables here, not while the sound
                     waits */
  return true;
}
Ogg *ogg_open(const u8 *d, size_t n, double loop, int rate, char *err,
              size_t max) {
  const Look is = look(d, n);
  if (is == GREEDY) {
    snprintf(err, max, "asks for more memory than any real recording");
    return NULL;
  }
  Ogg *o = calloc(1, sizeof *o);
  o->d = d;
  o->n = n;
  o->to = rate;
  if (is != GOOD ||
      ov_open_callbacks(o, &o->f, NULL, 0,
                        (ov_callbacks){bytes, seek, NULL, tell})) {
    bool opus = false;
    for (size_t i = 0; i + 8 < n && i < 100; i++)
      opus |= !memcmp(d + i, "OpusHead", 8);
    snprintf(err, max, "%s",
             opus ? "holds Opus. Save it as Ogg Vorbis instead"
                  : "is no Ogg Vorbis file, or it is damaged");
    free(o);
    return NULL;
  }
  if (fits(o, loop, err, max)) {
    const SDL_AudioSpec a = {SDL_AUDIO_F32, o->channels, o->from},
                        b = {SDL_AUDIO_F32, 2, rate};
    if ((o->turn = SDL_CreateAudioStream(&a, &b))) return o;
    snprintf(err, max, "cannot be played: %s", SDL_GetError());
  }
  ogg_close(o);
  return NULL;
}
void ogg_close(Ogg *o) {
  if (!o) return;
  SDL_DestroyAudioStream(o->turn);
  ov_clear(&o->f);
  free(o);
}

static bool more(Ogg *o) { /* decodes a little */
  for (int tries = 0; tries < 200;
       tries++) { /* a hole in the file is skipped; a file with nothing but
                     holes ends */
    float **p, b[PIECE * 2];
    int part;
    const long k = ov_read_float(&o->f, &p, PIECE, &part);
    if (k > 0) {
      for (long i = 0; i < k; i++)
        for (int c = 0; c < o->channels; c++) b[i * o->channels + c] = p[c][i];
      o->pos += (double)k;
      return SDL_PutAudioStreamData(o->turn, b,
                                    (int)(k * o->channels) * (int)sizeof *b);
    }
    if (k == OV_HOLE) continue;
    if (k < 0 || ov_pcm_seek(&o->f, o->loop)) return false;
    o->pos = (double)o->loop;
    o->rounds++;
  }
  return false;
}
void ogg_read(Ogg *o, float *to, int n) {
  if (o->moved) {
    o->moved = false;
    SDL_ClearAudioStream(o->turn);
    if (ov_pcm_seek(&o->f, (ogg_int64_t)o->pos)) o->broken = true;
  }
  while (!o->broken && SDL_GetAudioStreamAvailable(o->turn) < n * PAIR)
    if (!more(o)) o->broken = true;
  const int got = SDL_GetAudioStreamData(o->turn, to, n * PAIR),
            k = got > 0 ? got : 0;
  memset((u8 *)to + k, 0, (size_t)(n * PAIR - k));
}
void ogg_skip(Ogg *o, int n) {
  o->pos += (double)n * o->from / o->to;
  o->moved = true;
  while (o->pos >= (double)o->length) {
    o->pos -= (double)(o->length - o->loop);
    o->rounds++;
  }
}
double ogg_at(const Ogg *o) { return o->pos / o->from; }
double ogg_length(const Ogg *o) { return (double)o->length / o->from; }
int ogg_rounds(const Ogg *o) { return o->rounds; }
bool ogg_broken(const Ogg *o) { return o->broken; }
