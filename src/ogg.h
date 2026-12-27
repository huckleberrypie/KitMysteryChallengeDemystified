/* Recorded music: .ogg files with Vorbis in them. They are decoded piece by piece while they are heard, because three minutes would take 37 MB of
   memory otherwise. After the end the recording goes on at its loop point. */
#ifndef OGG_H
#define OGG_H
#include "wf.h"

typedef struct Ogg Ogg;

Ogg *ogg_open(const u8 *d, size_t n, double loop, int rate, char *err, size_t errlen); /* d has to stay until ogg_close; loop: in seconds; rate: what ogg_read gives. NULL: err says why. */
void ogg_close(Ogg *o);
void ogg_read(Ogg *o, float *to, int n);                 /* the next n pairs, from -1 to 1; silence if the file is broken there */
void ogg_skip(Ogg *o, int n);                            /* the same time passes, but nobody listens */
double ogg_at(const Ogg *o); double ogg_length(const Ogg *o); /* seconds */
int ogg_rounds(const Ogg *o);                            /* how often it has come to its end */
bool ogg_broken(const Ogg *o);                           /* it could not go on */
#endif
