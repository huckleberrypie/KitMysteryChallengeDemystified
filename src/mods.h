/* Packages, see docs/modding-guide.md: folders or zip files with a mod.xml.
   They lie over the files of the game, each over those before it.

   A package:  game/    files that replace or join those of the game
               addons/  scripts that run after the original one of the same name
               ui/      screens, texts.xml, theme.xml, widgets.xml, sounds.xml
   with songs, and pictures case/    the scripts of its mystery, if mod.xml has
   a <case>. LuaVar.Number_Mystery is the id of the package then. In the vfs the
   last three are "mod:<id>/addons/...", "mod:<id>/ui/..." and
   "mod:<id>/case/...". Everything else in a package is left alone. */
#ifndef MODS_H
#define MODS_H
#include "wf.h"
#include "xml.h"

enum { MODS = 64, MOD_API = 1, MOD_PLACES = 64 };

typedef struct Mod {
  char id[32], path[1024], bad[320],
      why[320]; /* bad: its own mistake, for as long as the program runs; why:
                   the reason why it is not in use now, or "" */
  const char *name, *version, *author, *license,
      *about; /* of mod.xml, "" if they are missing */
  bool wanted, given, used;
  int no, state; /* switched on by the player; named with --mod; in use; its
                    number in the vfs, from 1 */
  struct Zip *zip;
  char root[128]; /* a zip file, and the folder in it that holds mod.xml */
  XmlDoc *doc;
  char *notes; /* notes: files that other packages have too, one in each line */
} Mod;
typedef struct {
  const char *name, *title, *map, *music, *entry;
  const Mod *mod;
} ModArea;
typedef struct {
  const char *actor, *name, *flag;
  const Mod *mod;
} ModOutfit;
/* slot: its own save slot, behind those of the three notebooks; node: holds the
 * pages of the ending */
typedef struct {
  const char *title, *picture, *area, *entry, *player;
  int proofs, slot;
  const XmlNode *node;
  const Mod *mod;
} ModCase;

void mods_find(const char *folder); /* the packages in this folder */
void mods_add(const char *path);    /* --mod: one more, switched on */
void mods_none(
    void); /* --no-mods: none is used until the player asks for them */
void mods_choose(const char *ids);
const char *mods_chosen(void); /* the player's list for settings.txt: ids in
                                  their order, with spaces */
void mods_start(void); /* works out what can be used, in which order, and lays
                          the files over those of the game */
bool mods_refresh(char *err,
                  size_t errlen); /* F5: reads the packages in use again. With a
                                     mistake everything stays as it is. */
void mods_fail(
    const Mod *m,
    const char *why); /* this one cannot be used; starts the others again */

int mods_count(void);
const Mod *mods_at(
    int i); /* all, first those that are switched on, in the player's order */
int mods_used(void);
const Mod *mods_use(
    int k); /* those in use, in the order in which they are loaded */
const Mod *mods_blame(const char *message); /* the package whose id stands in
                                               front of a message, or NULL */
const char *mods_of(int owner);             /* id for a number of vfs_owner() */
const char *mods_file(const Mod *m, const char *part,
                      const char *file); /* the path in the vfs, or NULL if the
                                            package has no such file */
const char *mods_folder(void);

int mods_areas(void);
const ModArea *mods_area(int i);
const ModArea *mods_area_find(const char *name);
int mods_outfits(void);
const ModOutfit *mods_outfit(int i);
int mods_cases(void);
const ModCase *mods_case(int i);
const ModCase *mods_case_find(const char *id);
void mods_saved(const Mod *only,
                void (*each)(char type, const char *name, void *ud),
                void *ud); /* the variables of <save> of one package or, with
                              NULL, of all: 'b', 'n' or 'i'; also where Kit is
                              in its mystery: 's', a text */

int mods_check(void); /* --check: what can be found without playing; returns how
                         many problems. In mods_check.c */
#endif
