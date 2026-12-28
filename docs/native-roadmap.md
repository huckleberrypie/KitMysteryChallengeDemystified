# Roadmap for the native client

State of 2026-12-28, version 0.4.0. How to build and use the client is in the [README](../README.md). The background is in [engine-review.md](engine-review.md).

## Approach

- **Reimplement the engine, keep the content.** The original scripts, models, textures and texts are loaded as they are. Only the engine is new.
- **C and Zig.** The source is C23, built with `zig build`. SDL3 handles window and input, OpenGL 3.3 draws. All OpenGL calls are in one file, so another graphics API can replace it.
- **30 Hz logic, 60 fps picture.** Every constant of the 15 Hz original is rescaled. Each frame interpolates positions, camera and animation between two ticks.
- **Compare with the original.** Where exact behaviour matters, the original ARM code runs in an emulator and the port has to match its trace.

## Interface design

The goal is one interface that looks as if the game had always had it.

1. **Menus stand in the game world.** The main menu is a camera in Kit's attic. A menu opened during play keeps the current room behind it. Nothing cuts to a flat background.
2. **One visual language, taken from the story.** Kit writes on a typewriter, so titles use a typewriter face. Things she holds are paper: dialog, clue book, evidence, questions. Game menus are dark panels with thin gold lines, close to the two sample screenshots.
3. **The original paintings are used as pictures.** Case illustrations and maps appear as framed prints. They look good at that size. The small DS buttons and frames are not reused.
4. **Information sits where the player looks.** The name of a thing appears on the thing. The second screen's buttons became keys with small hints.
5. **The scripts do not know.** Each native screen answers for one SDF name and sets the same variables. Screens can be replaced one by one.
6. **Screens are data.** Each one is an XML file with small pieces of Lua, in [ui](../ui/README.md). Layout, texts, colours and behaviour can be changed while the game runs. The C code only knows elements, not screens.

| | |
|---|---|
| ![Title](images/title.png) | ![Main menu](images/menu-main.png) |
| ![Cases](images/menu-cases.png) | ![Dialog](images/dialog.png) |
| ![Closer look](images/closer-look.png) | ![Evidence](images/evidence.png) |
| ![Ending of a case](images/ending.png) | ![Score sheet](images/score-sheet.png) |
| ![Piggy bank](images/piggy-bank.png) | ![Chicken coop](images/chicken-coop.png) |

## Done: vertical slice

