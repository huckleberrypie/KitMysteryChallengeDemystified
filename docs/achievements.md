# Achievements

There are thirteen. The main menu lists them under **Achievements**. When one is earned, a notice appears at the top of the picture.

If the game was started by [RecompLauncher](https://github.com/elripalda/RecompLauncher), or runs on a PS Vita that allows trophies, they also count there, and the notice comes from there.

## What counts

- **The three notebooks count, all together.** What was earned in one stays earned in the others, and also if a notebook is begun again.
- **Free Play and the mysteries of packages do not count.** Other packages, such as clothes, change nothing.
- **Older notebooks count, too.** What they already have is given when the notebook is opened.

| Achievement | Medal | It is earned when |
|---|---|---|
| Amazing Grace | Bronze | Mystery 1 is solved, and its ending is over |
| Miss Communication | Bronze | The same for mystery 2 |
| Down in the Sewers | Bronze | Mystery 3 |
| Medieval Mischief | Bronze | Mystery 4 |
| Rose But No Jack | Bronze | Mystery 5 |
| Look, Ma, I'm on the Paper! | Silver | Mystery 6 |
| Field Runner | Silver | All seven errands are done |
| Breadwinner | Silver | All nine cards of the piggy bank are bought |
| Got 'em Off the AG Place | Bronze | Aunt Millie has made both dresses |
| Egg-citement | Bronze | A neighbour has bought eggs |
| Circumstantial, Cole | Gold | One notebook has all evidence of the mysteries, see below |
| Truth, Doubt and Lie | Silver | One of mysteries 1 to 5 is solved, and Kit accused nobody else in it |
| Nancy Knew! | Gold | One notebook has all six mysteries solved |

**Circumstantial, Cole.** Things, facts and what people said all count. Kit finds most of it on the way through the story. These two can be missed, because a mystery can be solved without them:

- Mystery 2: ask Elizabeth in the dining room, after Mother and before Kit finds Mr. Gale downtown.
- Mystery 3: ask Uncle Hendrick before the others send Kit elsewhere.

Stirling's drawings are not evidence. One footprint of a chicken is in the game's list, but no script ever gives it, so it does not count either. If Kit learns more about something and the book then shows another note in its place, the new one is enough.

**Truth, Doubt and Lie.** The right person with the wrong evidence is no wrong accusation. Mystery 6 ends without an accusation, so it does not count. In older notebooks the game only counted how many accusations failed, not in which mystery. If there was one, no mystery that had been begun by then can earn this, but every later one can.

## Where they are kept

`achievements.txt` is beside the notebooks, with one line for each, such as `amazing-grace = 2026-12-28`. Delete a line to earn that one again.

## RecompLauncher

The launcher needs a list of the achievements before it shows them. The developer of a game enters it on the launcher's website, under PC recomps, Achievements, after claiming the game there. This is the list:

```json
{
  "format": 1,
  "game": "kit-mystery-challenge-demystified",
  "source": "events",
  "versions": ">=0.4.0",
  "achievements": [
    {"id": 1, "title": "Amazing Grace", "description": "Solve the first mystery", "points": 10, "type": "progression", "event": "amazing-grace", "icon": "heart:orange"},
    {"id": 2, "title": "Miss Communication", "description": "Solve the second mystery", "points": 10, "type": "progression", "event": "miss-communication", "icon": "gem:orange"},
    {"id": 3, "title": "Down in the Sewers", "description": "Solve the third mystery", "points": 10, "type": "progression", "event": "down-in-the-sewers", "icon": "map:orange"},
    {"id": 4, "title": "Medieval Mischief", "description": "Solve the fourth mystery", "points": 10, "type": "progression", "event": "medieval-mischief", "icon": "crown:orange"},
    {"id": 5, "title": "Rose But No Jack", "description": "Solve the fifth mystery", "points": 10, "type": "progression", "event": "rose-but-no-jack", "icon": "leaf:orange"},
    {"id": 6, "title": "Look, Ma, I'm on the Paper!", "description": "Solve the sixth mystery", "points": 25, "type": "progression", "event": "on-the-paper", "icon": "book:gray"},
    {"id": 7, "title": "Field Runner", "description": "Complete all errands", "points": 25, "event": "field-runner", "icon": "steps:gray"},
    {"id": 8, "title": "Breadwinner", "description": "Unlock all piggy bank cards", "points": 25, "event": "breadwinner", "icon": "coins:gray"},
    {"id": 9, "title": "Got 'em Off the AG Place", "description": "Unlock all outfits", "points": 10, "event": "got-em-off", "icon": "gift:orange"},
    {"id": 10, "title": "Egg-citement", "description": "Sell eggs to a customer", "points": 10, "event": "egg-citement", "icon": "sun:orange"},
    {"id": 11, "title": "Circumstantial, Cole", "description": "Pick up all evidence", "points": 50, "type": "missable", "event": "circumstantial-cole", "icon": "puzzle:gold"},
    {"id": 12, "title": "Truth, Doubt and Lie", "description": "Complete a case without accusing the wrong person", "points": 25, "type": "missable", "event": "truth-doubt-and-lie", "icon": "target:gray"},
    {"id": 13, "title": "Nancy Knew!", "description": "Beat the main campaign", "points": 50, "type": "win", "event": "nancy-knew", "icon": "star:gold"}
  ]
}
```

- **`game`** has to be the name that the launcher gives the game. If it is another one, change it here and in `HELLO` in `src/launcher.c`.
- **`versions`** begins with the first release that has achievements. If that gets another number, change it.
- **`icon`** names pictures of the launcher. Those in `ui/achievements` can be uploaded in the website's List Builder instead.
- **`points`** are 10 for bronze, 25 for silver and 50 for gold.

What the launcher hears from the game:

| When | What |
|---|---|
| Something is earned | The `event` of the list |
| At the start, and when a notebook is opened | What was earned before, marked as earlier |
| A command is used in the [console](../README.md#console) | From then on, this session is only "Casual", because commands can give things to Kit |

If the launcher is slow or gone, the lines wait, and the game goes on. The code is `src/launcher.c`. It follows the launcher's [public description](https://github.com/elripalda/RecompAchievements/blob/main/docs/SPEC.md) and uses nothing of its library.

**Tested** with a stand-in for the launcher on Windows. Not yet with the launcher itself, and the way for Linux and macOS has only been compiled.

## Trophies of the PS Vita

The Vita gives trophies only to games that Sony has signed. The plugin [NoTrpDrm](https://github.com/Rinnegatamante/NoTrpDrm) removes this limit for homebrew. It runs on system software 3.60, 3.65, 3.67 and 3.68, and on no other:

1. Copy `NoTrpDrm.suprx` to `ux0:tai`.
2. Add the line `ux0:tai/NoTrpDrm.suprx` below `*main` in the `config.txt` of taiHEN. That is `ux0:tai/config.txt`, or `ur0:tai/config.txt` if the first one does not exist.
3. Restart the console and start the game. The log, `ux0:data/kit-mystery/log.txt`, has to say `trophies: ready, the system has 0 of 14`. The first number is how many are unlocked already.

The trophies are then in the Vita's own list, with a fourteenth: the platinum trophy **Demystified** for all others. Without the plugin, the game shows its own notices, as on a PC. If you install it later, the trophies you have earned already come at the next start.

These trophies stay on the console. The PlayStation Network does not know this game, so do not expect them in your online profile.

**If a trophy is missing in the Trophies app,** close the app, open it again, and look into the log:

| The log says | Meaning |
|---|---|
| `trophy 3: unlocked, the system has 3 of 14 now` | The console has accepted it. The numbers are those of the console. |
| `trophies: none, they need the plugin` ... | The plugin is not running: check the three steps above. The notices you see are those of the game. |
| `trophies: none, the system did not take their list` | The plugin runs, but the console did not accept the list |
| `warning: the system refused trophy 3` | The console did not accept this one. The game tries again at the next start, and shows its own notices until then. |

The number in brackets is the error of the console. Trophy 0 is the platinum one, the others count from 1 in the order of the table above.

**Tested** in the emulator Vita3K, with the list, without it, and with one that is too short. On a real console, trophies unlock and show up in the Trophies app. They were missing there once, because the plugin was not set up correctly.

## Changing them

Everything is in [ui/achievements.xml](../ui/achievements.xml): names, texts, medals, pictures, and for each a line of Lua that says when it is earned. The top of the file explains it. `zig build check` reads it and finds mistakes.

- **Never change an `id`.** Saves and the launcher know the achievement by it.
- **Add new ones at the end.** The Vita counts them, so the order must stay. Then raise `version` in `vita/trophy/platinum.xml`, or the console does not read the new list.
- **Change the list above, too,** and on the launcher's website. `python tests/achievements.py` compares it with the file.
- **Pictures** are SVG files in `ui/achievements`, 100 units wide and high. The medal is a circle around the middle with a radius of 37 units. Keep to it, and leave some space.

A package cannot change `achievements.xml`. Its screens can read the list as `ui.achievements`, see [ui/README.md](../ui/README.md#functions-and-data).

| File | What it does |
|---|---|
| `src/achieve.c` | Asks the conditions, one in each tick, keeps what was earned and shows the notice |
| `src/launcher.c` | Tells RecompLauncher |
| `ui/screens/achievements.xml`, `achieved.xml` | The list and the notice |
| `vita/src/trophy.c`, `vita/tools/trophies.c` | Unlocks the trophies; makes the file with the list and the pictures during the build |
| `tests/play/achievements.txt`, `tests/achievements.py` | Tests: when each one is earned; old notebooks and the launcher |
