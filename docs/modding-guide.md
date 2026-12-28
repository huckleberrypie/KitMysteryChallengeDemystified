# Modding guide

A package changes the game or adds to it, without touching the files of the game. This page explains how packages are built, tested and shared. Four more guides go into detail:

| Guide | For |
|---|---|
| [making-characters.md](making-characters.md) | Models, textures and animations for Kit and other people |
| [making-areas.md](making-areas.md) | Places: floors, walls, cameras, traps, things to tap, spots for people |
| [lua-scripting.md](lua-scripting.md) | What happens in a place: conversations, scenes, items, saving |
| [making-mysteries.md](making-mysteries.md) | A mystery of your own, with evidence, an accusation and an ending |

Contents: [Use a package](#use-a-package) · [The samples](#the-samples) · [Your first package](#your-first-package) · [Folders](#folders) · [mod.xml](#modxml) · [Several packages](#several-packages) · [Texts, screens and sounds](#texts-screens-and-sounds) · [Songs of your own](#songs-of-your-own) · [Test and repair](#test-and-repair) · [Saved games](#saved-games) · [Limits for scripts](#limits-for-scripts) · [Share it](#share-it) · [Not possible yet](#not-possible-yet)

## Use a package

1. Put the folder or the zip file into `mods`, beside `kit-mystery.exe`. A zip file does not have to be unpacked.
2. Start the game and choose **Mods** in the main menu.
3. Switch the package on and choose **Apply**. The game begins again with it.

All packages are off at first. The choice is remembered. Left and right change the order, which matters only if two packages change the same thing.

A package with a mistake cannot be switched on, and the screen says why. The game always starts without it.

## The samples

Three packages show how it is done. They have a repository of their own; [Mods](../README.md#mods) says how to get them into the game. Copy them and change them: they are the quickest way to your own.

| Package | What it shows |
|---|---|
| `detective_kit` | Kit in a trench coat: a new model, a new texture and seven animations. It only replaces files and needs no script. |
| `meme_plaza` | A new place with its own robot. Six cameras, seven traps, invisible regions, ten people and animals, two items, new texts, and an add-on that puts the robot into the front yard of the game's own mysteries. |
| `lilac` | A small mystery, "The Lilac Letter": three places of the game, four people, six pieces of evidence, a question and an ending. It has no models, only texts, scripts and pictures. |

| ![Detective Kit](images/mod-detective-kit.png) | ![Meme Plaza](images/mod-meme-plaza.png) |
|---|---|

In their repository, each has a folder `source` with the Blender files or drawings. The copies beside `kit-mystery.exe` are without them. The samples contain no files of the game. All three are in the public domain (CC0 1.0), so you can build on them as you like.

There are two ways to Meme Plaza: talk to the robot in the front yard, or choose **Free Play** in the menu. Free Play is there while a package with a place of its own is switched on, and lists the places of packages then. The places of the game join the list when one notebook has all six mysteries solved.

The Lilac Letter is in the list **User Mysteries**, below the three notebooks.

## Your first package

This one adds a line to the typewriter in the attic. It needs a text editor and five minutes.

Make a folder `hello_attic` with two files.

**`mod.xml`**

```xml
<mod id="hello_attic" name="Hello, attic" version="1.0" api="1" author="Your name" license="CC0-1.0">
  <description>The typewriter has something to say.</description>
</mod>
```

**`addons/Scripts/Scripts_Attic.lua`**

```lua
local before = Area.Typewriter_OnTap      -- what the game does

function Area.Typewriter_OnTap()
    Dialog("<font=ArialGreen>Somebody has left a sheet of paper in it.</font>")
    if before then before() end
end
```

Start the game with it:

```
zig-out\bin\kit-mystery.exe --devtilde --mod path\to\hello_attic --area Attic
```

Walk to the typewriter and use it. Then change the text, save the file and press **F5** in the game. The new text is there at once. `--devtilde` is for people who make mods: without it, F5 does nothing.

`addons/Scripts/Scripts_Attic.lua` runs directly after the game's own `Scripts\Scripts_Attic.lua`. The original stays as it is, so other packages can add something to the attic as well.

## Folders

```text
hello_attic/                    or hello_attic.zip
  mod.xml                       required
  game/                         files that replace those of the game, or join them
    actors/kit/Kit_stand.dss
    areas/Hello_Barn/Hello_Barn.dss
    Actors/Hello_Clara.lua
    Scripts/Scripts_Hello_Barn.lua
    Dialogs/English/Dialogs_Hello_Barn.lua
  addons/                       scripts that run after the original of the same name
    Scripts/Scripts_Attic.lua
  case/                         only for a mystery: what happens in each place, evidence, clue book
    Attic.lua
  ui/                           texts, screens, pictures
    texts.xml
    barn.png
  source/                       anything else is ignored: Blender files, notes, README
```

| Folder | Rule |
|---|---|
| `game/` | Has the same structure as the files of the game. A file with the name of an original one takes its place. Any other file is new. |
| `addons/` | Only `.lua`. The path has to be that of an existing script. |
| `case/` | Only `.lua`, and only together with `<case>` in `mod.xml`. See [making-mysteries.md](making-mysteries.md#the-folder-case). |
| `ui/` | Only `.xml`, `.png` and `.dstex` |

To see the structure of the game, unpack your own copy with [`kit-extract`](../README.md#game-files) and `--gamedata`.

Upper and lower case do not matter in names of files, and `/` works on every system. One file can have 64 MB, a package 512 MB.

**Put the id of your package into every new name**: places, people, items, variables. All packages share one set of names, and two of them could otherwise use the same.

## mod.xml

A complete example, from Meme Plaza:

```xml
<mod id="meme_plaza" name="Meme Plaza" version="1.0" api="1" author="..." license="GPL-3.0-or-later">
  <description>A small square where everybody has caught a joke that has not been invented yet.</description>
  <area name="Meme_Plaza" title="Meme Plaza" map="plaza.png" music="Generic_Outdoor1" entry="Entry01"/>
  <save flags="Flag_Meme_Plaza_Seen Flag_Meme_Plaza_Gate" numbers="Number_Meme_Plaza_Respects"
        items="Item_Meme_Plaza_Egg Item_Meme_Plaza_Spoon"/>
</mod>
```

### `<mod>`

| Attribute | Rule |
|---|---|
| `id` | Lower-case letters, digits and `_`, begins with a letter, 24 characters at most. Never change it: saved games use it. |
| `name` | What players see |
| `version` | 16 characters at most, no spaces, for example `1.2` |
| `api` | Always `1`. If the rules on this page ever change, the number tells the game which ones you mean. |
| `author`, `license` | Shown in the Mods screen. Without a licence nobody knows what may be done with your work. |

### Inside `<mod>`

All of these can be left out. All but `<description>` and `<case>` can occur several times.

| Element | Meaning |
|---|---|
| `<description>` | One or two sentences for the Mods screen |
| `<needs mod="old_barn" version="1.2"/>` | This package has to be on, in this version or a later one. It is loaded first. |
| `<conflicts mod="old_barn"/>` | Cannot be used together with this package |
| `<area name title map music entry/>` | A new place. `name` is the name of its folder and of its model. `title` appears when Kit arrives and in the list of Free Play. `map` is a picture in `ui/`, shaped 4:3, for Kit's map. `music` is a [song of the game](lua-scripting.md#sounds-and-music) or [one of yours](#songs-of-your-own). `entry` is the node where Kit begins if nothing else is said. Only `name` is required. |
| `<outfit actor name flag/>` | One more line in Kit's trunk, see [An outfit](making-characters.md#an-outfit-for-the-trunk). With `flag`, she can wear it only after a script has set this variable to true. |
| `<case title area entry player picture proofs>` | A mystery of your own, with `<page picture text/>` inside for its ending. See [case and page](making-mysteries.md#case-and-page). Places in the same package belong to the mystery and are not in Free Play. |
| `<save flags numbers items/>` | The variables that a notebook has to keep, see [Saving](lua-scripting.md#variables-and-saving). Separate names with spaces. |

An element or attribute that is not in these tables is reported as a mistake, with file and line.

## Several packages

- Packages are laid over the game in the order of the Mods screen, those in `<needs>` first.
- If two contain the same file in `game/`, the later one wins. The Mods screen and the log name such files.
- **Add-ons never replace each other.** They all run, in that order. So write an add-on instead of a changed copy of a script of the game wherever you can.
- An add-on should keep what was there before, as `hello_attic` does with `before`. Otherwise it switches off what the game and other packages do there.

## Texts, screens and sounds

**Texts.** `ui/texts.xml` replaces parts of texts of the game, wherever they are shown, and gives names to things. The rules are in [ui/README.md](../ui/README.md#texts-of-the-original-game).

```xml
<texts>
  <replace><was>Meet Outfit</was><now>Purple dress</now></replace>
  <name of="Hello_Barn_Door">Barn door</name>
</texts>
```

**Screens.** `ui/screens/NAME.xml` replaces a screen of the game or adds one, `ui/theme.xml` changes colours and skins, and `ui/widgets.xml` adds templates and functions. Each needs only what is different. Everything about them is in [ui/README.md](../ui/README.md). A package cannot bring fonts or SVG files.

**Sounds and songs.** A file in `game/sounds` or `game/musics` with the name of an original one replaces it. The names and numbers are in [sounds.xml](../ui/sounds.xml), the formats in [sound-format.md](sound-format.md). More sounds than the game has cannot be added yet, but more songs can.

## Songs of your own

There are two kinds, and a package can have both:

| | Recording | Note file |
|---|---|---|
| File | `.ogg` (Ogg Vorbis) | `.music`, with a `.sample` file for each new instrument |
| Made with | Any music program, or Audacity to convert other files | [OpenMPT](https://openmpt.org) and the converter of the [Webfoot DS tools](https://github.com/huckleberrypie/WebfootDSTools) |
| Sounds like | Whatever you recorded | The songs of the game: ten notes at a time |
| Size | About 1 MB for a minute | A few KB, and what your instruments need |

The files go into `game/musics`. `ui/sounds.xml` gives each song a name:

```xml
<sounds>
  <song name="Hello_Garden_Waltz" file="musics/waltz.ogg" loop="12.5"/>
</sounds>
```

Then the name works like those of the game: `music="Hello_Garden_Waltz"` in an `<area>`, or `MusicPlay(Music.Hello_Garden_Waltz)` in a script. Put your id into the name, so that it cannot meet a song of another package. A song with the name of one of the game, such as `Menu`, takes its place everywhere.

### Recordings

| Attribute | Meaning |
|---|---|
| `name`, `file` | Required. The name has letters, digits and `_`, 31 at most. |
| `loop` | The second at which the song goes on after its end, for example after an introduction. Without it, it begins from the start. |
| `gain` | How loud, from 0.01 to 4. Without it 1, which suits a recording that was made as loud as usual. |

- One or two channels, 8000 to 192000 samples a second. Quality 4 or 5 at 44100 is plenty. Opus files, which may end in `.ogg` too, do not work.
- The game decodes the file while it plays and keeps only the file itself in memory. On the PS Vita, all packages together should stay below 16 MB. Above that, the game stops for a moment when a song begins.

### Note files

1. Open a MIDI file or a module in OpenMPT, or write a song. MIDI files have no sounds, so give each part an instrument: a sample of your own, or one of the game (see below).
2. Save it as *Impulse Tracker (.it)*.
3. Convert it. This writes the files and the `<song>` with everything it needs:

   ```
   python it_to_music.py waltz.it mods/hello_garden -n Hello_Garden_Waltz
   ```

The converter follows the module note by note and lists what the game cannot do: more than ten notes at a time, two effects on one note, arpeggios, tremolo and filters. Doing it again replaces the song.

**The instruments of the game.** `music_to_it.py` turns the songs of the game into modules, each with all 26 instruments. Take one, delete its notes and write your own. The converter recognizes these instruments, and your package only refers to them. If you change one, it counts as a new instrument and goes into your package as a file, with a sound of the game in it. Do not share that.

What the converter writes into `ui/sounds.xml` looks like this. `tempo`, `speed` and `order` are explained in [sound-format.md](sound-format.md#music). The numbers of the instruments count only inside the song; 0 to 25 are those of the game.

```xml
<song name="Hello_Garden_Waltz" file="musics/hello_garden_waltz.music" tempo="125" speed="6" order="0 1 2 1">
  <instrument id="26" name="Music box" file="musics/hello_garden_waltz_26.sample" rate="22050" loop="1200"/>
</song>
```

`--check` plays every song once from beginning to end and reports damaged files.

## Test and repair

| What | How |
|---|---|
| Start with a package that is not in `mods` | `--mod PATH`. It can be given several times, also together with packages from the folder. |
| Start in a place, without saving | `--area NAME`, and `--entry NODE` for another spot |
| See changes at once | Start with `--devtilde` or `--dev`. Then **F5** reads the packages, the interface and the place again. Kit stays where she is. If there is a mistake, everything stays as it was and the reason is shown. Only changes to the six scripts with which the game starts (such as `Commands.lua`) need a restart. |
| Start in a mystery, without saving | `--mystery ID`, with the id of the package. Together with `--area`, in another of its places. |
| See traps and the boxes of things to tap | **F4**, with `--devtilde` or `--dev`. **F3** shows where Kit is. |
| Try a command | `--devtilde`, then the key left of 1. Type `help`, or Lua such as `LuaVar.Item_Money`. |
| Read the log | `--dev` opens it in a window of its own |
| Look for mistakes without playing | `kit-mystery --check --mod PATH` |
| Try everything in a place automatically | `kit-mystery --hidden --fast --mod PATH --area NAME --auto "wait:20 tour"` taps everything, steps on every trap, and reports errors and scripts that never end |

A script error is shown in a red bar, for example `hello_attic: addons/Scripts/Scripts_Attic.lua:4: ...`. The number is the line. The game goes on.

`--check` finds, among other things:

- missing models, textures and pictures
- traps without a function, and functions for things that do not exist
- lines of dialog that a script uses but no file contains
- variables that are used but not in `<save>`
- names that do not contain your id
- mistakes in a mystery, see [Test it](making-mysteries.md#test-it)
- files that are copies of files of the game

A *problem* has to be repaired. A *note* is something to think about.

## Saved games

- A notebook keeps the variables from `<save>`. Those of packages that are off at the moment are kept too, so nothing is lost if a player switches a package off for a while.
- The game saves whenever Kit enters a place. Something that she collects is safe as soon as she goes through the next door.
- A mystery of a package has a save of its own and does not touch the notebooks.
- If Kit was in a place of a package that is off now, the game says so and offers to go on in the front yard.
- Free Play and `--area` switch saving off until the player returns to the main menu.

## Limits for scripts

People will use packages from strangers, so scripts cannot reach anything outside the game.

- There is no access to files, programs or the network: `io`, `os`, `package`, `require`, `debug`, `loadfile`, `load`, `coroutine`, `setfenv`, `getfenv`, `collectgarbage` and `newproxy` do not exist.
- Scripts have to be text. Compiled Lua is refused.
- A script that does not end is stopped after 50 million steps, and one that uses more than 64 MB of memory is stopped as well.
- Zip files with paths such as `../`, with links, passwords, or two names that differ only in capitals are refused. Nothing from them is ever written to the disk.

This makes packages much safer, but it is no guarantee. A package can also change the story in any way it likes.

## Share it

1. Run `kit-mystery --check --mod PATH` until there are 0 problems.
2. Zip the folder. `mod.xml` has to be at the top of the zip file, or inside one folder. Leave out large source files if you like: the game ignores them.
3. Try the zip file itself: `kit-mystery --mod my_package.zip`.

**Share only your own work.** A package must not contain files of the game, and neither edited copies of its models, textures or scripts. The people, places and textures of the game can be *used* by their names without being in the package: Meme Plaza invites Aunt Millie and Roger this way. The same goes for songs, pictures and texts of others, also if you play or arrange a song yourself. Remember that this is a game for children.

## Not possible yet

- New spots, cameras or doors in the places of the game. An add-on can use nodes that are there already; see [Connect it to the game](making-areas.md#connect-it-to-the-game).
- People who ride on something that moves
- Sounds in addition to those of the game, and `.wav` files. [Songs](#songs-of-your-own) can be added.
- PNG files as textures of models. The Blender add-on writes `.dstex` by itself, and [`kit-dstex`](../README.md#textures) converts single files.

What is planned is in [modding-plan.md](modding-plan.md).
