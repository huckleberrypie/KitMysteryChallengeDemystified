# Kit Mystery Challenge: Demystified

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/kitmysterychallengedemystified)
[![State of the build](https://github.com/huckleberrypie/KitMysteryChallengeDemystified/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/huckleberrypie/KitMysteryChallengeDemystified/actions/workflows/build.yml)

*Some people would like to forget that this game exists. I'd rather it stayed playable.*

Fan-made cross-platform port of *American Girl: Kit Mystery Challenge!*, a Nintendo DS-exclusive game originally released in 2008 by Webfoot Technologies and THQ to tie in with American Girl's [Kit Kittredge doll](https://americangirl.wiki.gg/wiki/Kit_Kittredge) and associated collection.

The engine seeks to reimplement Webfoot's DS game engine and its associated file formats (.dss, .dstex...) and runs natively on the platforms it is built on; no DS hardware emulation is involved. See Docs folder or the sections below for details.

**This port DOES NOT include any copyrighted game files. You need to supply your own ROM from a legally-obtained cartridge.** *Kit Mystery Challenge* carts may be a little hard to come by on the secondary market but you might be able to [search one off eBay](https://www.ebay.com/sch/1249/i.html?_nkw=kit+mystery+challenge+ds&_from=R40&LH_TitleDesc=1&_fcid=1) which shouldn't be that expensive. Copy the ROM to where you saved the game, run `kit-extract.exe PATH\TO\GAME.nds --gamedata-pak` and it will create a `gamedata` folder for you with the `FileSystem.pak` already prepared. Run the game, and enjoy.

Once you have the cart, use a [modded 3DS](https://3ds.hacks.guide) with [GodMode9](https://3ds.hacks.guide/godmode9-usage.html) installed to dump a fresh ROM with the filename AMERICANGRL2_CAME78_00.nds. A small program takes the needed files out of your ROM, see [Game files](#game-files).

![The title screen](docs/images/title.png)

| ![A conversation in the attic](docs/images/dialog.png) | ![The evidence](docs/images/evidence.png) |
|---|---|
| ![The list of cases](docs/images/menu-cases.png) | ![The piggy bank](docs/images/piggy-bank.png) |

- All six mysteries, from the first page to the score sheet
- 60 pictures per second in any window size, up to 32:9
- Keyboard and mouse, or Xbox, PlayStation and Nintendo Switch controllers, with modern or classic controls
- Menus made for one screen, in [XML files](ui/README.md) that can be changed while the game runs
- [Mods](docs/modding-guide.md): new clothes, characters, places and whole mysteries
- Thirteen [achievements](docs/achievements.md), also for RecompLauncher and as trophies on the PS Vita

It is tested on Windows, and the PS Vita version on a console and in an emulator, see [Systems](#systems).

## Build and run

You need [Zig 0.17](https://ziglang.org/download/) and nothing else. The first build downloads SDL3 and Lua 5.1.5, so it needs a network connection once. In the folder of this repository:

```
zig build
zig-out\bin\kit-extract.exe PATH\TO\GAME.nds --gamedata-pak
zig-out\bin\kit-mystery.exe
```

The second line is only needed once. Everything that the game needs is then in `zig-out\bin`:

| In `zig-out\bin` | Where it comes from |
|---|---|
| `kit-mystery.exe`, `kit-extract.exe`, `kit-dstex.exe` | The build |
| `ui` | The build copies it from [ui](ui/README.md) |
| `mods` | Packages that change the game, see [Mods](#mods). If you have the samples, the build copies them, without their Blender files and drawings. Your own packages in this folder are left alone. |
| `LICENSE`, `THIRD-PARTY-LICENSES.txt` | The licence of this port, and those of the libraries in it, copied as well |
| `gamedata` | You make it once with `kit-extract`, see below. The build does not touch it. |

The game looks for `ui`, `mods` and `gamedata` beside itself and nowhere else, so the folder `bin` can be copied or moved as a whole. `kit-mystery.pdb` is only for debugging.

**Change interface files in `ui`, not in `zig-out\bin\ui`.** Each build replaces changed files there. Start the game with `zig build run` to try changes: it then reads `ui` directly, and F5 shows them at once. (It starts the game with `--devtilde`, see [Console](#console).)

## Game files

The build makes a second program, `kit-extract`. It takes the game files out of your own ROM and puts them into the folder `gamedata` beside itself, where the game looks for them. Do one of these:

```
zig-out\bin\kit-extract.exe PATH\TO\GAME.nds --gamedata-pak
zig-out\bin\kit-extract.exe PATH\TO\GAME.nds --gamedata
```

| Option | What is in `gamedata` afterwards | Good for |
|---|---|---|
| `--gamedata-pak` | `FileSystem.pak`, one file with 10 MB | Playing |
| `--gamedata` | The 2,029 files from it, 29 MB | Looking at the files and changing them |

The game takes both forms and is equally fast with them. If there are both, a loose file comes before the one in the archive. So one changed file beside `FileSystem.pak` is enough to replace it. To use nothing but the archive, start with `--data` and the path of the `.pak` file.

On Windows you can also drop the ROM or `FileSystem.pak` on `kit-extract.exe`. It then asks what to do.

`kit-extract` can do more:

| Command | Result |
|---|---|
| `kit-extract ROM.nds [FOLDER]` | The parts of the ROM: header, both programs, overlays, banner and files. Tested with this game and with an invented ROM with overlays and nested folders, so it should work with other DS games, too. |
| `kit-extract FileSystem.pak [FOLDER]` | All files of the archive |
| `--overwrite` | Replaces files that are there already and are different. Without it they are left alone and counted, because they may be your own work. |
| `--setup` | For [launchers](#launchers): `--gamedata-pak --overwrite`, with messages that they can read. Without a file it checks what is there already. |
| `--names LIST` | A text file with more paths, for a changed archive. A file without a known name is called after its number, such as `1A2B3C4D.bin`; the game finds it nevertheless. |

## Mods

Packages can replace models, textures, texts, screens and scripts, and add places, people, outfits and whole mysteries. They are folders or zip files in `mods`, and all of them are off until the player switches them on in the main menu under **Mods**.

Three samples show what is possible. They can be found at the [WebfootMods](https://github.com/huckleberrypie/WebfootMods) repository:

| Sample | What it does |
|---|---|
| `detective_kit` | Kit in a trench coat |
| `meme_plaza` | A new place. A robot in the front yard shows the way, or choose **Free Play**. |
| `lilac` | A small mystery, "The Lilac Letter", with three places, four people and six pieces of evidence |

To get them, put that repository beside this folder under the name `mods`, and build again. If it is somewhere else, use `zig build -Dmods=PATH`. The build then copies them to `zig-out\bin\mods`, and `zig build check` and `zig build play` test them, too. Without them everything else works in the same way.

**User Mysteries** is in the list of notebooks, below the three, while a package with a mystery is switched on. These mysteries are open from the start. Each has a save of its own, begins with the money and things of a new notebook, and does not count towards the six.

**Free Play** takes Kit straight to a place, without saving, and what she solves there does not count. It is in the main menu, and nowhere else, in two cases:

- A notebook has all six mysteries solved. Then every place is open, with the people of any mystery. The two test rooms that Webfoot left in the game are among them.
- A package with a place of its own is switched on. Until the six are solved, only such places are in the list.

How to make packages is in the [modding guide](docs/modding-guide.md). For models you need the Blender add-on in the [WebfootDSTools](https://github.com/huckleberrypie/WebfootDSTools) repository.

Additional sample mods can be found here in [this Google Drive folder](https://drive.google.com/drive/folders/1kbEjt_vnZ6VlKdEDEWfChuCwUTjqrmru?usp=sharing). Download the folders then copy them all to the /mods directory. Start the game, enable them through the Mods menu, and you should be good to go.

## Logos at the start

The game begins with the logos of THQ, Webfoot and American Girl from its own files, then shows the title. Enter, A or a click goes on to the next one.

To show another picture in the place of a logo, put a PNG file with one of these names into the folder `ui` beside the program:

| File | Takes the place of |
|---|---|
| `THQ.png` | THQ |
| `WF.png` | Webfoot |
| `AG.png` | American Girl |

- The picture is shown as large as the window allows and keeps its proportions, so 1920 x 1080 pixels fill most screens. Clear parts and the space beside it get the colour of the original: black, or the red of American Girl.
- If the file is empty or damaged, the original logo appears. The log names a damaged one.
- The build does not touch these files in `zig-out\bin\ui`. They are not part of this project, because the logos belong to their owners.

Order, times and names are in `ui/screens/intro.xml`.

## Textures

The third program, `kit-dstex`, turns the textures of the game (`.dstex`) into PNG pictures and back:

```
zig-out\bin\kit-dstex.exe Kit_Meet_Clothes.dstex
zig-out\bin\kit-dstex.exe Kit_Meet_Clothes.png --overwrite
```

The new file goes beside the old one. On Windows you can also drop files or a folder on `kit-dstex.exe`.

| Command | Result |
|---|---|
| `kit-dstex FILE...` | Each `.dstex` becomes a PNG, each PNG a `.dstex`. `*.png` works, too. |
| `kit-dstex FOLDER` | The same for all textures or pictures in a folder and the folders inside. The results go to `FOLDER_png` or `FOLDER_dstex`. If the folder has both kinds, add `--to png` or `--to dstex`. |
| `-o OUT` | A name for the new file, or a folder for the new files |
| `-f FORMAT` | The format of new textures: `pal4`, `pal16`, `pal256`, `a5i3`, `a3i5` or `direct`. Without it, the smallest one that suits the picture is taken. |
| `--overwrite` | Replaces files that are there already and are different. Without it they are left alone. |

Each side of a texture has 8, 16, 32, 64, 128, 256, 512 or 1024 pixels. Colours are rounded to 32 steps of red, green and blue, and a texture with a palette has 256 colours at most. The program says when it had to reduce them. The textures of the game do not change on the way to PNG and back.

To see a changed texture in the game, put it into `gamedata` with the folder and the name of the original, for example `gamedata\Actors\Kit\Kit_Meet_Clothes.dstex`.

## Systems

| Target | State |
|---|---|
| Windows x86_64 | Built and tested |
| Linux x86_64 | Built as a [package](#packages), from Windows and on [GitHub](#builds-on-github). The programs start there on Ubuntu, but nobody has played the game on Linux yet. |
| macOS | Cannot be cross-built without Apple's SDK. Build it on a Mac, or pass the SDK paths that the SDL package asks for. On [GitHub](#builds-on-github) it builds, passes the unit tests and starts, but nobody has played it on a Mac yet, and there is no package. |
| PlayStation Vita | Built from Windows as a [package](vita/README.md) and played to the end in the emulator Vita3K. Runs on a real console with 60 frames per second, and three of the six mysteries have been tested there |
| Android | Planned |
| iOS | Same as macOS |
| Commodore 64 | Forget about it |
| ENIAC | Are you kidding me? |

### Packages

These two commands make the files for a release. Both work on Windows:

```
zig build package -Dtarget=x86_64-windows-gnu
zig build package -Dtarget=x86_64-linux-gnu
```

They are then in `zig-out`: `kit-mystery-VERSION-windows-x86_64.zip` and `kit-mystery-VERSION-linux-x86_64.tar.gz`.

- **What is in them:** the three programs, `ui`, the licences, [recomplauncher.json](#launchers), and a guide for players, [README-WINDOWS.txt](package/windows/README-WINDOWS.txt) or [README-LINUX.txt](package/linux/README-LINUX.txt).
- **What is not:** files of the game, and mods. The [samples](#mods) are offered in their own repository. The packages are made from the sources and never from `zig-out`, so your `gamedata` and your [logos](#logos-at-the-start) stay out, too.
- **Where they run:** Windows 10 or newer, and Linux with glibc 2.31 or newer, which means from 2020 on.

The PS Vita has a command of its own, `zig build vita`. It needs VitaSDK, see [vita/README.md](vita/README.md).

Always give the target, and do not pass on the programs in `zig-out/bin`. A plain `zig build` uses everything that your processor can do, so they may crash on another PC.

`VERSION` is the one in `build.zig.zon`. Change it there for each release. Whatever is in `package/windows` or `package/linux` goes into that package.

### Builds on GitHub

After each push to `main`, and for each pull request, GitHub makes the packages for Windows, Linux and the PS Vita by itself. Changes that only touch documents are left out. The packages are on the "Actions" page of the repository: open a run and look under "Artifacts". The button "Run workflow" starts one by hand. What it does is in [build.yml](.github/workflows/build.yml).

- **Tested there:** `zig build test`, and whether the packed programs for Windows and Linux start and can convert a texture.
- **Not tested there:** everything that needs the files of the game, because those must never be uploaded. Run `zig build check play` on your own PC before a release.
- **macOS** is a trial: the game is built and tested, but there is no package, and a failure does not count.
- **Nothing is released by itself.** Releases are still made by hand.

If you change the version of Zig, change it in `build.yml`, too.

### Launchers

[recomplauncher.json](recomplauncher.json) tells [RecompLauncher](https://github.com/elripalda/RecompLauncher), and other launchers that read this file, how to set up the game: the player chooses the ROM, the launcher checks it and runs `kit-extract --setup`, and Play starts the game. The most important options are on the page of the game in the launcher, too. What can be in the file is in the [guide for developers](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md).

- **Only the file in a package counts.** Launchers do not read the one in this repository. `zig build package` puts it into both packages.
- **Saves and options** are then in `recompdata/saves` in the folder of the game, where the launcher can back them up, and not in the folder of your user account. RecompLauncher names the folder in the environment variable `RECOMPLAUNCHER_DATA`; `--saves` goes before it. To take notebooks along that you began without the launcher, copy the `.txt` files there.
- **Mods** go into `mods` beside the program, as always. The launcher has a button that opens the folder.
- **Achievements** need a list on the website of the launcher, see [docs/achievements.md](docs/achievements.md#recomplauncher).
- **If you rename an option** in `src/screens.c`, or change what its numbers mean, change `recomplauncher.json` as well.

### Icons

The icons are `ui/kit-mystery.png`, `ui/kit-extract.png` and `ui/kit-dstex.png`, squares with at least 256 pixels on each side. For Windows, the build turns them into `.ico` files and puts them into the programs. Linux programs cannot hold an icon. There, the window of the game gets it when it opens, and `add-to-menu.sh` in the package adds the game to the menu.

## Options

| Option | Meaning |
|---|---|
| `--area NAME` | Start in an area, for example `--area HoboJungle`. |
| `--area path\file.dss` | Load any area model. Its textures must be in the same folder. If no script has the same name, you can walk around but nothing reacts. |
| `--mystery 1..6` | Which case's scripts to use. |
| `--mystery ID` | The mystery of a package. Without `--area`, it starts where the mystery begins. |
| `--entry NODE` | Start node. The default is the area's first entry. |
| `--player ACTOR` | `Kit`, `KitOveralls`, `KitSchool` and so on. |
| `--data PATH` | `FileSystem.pak`, or a folder with it or with the files from it. The default is `gamedata` beside the program. |
| `--ui DIR` | The interface files. The default is `ui` beside the program. |
| `--menu` | Start at the main menu, without the logos and the title. |
| `--mod PATH` | Use this package too, a folder or a zip file. Can be given several times. |
| `--no-mods` | Use no package, whatever is switched on. |
| `--mods DIR` | The folder with the packages. The default is `mods` beside the program. |
| `--saves DIR` | Folder for the save slots and options. |
| `--size WxH` | Size of the window for this run. The size in the options stays as it is. |
| `--ui-scale N` | Size of the interface in percent for this run, from 100. The size in the options stays as it is. |
| `--profiler WHERE` | Show where the time of a frame goes: `screen`, `file` or `both`, see [Profiler](#profiler). |
| `--cpu-skins` | The processor moves people and animals, not the graphics chip. Slower, for comparisons. |
| `--keep MB` | Places that Kit has left stay in memory as long as all models and textures together need no more than this, and a thread reads the archive and the packages ahead. For systems with slow files: the Vita uses 48. The default on a PC is 0, which means neither. |
| `--dev` | Open a console window beside the game, and let F3, F4 and F5 work, see [Console](#console). |
| `--devtilde` | Let the tilde key open a console in the game, and F3, F4 and F5 work, see [Console](#console). |
| `--check` | Load every model, texture, script and interface file, then quit. With `--mod`, look for mistakes in the package as well. |
| `--play FILE` | The automated player goes through this list of steps. `--controls`, `--seed` and `--quiet` go with it, see [tests/play/README.md](tests/play/README.md). |

Starting with `--area` or through Free Play turns saving off, so a test cannot damage a save slot. It is on again when you return to the main menu.

## Picture

Options, Picture has these settings:

| Setting | Choices |
|---|---|
| Display | Window, borderless full screen, or exclusive full screen. F11 and Alt+Enter change between the window and the kind of full screen that was used last. |
| Window size, Resolution | A size for the window, or a resolution of the monitor for exclusive full screen. Borderless full screen always has the resolution of the desktop. |
| Anti-aliasing | Off, FXAA or MSAA 4x (at first). FXAA also smooths edges inside textures, such as leaves and fences, but makes the picture a little softer. Texts and menus stay sharp with both. |
| Interface size | 100 % (at first), 115 %, 130 % or 150 %, for texts, menus and prompts. Useful on a small screen or from a distance. In narrow windows, such as 4:3, it grows less, so that everything still fits. Screens of packages grow only if they are made for it. |

**Recording.** ShadowPlay and the overlay of the NVIDIA app recognise the game by the name of its file. Do not rename `kit-mystery.exe` to `kit.exe`: that is also the name of a program by NVIDIA, Omniverse Kit, and the driver would treat the game like that one and not record it.

Display and size change only with "Apply". After a change to exclusive full screen, the game asks whether to keep the picture. Without an answer it goes back after 15 seconds, in case the monitor shows nothing.

The interface fits every window from square to 32:9. Nothing is stretched: a wider window shows more of the place.

## Sound

The game plays the original songs and sounds from its own files. No recordings are needed and no sound hardware is emulated. How the files are built is in [docs/sound-format.md](docs/sound-format.md).

| Setting in Options, Sound | Meaning |
|---|---|
| Music, Sound | Volume from 0 to 7. At first 4 and 7, as in the original. |
| Sound quality | "Smooth" (at first) rounds off the samples, which have low rates. "Raw" plays them as they are, with more hiss. |

`ui/sounds.xml` holds the rates, the loops, the tempo and order of the songs, and the overall level. The original has these numbers in its program instead of its files. With `--devtilde`, F5 reads the file again. [Mods](#mods) can bring songs of their own, as notes or as `.ogg` recordings, see the [modding guide](docs/modding-guide.md#songs-of-your-own).

If there is no loudspeaker, the game runs without sound. If one is connected later, the sound comes on.

To listen to something, type it into the [console](#console), for example `MusicPlay(Music.Hobo_Jungle)` or `SoundPlay(Sounds.horn01)`. The names are in `ui/sounds.xml`.

## Achievements

The main menu lists them under **Achievements**. The three notebooks count, Free Play and the mysteries of packages do not. How each one is earned, the list for RecompLauncher and the trophies of the PS Vita are in [docs/achievements.md](docs/achievements.md).

## Console

The game shows no console window. There are two ways to get one:

- `kit-mystery.exe --dev` opens a window of the system beside the game. It shows the log and takes commands. Closing it ends the game. If the output of the program is redirected, the log goes there instead and no window opens.
- `kit-mystery.exe --devtilde` starts the game as usual. The key left of 1 (the tilde key on a US keyboard) pulls the console down over the picture, and the same key or Esc closes it. While it is open the game goes on, but gets no input. Up and Down bring back earlier lines, Page Up, Page Down and the mouse wheel scroll. Shift with the key types a tilde.

With either of them, three more keys work:

| Key | What it does |
|---|---|
| F3 | Debug information, with the memory in use |
| F4 | The boxes of traps and of things that can be used |
| F5 | Reads the interface files and the packages again |

Both take the same commands:

| Command | What it does |
|---|---|
| `help` | List the commands |
| `area NAME [MYSTERY] [NODE]`, `areas` | Go to an area, without saving; list the areas. `MYSTERY` is a number or the id of a package. |
| `where`, `actors`, `things` | Place of Kit; who is here; what can be used here |
| `spots [TEXT]` | Names of the spots in this place where a script can put people, for example `spots Spawn` |
| `tap NAME` | Use a thing or talk to somebody |
| `give ITEM [NUMBER]` | For example `give Money 250` |
| `noclip` | Walk through walls |
| `debug`, `boxes`, `reload`, `mem` | The same as F3, F4 and F5; memory in use |
| `clear`, `quit` | Empty the console; end the game |

Anything else is run as Lua and the result is shown, for example `LuaVar.Item_Money` or `opt.fps = true`.

The commands can give things to Kit, and [achievements](docs/achievements.md) with them. RecompLauncher counts a session as "Casual" once a command was used.

`--help`, `--check`, `--play` and `--auto` write to the terminal that the program was started from.

## Profiler

A line `profiler 1` in `settings.txt` shows how long the processor and the graphics chip work on a frame and on what, with memory, disk and the reason for the last late frame. `profiler 2` writes the same into `profile.csv` beside it, one line per second, and `profiler 3` does both. It works on every system and is not in the options of the game. What the numbers mean is in [docs/profiling.md](docs/profiling.md).

## Controls

This is how the controls are set at first. Options, Controls offers two other kinds, see below.

| Keyboard and mouse | Controller (Xbox names) | Action |
|---|---|---|
| W A S D or arrows | Left stick, D-pad | Walk in that direction, as seen on the screen |
| Shift | RB, RT | Run |
| Click, or E near something | A | Look, talk, pick up, choose |
| Hold right mouse button | Right stick | Look around |
| F | Y | Look through Kit's eyes |
| Hold Z or the middle mouse button | Hold LT | Look closely, and aim at things |
| J, I | X, LB | Clue book, evidence |
| M | Right stick button (R3) | Map |
| T | Left stick button (L3) | Solve mode |
| L | Select (View, Back) | Past conversations |
| Esc | Start | Pause |
| Esc, Tab | B, LB and RB | In menus: back, change the page |
| F11, Alt+Enter | | Window or full screen |

The map shows the place where Kit is, from above. Point at a spot, or go to it with the D-pad, to read what is there.

In the chicken coop, eggs are dragged with the mouse. With the keyboard or a controller, move the golden arrow, then pick up and put down with E or A. Running with an egg breaks it.

All prompts, and the dialog lines that name a button, follow the device that was used last. For a controller they show pictures of its buttons, for the keyboard the names of the keys. The kind of controller is recognised by itself: Xbox One, PlayStation 3 or Nintendo Switch buttons. Newer and older controllers of the same maker get the same pictures, and those of other makers the ones they imitate, or else those of the Xbox. Several controllers can be connected; the one used last counts. A mouse that is only nudged does not switch the prompts back.

Options, Controls has three kinds of control:

| Name | Walking | Looking around | Using things |
|---|---|---|---|
| **Modern + Button Interactions Only** | Forward is where the camera looks | Moving the mouse, without a button. There is no pointer. | Only E or A: what is in the middle of the view, or what Kit stands in front of |
| **Modern + Click Interactions** (default) | In that direction on the screen | Hold the right mouse button | Click, E or A |
| **Classic Controls** | Up and down walk, left and right turn Kit, as in the original | Hold the right mouse button | Click, E or A |

With **Button Interactions Only**, hold the right mouse button and drag to look through Kit's eyes for as long as the button is held. A short right click, F or Y switches the view and leaves it so. A dot marks the middle of the view, and W A S D walk and strafe. A click only goes on in conversations. The pointer comes back in every menu and screen. In scenes of the scripts, and where a place has a fixed camera, the mouse does not turn the view.

**The closer look** works the same with every kind. While LT, Z or the middle mouse button is held, the view moves to Kit's eyes and zooms in. The right stick or the mouse aims, more slowly than usual, and the left stick or W A S D takes small steps. A or E uses the thing that the dot in the middle is on, up to 10 units away, even if something else is nearer to Kit. With the two kinds that have clicks, a click does the same. The dot does not have to be exactly on a small thing. Let go, and the camera returns behind Kit. How far it zooms is set by `<zoom times="2.5"/>` in `ui/theme.xml`.

Everything that can be used in the game can be used with a controller. Most things only need Kit to stand in front of them. Twelve need the closer look, or the mouse, because something else is always nearer or they are too far away.

"Mouse speed" applies to all three kinds.

With both modern kinds the camera belongs to the player. In the first kind only the mouse turns it. In the second, and with a controller, it drifts behind Kit while she walks, and waits for 1.5 seconds after the player has turned it. While a direction is held, Kit keeps her way even if the camera jumps or a door leads to another place.

Behind Kit, the camera stays below the ceiling: moving it up stops there, and if the ceiling gets lower, it glides down. Outdoors it still rises as far as before, except under awnings and porch roofs. Through Kit's eyes the view is free. The numbers are in `<camera>` in [ui/theme.xml](ui/theme.xml). Walls, doors and furniture beside the camera can still be cut open if they do not stop Kit herself.

Where there is little room, the camera moves in and out gently. It comes closer while the view turns towards a wall or a slope, before the wall is in the way. When there is room again, it waits a moment and then moves back out. Only if something wide would hide Kit, such as the mattress in the attic, it steps in front of it at once. `out` and `wait` in `<camera>` say how fast and how soon it moves back. Classic Controls keep the camera of the original.

The three notebooks are `slot1.txt` to `slot3.txt`. The mystery of a package is in `mystery_<id>.txt`, and the achievements are in `achievements.txt`.

If a notebook cannot be saved, the game says so, names the folder and lets you try again, play on or quit. If you play on, it tries again each time that Kit enters a place, and "Not saved" stays at the lower left until it works. A file that cannot be read is never treated as empty, and a damaged one is deleted only after you have agreed.

The options are kept in `settings.txt`, next to the save slots, with one `name = value` in each line. Files from version 0.2.1 and earlier, without the `=`, are read as well. The file appears when an option is changed for the first time. The two volumes are not in it, because the game's scripts store them with the slots.

## Tests

| Command | What it checks |
|---|---|
| `zig build test` | Compares the player controller with a trace of the original ARM code, tick by tick. Writes textures in every format and reads them back. Unpacks invented files of both kinds, the game's own and zip, whole and damaged. |
| `zig build check` | Starts the installed program with the files beside it and loads all 174 models, their textures, all 274 scripts, all songs and sounds and the interface files. Plays each song to its end without a loudspeaker. Fails if a script still mentions DS controls, if a text in `ui/texts.xml` fits nowhere, or if `ui/patches.lua` has a mistake. Then checks the [sample packages](#mods), if they are there. |
| `zig build play` | An automated player goes through mysteries 2 to 6 from the beginning to the ending, with nothing but controller input, and uses the twelve things that need the closer look. Fails if a step cannot be done or an ending does not come. See [tests/play/README.md](tests/play/README.md). With the [sample packages](#mods), it also plays the sample mystery and uses everything in Meme Plaza once. |
| `python tests/achievements.py` | Opens old notebooks and plays the part of RecompLauncher, also one that hangs up. Compares the list in [docs/achievements.md](docs/achievements.md) with the game. Needs Python 3.10. |
| `python tests/mods/packages.py` | Makes 108 packages in a temporary folder, good, wrong and hostile ones, and looks at what the game does with each of them. With `--fuzz 60`, a minute of random damage in models, textures, pictures and zip files of the [sample packages](#mods). Needs Python 3.10. |
| `kit-mystery --hidden --fast --area Attic --auto "wait:20 tour"` | Taps every target in the area and steps on every trap. Reports script errors and scripts that never end. |

`--auto` runs a list of steps. It begins in the attic, with `--menu` at the main menu and with `--intro` at the logos. `--hidden` shows no window and `--fast` does not wait for real time. With either of them nothing can be heard, but music and sounds run on without a loudspeaker. To test the real way to the loudspeaker in silence, set the environment variable `SDL_AUDIO_DRIVER` to `dummy` and leave out `--fast`.

| Step | Meaning |
|---|---|
| `area:NAME:MYSTERY[:ENTRY]` | Go to an area |
| `wait:N`, `skip:N` | Wait N ticks (30 per second); `skip` also clicks through dialogs |
| `up:N`, `down:N`, `left:N`, `right:N`, `run:N` | Hold a direction for N ticks |
| `stick:X,Y,N`, `look:X,Y,N` | Hold the left or the right stick for N ticks, -1 to 1 |
| `pad:NAME` | Press a controller button, SDL name: `a`, `b`, `x`, `y`, `back`, `start`, `leftstick`, `rightstick`, `leftshoulder`, `dpup` ... |
| `mouse:X,Y,N`, `rdrag:X,Y,N` | Move the mouse by X, Y pixels in each of N ticks; `rdrag` holds the right button meanwhile |
| `hold:NAMES` | Keep directions held during the next steps, for example `hold:up,run`. `hold:-` lets go. |
| `kind:NAME` | Show the buttons of `xbox`, `playstation` or `nintendo` |
| `axis:NAME,V` | Move an axis of the connected virtual controller, for example `axis:lefttrigger,1`, and leave it there |
| `connect:MAKER:MODEL` | Connect a virtual controller with these USB numbers and use it, for example `connect:054c:0268` |
| `tap:NAME` | Tap a node or actor by name |
| `click:X,Y`, `point:X,Y` | Mouse at a position, 0 to 1 across the window |
| `drag:X,Y,X2,Y2,N` | Press the mouse button at the first position and move to the second within N ticks |
| `key:NAME`, `type:TEXT` | Press a key, SDL name; type a text letter by letter |
| `text:TEXT` | Enter a whole text at once, as the keyboard of a console does. Write `~` for a space. |
| `open:SCREEN` | Open a file of `ui/screens` above the current screen |
| `fits:NAME` | Fail if something on the screen sticks out of the window or its paper, or if two texts lie on each other. NAME is only for the log. Use it with `--size`. |
| `fits:texts` | From here on, do the same for every text that somebody says |
| `tour` | Test the whole area, see above |
| `hold:closer` | Hold the button for the closer look, until the next `hold:` |
| `reach` | Count what can be used in the area with a controller, and name what needs the closer look. Anything out of reach counts as a failure. |
| `eval:CODE`, `expect:CODE` | Run Lua, or fail unless it is true. Write `~` for a space. `expect` also sees `movie`, `opt` and `hud`. |
| `ui:CODE` | Run Lua as a screen does, for example `ui:ui.use_mods("meme_plaza")` |
| `state`, `mem`, `shot:FILE.png` | Log the state or the memory in use, or save a screenshot |
| `sound`, `wav:FILE.wav` | Log which song and how many notes and sounds are playing; write all that would be heard from here on into a file. `wav` needs `--hidden`. |

The exit code is 0 only if there was no failure and no script error.

## Source

| File | Contents |
|---|---|
| `src/vfs.c` | Finds game files, loose or in the archive, ignoring upper and lower case |
| `src/mods.c`, `src/zip.c` | Packages: finding them, `mod.xml`, order, laying their files over those of the game; zip files |
| `src/mods_check.c` | What `--check` says about packages |
| `src/pak.c`, `src/pak_names.txt` | Reads `FileSystem.pak`; the names of its files, which the archive itself does not have |
| `src/dstex.c` | Reads and writes textures |
| `src/extract.c`, `src/convert.c` | The programs `kit-extract` and `kit-dstex` |
| `src/cli.c`, `src/png.c` | What these two share; PNG files |
| `src/dss.c` | Models: loading, animation, skinning, ray tests |
| `src/gfx.c` | All OpenGL code, textures, screenshots |
| `src/script.c`, `src/lundump_wf.c` | Lua host, engine commands, loader for the original bytecode |
| `src/area.c` | Areas, actors, cutscenes, camera, taps, traps |
| `src/phys.c` | Player controller of the original. The default steering in `src/area.c` drives it. |
| `src/gui.c`, `src/xml.c` | Interface toolkit: reads the XML files, layout, focus, mouse and keys |
| `src/screens.c` | Which screen answers for which movie, layers over the area, functions and data for the XML files |
| `src/dialog.c`, `src/backdrop.c`, `src/ui.c`, `src/svg.c` | Conversations and messages; the place behind the menus; text and pictures; SVG pictures |
| `ui/` | All screens, the theme, the fonts, the pictures of controller buttons, `texts.xml` with the new wording for lines about DS controls, `sounds.xml` with the numbers for songs and sounds, and `patches.lua` with fixes for bugs in the original scripts |
| `src/sound.c`, `src/ogg.c` | Music and sounds: decoder, player for the songs, mixer; recorded music of packages |
| `src/save.c` | Save slots, as text files, and the folder for them and the options |
| `src/achieve.c`, `src/launcher.c` | Achievements: asking for them, keeping them, the notice; telling RecompLauncher |
| `src/play.c` | The automated player: reads the steps, finds the way, works the menus |
| `src/console.c` | The two consoles and their commands |
| `src/prof.c` | The profiler |
| `src/main.c` | Window, input, timing, test driver |
| `src/icon.c`, `src/kit.rc` | Icon, name and version of the programs on Windows; `icon.c` only runs during the build |
| `package/` | What is only in the [packages](#packages) for Windows and Linux, and the program that packs them |

The C sources follow [Google's style](https://google.github.io/styleguide/cppguide.html#Formatting), with the few exceptions in [.clang-format](.clang-format). Format a file before you commit it: `clang-format -i src/area.c`, or "Format Document" in Visual Studio Code with the C/C++ extension. `third_party` is left alone.

## Documents

| For | Documents |
|---|---|
| Making mods | [modding-guide.md](docs/modding-guide.md) first, then [making-characters.md](docs/making-characters.md), [making-areas.md](docs/making-areas.md), [lua-scripting.md](docs/lua-scripting.md) and [making-mysteries.md](docs/making-mysteries.md) |
| Working on the port | [native-roadmap.md](docs/native-roadmap.md): what is done, what is missing. [engine-review.md](docs/engine-review.md): how the original engine works, and why the port is built this way. [modding-plan.md](docs/modding-plan.md). [vita-port-plan.md](docs/vita-port-plan.md): state of the PS Vita version, and the plan it was built from. [profiling.md](docs/profiling.md): measuring speed and memory. [achievements.md](docs/achievements.md): what counts, and how to change them. |
| File formats | [filesystem-pak.md](docs/filesystem-pak.md), [model-format.md](docs/model-format.md) with the textures, [sound-format.md](docs/sound-format.md), [lua-scripts.md](docs/lua-scripts.md) |
| History | [extraction-and-decompilation.md](docs/extraction-and-decompilation.md), [gameplay-architecture-and-slice.md](docs/gameplay-architecture-and-slice.md) and [roadmap.md](docs/roadmap.md) are from before this port, or belong to an older attempt with Vulkan |

### Not in this repository

The documents also name folders of the workshop where the port was made:

| Folder | Contents |
|---|---|
| `gamedata`, `AGWebfoot_unpacked`, `AGWebfoot_decomp`, `decompiled_lua`, `models` | Files of the game, and what was made from them. They belong to their owners. `kit-extract` takes the files out of your own copy. |
| `mods` | The samples, see [Mods](#mods). They have a repository of their own and are in the public domain. |
| `wftools` | The Webfoot DS add-on for Blender, more Python tools for the file formats, and the programs that made the models of the samples. They have a repository of their own, too, under the GNU GPL v3. |
| `host_c` | The older attempt with Vulkan |

## Licence

Original game developed by Webfoot Technologies and published by THQ for American Girl. Copyright © 2008, 2026 American Girl. American Girl and associated trademarks are owned by American Girl, LLC. All other trademarks are the property of their respective owners.

Ported by huckleberrypie and released under the GNU GPL v3 Licence; see [LICENSE](LICENSE) for details. This is a fan-made port and is in no way affiliated or associated with the original owners. Use only on a legally-owned copy of the game.

The credits in the main menu name the original developers and all libraries, fonts and pictures; their text is in `ui/screens/credits.xml`.

If you give the program to others, pass `LICENSE`, [THIRD-PARTY-LICENSES.txt](THIRD-PARTY-LICENSES.txt) and the folder `ui` along with it. The second file has the notices and licence texts of everything that is built into the Windows version, copied from the originals. The Linux version also needs [THIRD-PARTY-LICENSES-linux.txt](package/linux/THIRD-PARTY-LICENSES-linux.txt); the package has it. After an update of SDL, Lua, Zig or a file in `third_party`, compare their sections with the new originals.

Third-party code is in `third_party` (stb, nanosvg as changed by ControllerImage, and [minivorbis](https://github.com/edubart/minivorbis), which is libogg and libvorbis in one file) and downloaded by Zig (SDL3, Lua). The fonts in `ui/fonts` come with their licences. The pictures in `ui/buttons` are from [ControllerImage](https://github.com/icculus/ControllerImage) and in the public domain, see `ui/buttons/credits.txt`. The shadow under the characters, `ui/shad_ped.dstex`, and the logo on the title screen, `ui/demystified_logo.svg`, were made for this port. So were the icons of the programs, `ui/kit-*.png`, from simple shapes and a symbol from a free icon library that asks for no credit. The medals and pictures of the achievements, `ui/achievements`, were drawn for this port as well.

## AI disclosure
The game was developed with AI coding assistance. The maintainer of this port would however like to stress that **the port was made for research and preservation purposes and is not an endorsement of indiscriminate use of artificial intelligence to the detriment of creative effort or as a replacement thereof.** I myself am sensitive to the sociopolitical and technological issues surrounding AI (much like the guys over at [ARMSX2](https://github.com/ARMSX2/ARMSX2) who used AI to help port low-level emulation code into something much more optimised for ARM-based hardware) and this is in no way to be considered a blanket endorsement of AI, data centres or any of those corporate entities running the show. A long-term goal of the project would be a **gradual refactoring if not a rewrite of the code** to ensure maintainability and stability of the project rather than just rely on machine-generated code.