| Part | Evidence |
|---|---|
| All area models load, and external `.dss` files too | 24 areas seen in screenshots; 174 models checked |
| Original scripts run | All 274 files load |
| Taps, items, traps, dialogs, cutscenes, area changes | Every target and trap in all 24 areas, for each of the 6 mysteries: 1,246 taps and 503 traps, none hangs. Again in three rounds with story progress kept: 3,346 taps and 1,484 traps. The only script error is a bug of the original. |
| Player controller | Matches the ARM code in 801 of 801 ticks |
| 60 fps, 30 Hz | Measured: 360 frames and 179 ticks in 6 s; Kit and the camera move in every frame |
| Logos of THQ, Webfoot and American Girl, then the title in front of the blurred attic | The logos are the pictures of the original `Intro.tbf`. PNG files in `ui` can take their place, tested with wide, tall, clear, empty and damaged ones. The logo of the port, with its shadow, was compared with the picture that Edge makes of it. |
| Main menu, slots, cases, title, pause, options, clue book, evidence with solve mode, questions, trunk, map, credits, conversation log | Seen in screenshots |
| Map, with the lines of the original for its spots | A key, a button and the pause menu open it. The 38 spots of the 12 pictures were read out of `Map.sdf`, compared with the pictures, and each was reached with the D-pad. The hallway shows the floor where Kit is, also after another screen was open. |
| Live view of Kit in the trunk | She stands in the room with the outfit that is selected, and can be turned. All outfits seen, in five window shapes. |
| Window, borderless and exclusive full screen, resolutions; FXAA or MSAA | Choosing, applying, keeping and going back tested in hidden windows. The real change of the monitor to exclusive full screen has not been tried yet. The three kinds of anti-aliasing were compared in enlarged pictures. |
| The interface fits every window | 61 views of all screens and all 1,810 texts of the tours, each in 7 shapes from 1:1 to 32:9: nothing sticks out or overlaps. One title in the evidence screen needed a second line in a square window. |
| Interface size: 100, 115, 130 or 150 % | 80 views of the screens at each size, and at 150 % also all questions, endings, evidence and the 1,810 texts of the tours: nothing sticks out or overlaps. At 100 % the pictures are the same as before, except for the new line in the options. Nine playthroughs at 150 % reach their ends. |
| Profiler, on the screen and in a file | Switched on by `settings.txt`, the command line and the console, with every kind of anti-aliasing, in small windows and on the Vita (Vita3K). It takes about 0.03 ms of a frame on the PC. See [profiling.md](profiling.md). |
| What lies outside the view is not drawn | Every frame drawn with and without it, and compared: 58,564 frames in the 22 places of the story, while the camera turns full circle and Kit walks about, 3,735 frames of tours with their scenes, and 950 in the sample place. All are the same, pixel for pixel. 39 % of the draw calls are left. No corner of a person or an animal was ever outside of the box that is tested for them. |
| Each point of a person is moved and lit once, and shadows skip the floor far from the feet | A checksum of the scene in every frame, old and new version with the same luck: 65,170 frames in the 22 places of the story and in the sample place with the detective outfit, all the same. On the Vita (Vita3K) 11 pictures, all the same. |
| The graphics chip moves people and animals, and shadows of people who stand still are kept | 64 pictures of four places with the same luck. With the processor (`--cpu-skins`) all are the same as before, pixel for pixel. With the graphics chip, shades on folds of skirts differ, the outlines do not. The positions were compared in all 157 skins. On the Vita (Vita3K) all 144 tours and mystery 6, with the shader that a console had compiled. See the sixth round in the [plan for the Vita](vita-port-plan.md#measured-on-a-real-console). |
| Entering a place is quicker, above all on the Vita | All 2,029 files of the archive unpack as before, compared byte by byte. 64 pictures of four places and 36 of repeated visits, with the same luck and with limits of 0, 8 and 48 MB: the same, pixel for pixel. All 144 tours and mysteries 2 to 6 with a limit of 1 MB, so that something is released all the time, and the three sample packages as folders and as zip files. On the Vita (Vita3K) all 144 tours, mystery 6 and the chicken coop. See the seventh round in the [plan for the Vita](vita-port-plan.md#entering-a-place). |
| The interface is built once in a frame, and values that are fixed in its files are read only once | All screens in two shapes of the window and the chicken coop while it is played with controller and mouse, 264 pictures with the same luck: the same as before, pixel for pixel. See the fifth round in the [plan for the Vita](vita-port-plan.md#measured-on-a-real-console). |
| A cheaper blur behind the title | Compared with the old one at 1920 x 1080 and 960 x 544: 0.4 of 255 levels on average, 15 at most. The graphics chip of the PC needs 0.06 ms instead of 0.27 ms for it. |
| No console window; `--dev` and `--devtilde` | Commands typed into a real console window, through a pipe and in the game. Letters typed there do not reach the game. |
| Interface in XML files | 55 pictures of all screens compared with the version that was written in C: 54 are equal except for shifts of one pixel, one differs on purpose (Escape now returns to where a menu was opened). Mouse, keys, typing, live reload and messages for broken files tested. |
| Endings of all six cases, the sheet after a case, the final score sheet | All 41 pages compared with the frames of the original movies. All six endings reached through the original confrontation scripts and followed to the list of cases. A solved case was saved, loaded and its ending opened again. |
| Piggy bank with its nine cards | All cards opened and read to the end. Buying, too little money, looking at a card again and the way back to the attic tested. |
| Chicken coop | Places, sizes and rules are taken from the ARM code: new eggs, basket, breaking. Tested with mouse, keyboard and controller, with 0 to 20 eggs, and through the coop door in all six mysteries. Feeding is a scene of the original scripts; seven feedings gave the empty sack. |
| Game files from `FileSystem.pak`, or loose, in the folder `gamedata` | All 144 tours and 55 pictures are the same from the archive as from loose files, and both are equally fast. A loose file replaces the one in the archive. |
| `kit-extract` takes the files out of the ROM | All 2,029 files compared with the output of the Python tool. 800 damaged archives and ROMs: each one refused or read, no crash. |
| `kit-dstex` turns textures into PNG files and back | All 1,411 textures of the unpacked game: the PNG files are equal to those of the Python tool, and back as textures they show the same pixels in the same format. 4,000 damaged files: each one refused or read, no crash. |
| Save and load | Saved, then read back in a new process |
| `Failure`: a notebook cannot be written or read, or is damaged | Provoked with blocked, damaged and missing files: at a door, on the way back from another screen, with a new notebook, in the options and at the start. Each choice followed to the end. Kit enters the place only once and stands where she was. |
| Three kinds of control: mouse turns the view and buttons use things; mouse points and clicks (default); Classic Controls | The mouse view was logged in every drawn frame: it turns by exactly what the mouse moved, also when it changes to Kit's eyes and back. All 144 tours give the same result with it. The 55 pictures are unchanged with the default kind, except for the options. Not tried yet with a real mouse for longer. |
| Pictures of controller buttons from ControllerImage | Prompts, conversations and options seen with all three sets. Recognition tested with 22 virtual controllers, 19 with the USB numbers of real models and 3 with unknown ones, and with one real XInput controller. |
| Camera-relative movement, with the original steering under "Classic Controls" | Eight directions, doors, camera jumps and walls tested. 1,080 steps in random directions in 12 areas: Kit never got stuck. With Classic Controls, 240 positions in 4 areas are equal to those of the version before. |
| Texts about the stylus, the Touch Screen and DS buttons | 18 replacements and 4 names in `ui/texts.xml`. All text constants of the 274 scripts are checked for leftovers. |
| Controller | Every action has a button. Prompts and dialog lines show the buttons of the device used last. Tested with virtual Xbox, PlayStation and Nintendo controllers that send real SDL events, next to a second controller, and with unplugging. |
| Everything can be used with a controller | All 1,072 people and things in all areas and mysteries: 1,008 from in front of them, the other 64 with the closer look (hold LT, or Z or the middle mouse button). These are 12 different things, and the automated player has used each of them with every kind of controls. |
| The camera behind Kit stays below the ceiling, and cuts less open in front of it | A player who wanders and looks about at random, in all 24 areas. Frames in which the camera sees through a wall or a ceiling: 12.1 % before, 3.2 % now. If the player always pushes the camera up: 40.3 % and 7.2 %. Kit's way was the same before and after, also on 822 walks over stairs and slopes. What is left are mostly walls, doors and furniture beside the camera that do not stop Kit. |
| The camera behind Kit moves in and out gently | The same player, in all 24 areas, with mouselook, old and new version side by side. Steps of more than 0.4 units from one picture to the next: 29 a minute before, 9 now; in the attic 49 and 13. Most of what is left are steps in front of something that hides Kit. The camera sees through walls as often as before (3.8 and 3.9 % of the frames) and is 9 % closer to Kit on average. Kit's way was the same with every kind of controls, and with Classic Controls the camera was, too. It takes 0.018 ms per tick on this PC, before 0.012 ms. |
| People and animals are in Kit's way, as in the original | Somebody who walks straight at a person, from 24 sides, slowly and running: 33,952 times in 209 scenes, which are all places in all mysteries and the stops of the walkthroughs. Kit never got into anybody and never got stuck. From inside a person, where a script could put her, she can always walk out. Every person, thing and door that she could reach before can still be reached. The camera does not take notice of people, as before. What it costs is too little to measure: 0.010 ms per tick on this PC with and without people. |
| Recording programs recognise the game | The program was called `kit.exe`, and the driver of NVIDIA took it for its own Omniverse Kit. ShadowPlay did not attach itself to it. The same file with another name is recognised as a game, so it is called `kit-mystery.exe` now. File properties name the game and its version. Attaching was tested with ShadowPlay 11.0.9; a recording has not been made yet. |
| Memory stays level | 264 places entered in a row: 7 to 8 MB of models, textures, pictures and scripts in every place (since then 0.2 to 0.5 MB of music and sounds have been added), and the same process size at the end as at the start. Before, everything stayed loaded. All tours and screens repeated with a build that overwrites released models. |
| Typed answers work with the keyboard of a console | All four questions of Aunt Millie accept single letters and whole texts. Opening, closing and opening again were tested with a stand-in for the Vita's keyboard. |
| Music and sounds, from the original files | All 13 songs recorded from beginning to end and compared with a second player that was written straight from the ARM code: correlation 0.999 or more. Ambient sounds recognised in recordings of all eight outdoor areas. Taps in menus, typewriter keys and breaking eggs sound as in the original. Tested without a loudspeaker, with a stand-in and with the real Windows driver at an inaudible level, and with 12 sets of damaged files. Connecting a loudspeaker while the game runs has not been tried yet. Formats: [sound-format.md](sound-format.md). |
| Shadows under the characters | One soft picture (`ui/shad_ped.dstex`), laid onto the floor triangles under the feet. Seen on floors, carpets, slopes, stairs and grass, under Kit, other people, Inky and chickens. Up to 0.02 ms per character and frame on this PC. Size and strength are in `ui/theme.xml`. |
| Options are remembered, with the volumes | Set, then read back in a new process |
| Packages (mods) with three samples, and a white outfit as a template | 108 good, wrong and hostile packages, damaged files, saving with and without a package, F5. Without packages, all pictures and tours are as before. See [modding-plan.md](modding-plan.md#how-it-was-tested). |
| Mysteries of packages | The sample mystery is played automatically from the list to the ending, straight and with every mistake first. Notebooks and mysteries were played in turn, and nothing of one appeared in the other. |
| Songs of packages, as notes or as `.ogg` recordings | The 13 songs of the game were turned into modules for a music program and back: 12 sound the same, sample by sample. In `Theme`, a few notes differ, because the original leaves them out by a quirk. A dense song with 11 channels, played for its whole length, is 97 % alike to the same module in libopenmpt. Damaged and oversized recordings are refused. A recording of three minutes takes 3.3 MB and 0.2 % of one core of a PC. Both kinds also play on the Vita (Vita3K). See the [modding guide](modding-guide.md#songs-of-your-own). |
| Characters of packages share one mesh between their clips | A figure with 2,000 triangles and 10 clips takes 0.3 MB instead of 2.3 MB. `--check` names each clip that cannot share. The characters of the game stay exactly as their files have them. |
| Ready for RecompLauncher | The steps in `recomplauncher.json` were followed by a script on Windows. Setup, with the programs of the 0.3.0 package: the right ROM, a wrong one, half of one, foreign letters in the path, and a damaged `FileSystem.pak`. Options and saves, with the usual build: written by the game and by the script in turn. Not tried with the launcher itself yet. |
| Achievements, thirteen of them, for RecompLauncher and as trophies on the PS Vita too | Mysteries 2 to 6 played in one notebook by the automated player: each achievement comes when it should, and none too early. Older notebooks, Free Play and the mysteries of packages. A stand-in for the launcher that shows the notices, does not, hangs up, or is gone. Trophies unlock on a real Vita and show up in its Trophies app. Without the plugin, the game shows its own notices (Vita3K). See [achievements.md](achievements.md). |
| Mystery 1 | Played from start to end by hand, without noticeable problems |
| Mystery 2 | Played from start to end by hand. One fault was found: Kit glided through the hallway in the last scene instead of running. When a place opened, the client made her stand after the script had already started. The same fault was in scenes of mysteries 3 and 5, and at the start of mystery 6 she stood in her chair instead of sitting and then turned back to the desk, although the script turns her to the room. All are fixed, and the automated player now fails if a script moves somebody who stands still. |
| Mystery 3 | Played from start to end by hand, without noticeable problems |
| Three of the six mysteries on a PS Vita | Tested by hand on a real console |
| Mysteries 2 to 6 can be finished | The automated player reaches all five endings with controller input only, also with Classic Controls, in another order, and after wrong accusations, wrong evidence and wrong answers. 15 runs to an ending, no script error and no dead end. Together with the tours they run 70 to 82 % of the script code of each of these mysteries. |

**Not tested yet:** playing mysteries 4 to 6 by hand, running on Linux or macOS, and RecompLauncher itself. On a real Vita, the other three mysteries and songs of packages are missing. The camera has not been compared with the original.

## What is left

**What comes first:** playing mysteries 4 to 6 by hand, see [Other mysteries](#5-other-mysteries). With that, the whole game has been played in this port. Everything else below is optional.

Size: S is a small, contained job. M touches several systems. L needs research or a lot of content.

### 1. Complete one mystery

Goal: mystery 1 can be played from the title to the ending. Reached on 2026-12-22. All screens of the original exist.

| Task | Size | Note |
|---|---|---|
| Test every outfit | S | The Birthday Dress and the Scooter Outfit appear only after Aunt Millie has made them |

### 2. Sound

Goal: everything that the original plays can be heard. Reached on 2026-12-23. The formats turned out to be simple; they are described in [sound-format.md](sound-format.md).

| Task | Size | Note |
|---|---|---|
| Compare the sound with the original by ear | S | Music and sounds were listened to on a PS Vita on 2026-12-26, and nothing was wrong. Not checked yet: the places of the instruments between left and right, and the port side by side with the original. |
| Sounds that the original has but never plays | S | 16 recordings, for example for moving in menus, opening doors and the evidence screen. Using them would be an addition, so it needs a decision. |
| Fade between songs | S | The original changes at once, and so does the client |

### 3. Fidelity

| Task | Size | Note |
|---|---|---|
| Trace the original camera and compare | M | Same method as for the controller |
| Item highlight colours | S | The rhythm is known, the two colours are a guess |
| Compare all areas with emulator screenshots | M | Lighting and transparency |

### 4. A modern feel

| Task | Size | Note |
|---|---|---|
| Let Kit turn when she touches a wall with Classic Controls | S | A weakness of the original. The default controls do not have it. The automated player ran into it five times in 24 minutes and had to step back. |
| Click to walk | M | Useful with a mouse. Needs path finding. |
| Item pictures in the evidence screen | S | The client can read `AdvancedSprites/evidenceinventory.bin` now, it holds the eggs, coins, parcels and drawings. The `.ipf` files are only partly understood. |
| Key bindings, colour-blind check | M | |
| Better names for things on the screen | S | They are made from the names in the scripts, so some are odd: "Chest ODrawers", "Footprints Placeholder". Can be done in `ui/texts.xml`. |

### 5. Other mysteries

| Task | Size | Note |
|---|---|---|
| Play mysteries 4 to 6 by hand | L | They can be finished. What is left to see is wording, camera, sound and timing. |
| Walkthrough of mystery 1 for the automated player | S | So that later changes cannot break it unnoticed |
| Walkthroughs for the errands | S | The butcher's deliveries, Uncle Hendrick's tea, soap and meat, Sawyer's note, the eggs. Selling eggs to one neighbour worked by hand. Whether Kit's money goes up by the right amount still has to be checked. |
| Minigames from the menu | M | |

### 6. Release and upkeep

Version 0.4.0 is packed for Windows, Linux and the PS Vita. The packages contain neither files of the game nor mods.

| Task | Size | Note |
|---|---|---|
| Run the Linux package on a Linux PC | S | It was built on Windows and has never been started |
| Offer the game in RecompLauncher | S | Try it with the launcher first. It lists only games that their developer has [submitted](https://recomplauncher.com/submit?platform=pc). The list of achievements is entered there as well, see [achievements.md](achievements.md#recomplauncher). |
| Profiler in folders with letters outside of ASCII | S | On Windows, it cannot write `profile.csv` if the path of the saves contains such letters, for example in the name of the user |
| Code that is easier to maintain | L | The long-term goal in the [README](../README.md#ai-disclosure): refactor or rewrite it step by step |
| Package for macOS | M | Those for Windows and Linux exist, see [README.md](../README.md#packages). macOS must be built with Apple's SDK, which [GitHub](../README.md#builds-on-github) has. A package can follow when the trial build there works and somebody has played it on a Mac. |
| Watch the first automatic builds | S | The [workflow](../.github/workflows/build.yml) for GitHub is written, but it can only be tried there |

### 7. Mods

Packages can replace files, change rules, and add places, people, outfits and mysteries: [modding guide](modding-guide.md). The reasons and all details of what is left are in [modding-plan.md](modding-plan.md).

| Task | Size | Note |
|---|---|---|
| Extra spots, cameras and doors in original areas | M | |
| Skipping a scene, people on moving objects, unused commands of the original | M | |
| Sounds of their own, also from `.wav`; music with a clock | S | Songs of their own, as notes or `.ogg`, are done |
| PNG textures for models, long movements in the Blender export | M | |

### 8. PS Vita

Built, and played to the end in the emulator Vita3K. On a real console, the menus and every place of the story run at 60 frames per second, see [vita-port-plan.md](vita-port-plan.md#measured-on-a-real-console), and three of the six mysteries have been tested. There is room for mods, too: on 2026-12-26, a large test place with up to 29,000 triangles and 227 draw calls in view stayed at 60 for more than three minutes. The processor needed 4.8 of 16.7 ms on average and 6.3 ms at most. For comparison, the recordings show about 5,500 triangles at most in the game's own places, and 9,200 in the sample place Meme Plaza. How to build it is in [vita/README.md](../vita/README.md).

| Task | Size | Note |
|---|---|---|
| Trying the rest on a real console | S | The other three mysteries, songs of packages, typing and the corners of the rear touch pad |
| Shorter stops | M | About 0.3 s at most when Kit enters a place of the story for the first time, 0.6 s for the large test place, and 1.3 s when packages are switched on or off. Textures could be prepared on a second core. |
| Interrupted saves | S | If the console switches off while saving, accept the `.new` file |

### 9. Android and iOS

Planned, nothing is built yet. Virtual controls while Kit walks, direct taps in menus, Android before iOS: [mobile-plan.md](mobile-plan.md).

| Task | Size | Note |
|---|---|---|
| Touch controls, tried on the PC | M | Decides whether the rest is worth it |
| The game reads the ROM itself | S | Makes the first start easier on every system |
| Android | M | OpenGL ES 3.0, SDL's Android project, and pauses at any moment |
| iOS | M | After Android, by sideloading. Needs a Mac. |

Left out on purpose: the DS firmware features.

There is no multiplayer mode to port. `main.lua` still has states for a wireless game, but they are left over from *Julie Finds a Way*: nothing switches to them, and their screens are not among the files of the game.

## Decisions for you

1. **Steering.** Decided on 2026-12-22: camera-relative movement is the default, and the original steering is the option "Classic Controls". Since 2026-12-23 there is a third kind, in which the mouse turns the view.
2. **Bugs in the original scripts.** Decided on 2026-12-22: they are fixed in `ui/patches.lua`, and the game files stay untouched. Three are fixed so far: the $7.00 card of the piggy bank, which was not saved, the tap on Charlie in mystery 5, which stopped with an error, and Aunt Millie in mystery 2, who said nothing to Kit if she had the orange dress.
3. **Textures.** Pixels are crisp by default, with smoothing as an option. Upscaled textures would be possible later, but they are a separate art project.
4. **Mods.** Built on 2026-12-23 with the recommended answers. They are listed at the end of [modding-plan.md](modding-plan.md#decisions-for-you) and can still be changed.
5. **Repositories.** Decided on 2026-12-26: the sample packages and the tools have repositories of their own, [WebfootMods](https://github.com/huckleberrypie/WebfootMods) in the public domain and [WebfootDSTools](https://github.com/huckleberrypie/WebfootDSTools) under the GPL v3. Mods are never part of a release of the port.

## Risks

- **Story logic.** A wrong result in a condition does not raise an error. The automated player notices it if it blocks the way to an ending. If it only leads to the wrong conversation, just playing by hand, or comparing with the original, will show it.
- **Rights.** The client contains no game data and must stay that way. That includes replacements for the company logos: players add them, or a separate repository offers them. It is released under the GNU GPL v3 (`LICENSE`). The bundled fonts, pictures and libraries have free licences. Two notes:
  - `irdkwia/webfoot-ds-pak`, which the unpacking code in `src/pak.c` follows, is settled: on 2026-12-24 its author agreed to this use, with credit, and put his repository under the GPL v3 the same day.
  - `THIRD-PARTY-LICENSES.txt` has the licence texts of the libraries and was made for the Windows version. What the Linux version adds is in `package/linux/THIRD-PARTY-LICENSES-linux.txt`. For macOS, check what the build adds there.
