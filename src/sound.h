/* Music and sounds: the game's own formats (docs/sound-format.md), a player for
   its songs and a mixer. ui/sounds.xml says which files there are, how fast
   they are played and where they loop. The file with this name in a package
   adds songs, also recordings (ogg.h). Everything here is called from the main
   thread. */
#ifndef SOUND_H
#define SOUND_H
#include "wf.h"
#include "xml.h"

bool sound_init(const char *table,
                bool loud); /* table: the path of sounds.xml; loud: with a
                               loudspeaker. The game also runs without sound, so
                               false is no reason to stop. */
bool sound_reload(void); /* reads sounds.xml again, also those of the packages
                            in use; keeps the old ones if there is a mistake */
bool sound_package_ok(
    const XmlDoc *d, char *err,
    size_t errlen);      /* whether a package can have this sounds.xml */
void sound_device(void); /* tries again, after a loudspeaker was connected */
void sound_quit(void);
void sound_options(
    int music, int sounds,
    bool smooth); /* volumes from 0 to 7; smooth: rounds off the steps between
                     samples, which are far apart */
void sound_run(double seconds); /* without a loudspeaker nobody asks for the
                                   sound, and this lets its time pass */

void music_play(int id); /* nothing happens if it is being played already */
void music_stop(void);
const char *music_name(int id); /* "" if there is no such song */
void music_ready(
    const int *id,
    int n); /* songs that may begin while Kit is in this place, up to 4: they
               are loaded now, and stay until the next call */
void sound_load(int id);
void sound_free(int id); /* free also stops it */
void sound_play(int id); /* loads it if need be */
void sound_cue(int id);  /* the same, but not worth a line in the log */
void sound_tap(void);    /* something was chosen in a menu */
void sound_stop(int id);
void sound_leave(void); /* an area ends: all sounds stop, and those that
                           sound_play had to load are freed */

extern size_t sound_bytes; /* decoded samples, and the file of the song */
const char *sound_text(
    void); /* what is being played, for the debug information */
bool sound_record(const char *file); /* for tests, without a loudspeaker: writes
                                        what sound_run makes into a WAV file */
bool sound_recording(void);
int sound_check(void); /* for --check: loads everything, plays every song to its
                          end, returns the number of problems */
#endif
