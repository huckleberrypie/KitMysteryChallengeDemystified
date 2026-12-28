# Modding plan

State of 2026-12-27. **Packages work, and can bring mysteries of their own.** How to use and make them is in the [modding guide](modding-guide.md). This page has the reasons behind it, what was tested, and what is still to be built.
It belongs to the [native client](../README.md) and extends the [roadmap](native-roadmap.md).

## Summary

- **One kind of package for everything.** A package is a folder or a zip file with a small description, `mod.xml`. It can replace files, add files, change scripts, or bring a complete new case.
- **The game is well suited to it.** The engine is generic. Areas, people, texts, cases and rules are all in separate files, and the original cases are already built like add-ons: each one replaces functions of the area scripts.
- **New cases do not need new versions of the original scripts.** The scripts only use the case number to build names and to compare it with 1 to 6. A text such as `lilac` works in its place. This was tested.
- **Built:** replacements, add-on scripts, places, outfits, texts and screens, new cases, saving, zip files, the Mods screen, the check, and F5. Three sample packages and five guides come with it.
- **Left:** extra spots in original places, and more comfort for authors. See [What is built, and what is left](#what-is-built-and-what-is-left).

Terms used below:

| Term | Meaning |
|---|---|
| Package | One mod: a folder or zip file with `mod.xml` |
| Case | One mystery with its own people, evidence and ending. The original has six. |
| Layer | The files of one package, laid over those of the game |
| Add-on script | A Lua file that runs directly after an original script |

## What was tested

These tests were made before anything was built, with scratch copies of the game files.

| Question | Result |
|---|---|
| Can a case have a text as its id? | Yes. All 24 areas load with the id `lilac` and without a script error. The client only reports that there is no case script. |
| How do the scripts use the case number? | 65 places in the bytecode: 35 build a name, 30 compare with a fixed number. None calculates with it. |
| What is in an area without a case? | Doors, furniture and the general comments. No people, except in one test room. It is an empty stage for a new case. |
| Can a script be plain text? | Yes. A text version of `Scripts_testroom.lua` ran in place of the bytecode: 11 of 11 taps and 2 of 2 traps, no errors. |
| Can extra variables be saved? | Yes, with the game's own functions. A new flag was given its start value, saved, and read back in a new process. |
| What happens to them without the mod? | They were lost with the next save. Packages prevent this now, see [Saving](#saving). |
| Is `decompiled_lua/` a good starting point? | No. 61 of the 274 files do not compile, because Lua 5.1 has no `goto`. Others contain wrong conditions. They are for reading only. |
| Must a new texture have the size of the old one? | No. Texture coordinates do not depend on the size. |
| Can a movement last longer than 8.5 seconds? | Yes, if it is stored as key points. A test area with a movement of 60 seconds ran at the right speed and repeated cleanly. The Blender export does not write this yet. |
| Can a camera ride on a moving object? | Yes, if it is part of that object in the area model |
| Can a new scene use an original area? | Yes. Three people, an original camera and a line of text were set up in Roger Street, see [Example 1](#example-1-a-roast). |

## What can be modded

| Avenue | The author supplies | Works |
|---|---|---|
| **Replace textures and models** | `.dstex` and `.dss` files with the original names | Yes. Sample: `detective_kit` |
| **Change texts, translate** | `ui/texts.xml`, or whole dialog files | Yes |
| **New look for menus and HUD** | XML and pictures | Yes, without fonts of its own |
| **Change rules, fix original bugs** | Add-on scripts | Yes |
| **New outfit** | Actor folder, a short Lua file, a name | Yes |
| **New person** | Actor folder and Lua file | Yes. Sample: the robot in `meme_plaza` |
| **One more clip for a person of the game** | A model file | Yes, but the file holds the mesh of the game, so it cannot be shared |
| **New area** | `.dss`, textures, a script, a way in from an existing area | Yes. Sample: `meme_plaza` |
| **Minigame or special screen** | One XML screen with Lua | Yes |
| **Sounds and music** | Files in the formats of the game | Songs: yes, as notes or as `.ogg`. Sounds: only in place of original ones. See [Music and sounds](#music-and-sounds) |
| **High-resolution textures** | `.dstex` files up to 1024 x 1024 | Yes, mostly with 256 colours. `.png` files not yet. See [limits](#high-resolution-and-many-triangles). |
| **New case in existing areas** | Case scripts, dialogs, evidence, clue book, ending pages | Yes. Sample: `lilac` |
| **New case with own areas and people** | All of the above | Yes |

Not planned: packages with native code. They could do anything on the user's computer and would need a build for each system.

## What a package looks like

The format is described in the [modding guide](modding-guide.md#folders), and that of mysteries in [making-mysteries.md](making-mysteries.md). It is the one that was planned here, with small changes:

- `<area>` has an `entry`, `<outfit>` a `flag`, and there is `<conflicts>`.
- `<case>` has no id of its own. A package has one mystery at most, and the id of the package stands for it.
- `case/dialogs.lua` holds the texts of a mystery for all places.

## How packages work together

This is built as planned:

1. The game files are the lowest layer. Packages follow in the user's order, and `needs` is always loaded first.
2. If two packages supply the same file, the later one wins. The client lists each such case, with both names.
3. Add-on scripts do not replace each other. They all run, in load order.
4. If a package has a mistake, it is switched off as a whole and the reason is shown. The game still starts.

**Why add-on scripts matter.** The original scripts fill shared tables such as `Area`, `Traps`, `Dialogs` and `InventoryItems`. A script that runs afterwards can add to them, or replace one function and keep the rest. All 274 scripts are loaded through one function of the client, `script_dofile`, so one change covers them all. This is better than replacing files, for three reasons:

- Several packages can change the same area.
- The package does not have to contain original scripts.
- The author does not need the decompiled sources, which are not reliable.

The limit: a function can be replaced or wrapped, but not changed in the middle. Local variables of an original file cannot be reached.

The client uses the same idea for **fixes for bugs of the original scripts**, in `ui/patches.lua`. They are always on.

## A new case

Built on 2026-12-24. How to make one is in [making-mysteries.md](making-mysteries.md).

### Parts

| Part | In the original | In a package | What the client does |
|---|---|---|---|
| Entry in the list | `cases.xml`: six fixed buttons | `<case>` | A list of its own, **User Mysteries**, behind the notebooks. Always open. |
| Title and painting | `CASES` in `widgets.xml` | `<case title picture>` | Shows them, or a general picture |
| Start place and outfit | `Save.lua` | `<case area entry player>` | Sets them in a new save |
| People and events per area | `Scripts_<Area>_Mys<N>.lua` | `case/<Area>.lua` | Runs it after the whole script of the place. In ten places the original calls it in the middle, and what follows would win. |
| Texts | One file for each area | `case/dialogs.lua` | Reads it after every file with dialogs |
| Evidence | `Scripts_Inventory_Mys<N>.lua` | `case/inventory.lua` | Runs it after the list of the game |
| Number of proofs | Always 3 | `proofs` | The evidence screen asks for this number |
| Clue book | One long script for all six cases | `case/cluebook.lua` | Runs it instead |
| Questions with answers | `Scripts_Questions.lua` | `case/questions.lua` | Runs it after the original |
| Accusation | Function in the area or case script | The same | Nothing |
| Ending | Movie, now `ENDINGS` in `mystery-ending.xml` | `<page>` | Shows picture and text |
| Sheet after the case | `accomplishment.xml` | Automatic | Evidence, wrong guesses, money and author, but not the five cases |
| Saved variables | Fixed text of 526 names | `<save>` | See [Saving](#saving) |

The six original cases still have their lists in `widgets.xml` and the screens. Describing them in the same format would remove these lists, but nothing depends on it.

### What the author gets without extra work

The doors, the movement, the camera, dialogs, cutscene commands, the evidence and solve screens, and general comments on furniture. Coins, eggs and errands of the original also stay active, unless the case script replaces those functions. Hidden coins stay hidden until Kit finds them: the client does here what each original case script does itself.

### Size of a case

An original case has scripts for all 23 areas and the inventory. Between 12 and 20 of these 24 files hold real content. The sample `lilac` has three areas, four people and six pieces of evidence, in about 300 lines.

### Connecting a new area

Doors are fixed in the scripts: a trap calls `AreaGo3D` with a name. A new area therefore needs one add-on script for the area next to it. It can use a door or object that is already there, or a person who stands on a free spot, as the robot of `meme_plaza` does in the front yard. A new trap shape or door needs the extra spots described under [What the examples add to the plan](#what-the-examples-add-to-the-plan). Until they exist, a sign, a map or a tapped object is the better entrance.

### Saving

Built:

- **Variables.** The names from `<save>` are added to the game's own lists before the first menu.
- **Mods in the save file.** The file notes the id and version of every active package.
- **Missing mods.** Variables that nobody knows are kept and written back. If the saved area belongs to a missing package, the client says so and offers to go on in the front yard.
- **Updates.** New variables get their start value. Renamed ones are the author's responsibility.

- **Own progress for each new case.** In the original, money, eggs, outfits and items are shared by all cases of a notebook. A case of a package starts with fresh values and has its own save file, `mystery_<id>.txt`. So it cannot damage the original story, and it does not count towards the six.

## Rules for models, people and areas

How to make them, step by step, is in [making-characters.md](making-characters.md) and [making-areas.md](making-areas.md). This is the short form. The formats are in [model-format.md](model-format.md).

| Thing | Rule |
|---|---|
| Area | `areas/<Name>/<Name>.dss` with its textures in the same folder. At least one entry node, for example `Entry01`. A `Camera_Default` sets the lens. Surfaces that face down and are at least 1.3 units long and wide count as ceilings for the camera, unless their texture is translucent or has holes. |
| Trigger | A mesh `Trap_<X>`, and `<X>_Type`, `_Usage`, `_Appear` and `_OnUse` in the table `Traps` |
| Something to tap | A function `<node>_OnTap` in the table `Area` |
| Item in an area | A mesh `Item_<X>`, and `<X>_Label` and so on in the inventory |
| Invisible wall, not solid | `?` or `-` in front of the mesh name |
| Person | `Actors/<Name>.lua` with the clip list and speeds, and `Actors/<Name>/` with one `.dss` per clip. All clips share one mesh and skeleton. Faces +Y, bones point along X. A box `?Collision` around the body stops Kit and catches clicks. |
| Player character | Clips `Stand`, `Walk`, `Run`, `Turn`, `Reverse`. Missing ones fall back to `Walk` or `Stand`. |
| Texture | Found by name in the model's own folder. The same clothes can be in several folders: one hair clip exists 11 times. A new look must replace every copy. |

Limits of the client today. `--check` reports those that a package passes.

| Limit | Value |
|---|---|
| People in an area, clips per person | 48, 24 |
| Traps, things to tap | 64, 256 |
| Waiting cutscene commands per person | 32 |
| Length of area, actor and trap names; of clip names | 47; 23 characters |
| Texture size | 1024 x 1024. The DS itself allows 512. |
| Texture colours | 256 from a table. One format has 32,768 colours, but its pixels are either solid or clear. |
| Texture coordinates | Steps of 1/256 of the texture, which is 4 pixels at 1024 |
| Mesh of an area or object | 1,024 positions along each axis; 21,845 triangles for each material |
| Mesh of a person | 65,535 points; 65,535 triangles for each material. Positions are fine enough. |
| Length of a movement | 255 frames, 8.5 seconds, as the Blender export writes it. Movement stored as key points has no such limit. |
| Screens, templates, pictures of the interface | 64, 64, 128 |

These can be raised without trouble, except for the 255 frames, the colours, the texture coordinates and the two mesh limits, which are part of the formats.

### High resolution and many triangles

There is no limit for the total size of models and textures. The client releases them when Kit leaves a place, so large packages do not add up. On the Vita, places stay loaded until all models and textures together need 48 MB, and then the one she left first goes first. The dining room was measured on the PC (Ryzen 5 5600). The time is for two frames and one logic tick, of 33.3 ms available. The column for the Vita is an estimate, see the [Vita plan](vita-port-plan.md).

| Test | On the PC | On the Vita |
|---|---|---|
| Original | 0.7 MB of textures, 0.14 ms | Fits |
| Textures at 512 x 512 | 81 MB | Fits into the 112 MB of video memory |
| Textures at 1024 x 1024 | 310 MB | Does not fit |
| Room with 64 times the triangles (211,000 drawn) | 51 MB, 0.26 ms | Should fit |
| Kit with 3,500 triangles instead of 350 | 0.42 ms | About the limit, for one person |
| Kit with 14,000 triangles | 19 MB more, 1.8 ms | Too slow |

The triangles were multiplied while loading. A real model file of this size has not been tried. The two lines for Kit are from the time when the processor moved every point of a person. The graphics chip does that now, and clips of a package share one mesh, so they are too strict, but they have not been measured again.

- **Give people at most 40 bones, and four for each vertex.** Then the graphics chip moves them, see [making-characters.md](making-characters.md#fast-on-every-system). Otherwise the processor moves every point in each frame.
- **Each clip of a person contains the whole mesh.** In memory, the clips of a package share it if they were exported together, see [making-characters.md](making-characters.md#fast-on-every-system). A test figure with 2,000 triangles and 10 clips takes 0.3 MB that way instead of 2.3 MB. The files still grow with triangles times clips. The people of the game itself are small, and each of their clips keeps its own.
- **Split detailed objects into several meshes.** The 1,024 positions are spread over the size of one mesh. In a mesh 10 units wide, points lie on a grid of about 0.01 units.
- **Give detailed objects a simple solid shape.** Put `-` in front of the detailed mesh and add a plain one with `?`. Walking tests every triangle of a solid mesh nearby.
- **Large textures take longer to load, on every visit.** With 1024 x 1024, leaving the dining room and coming back took 0.8 seconds instead of 0.4.
- **Pictures of the interface** can be large too. One in Full HD takes 11 MB while it is shown and is released about two seconds later.
- **A package for the PC and the Vita** should stay at 512 x 512 or less, or bring two sets of textures.

### Music and sounds

The client plays the formats of the game, see [sound-format.md](sound-format.md). A song is a small file of notes, like a module of Impulse Tracker, so a **MIDI file can be converted into it**. This was tried on 2026-12-23 with "When the Saints Go Marching In": a test script turned the MIDI file into a `.music` file of 8 KB, played by the instruments of the game. As a loose file in `gamedata\musics`, with one more `<song>` line in `sounds.xml`, the client played it from beginning to end. No code was changed.

| | Limit |
|---|---|
| Notes at the same time | 10. Of the notes in a full arrangement, the least important ones have to go. |
| Instruments | The 26 of the game, such as trumpets, strings and drums. Packages can bring 256 more, all together. They are `.sample` files with one channel. |
| Songs | 128 with those of the game, which has 13 |
| Level | Whoever arranges the song sets the volume of each part, because MIDI files do not know these samples |

Done since 2026-12-27, see [Songs of your own](modding-guide.md#songs-of-your-own):

- **`sounds.xml` in packages** adds songs under names of their own. The game gives them numbers, so two packages cannot collide.
- **`.ogg` files** are decoded while they play. Three minutes take 3.3 MB of memory, the size of the file, and 0.2 % of one core of a PC, about as much as a song of the game. Not measured on the PS Vita yet.
- **A converter** from Impulse Tracker modules, and one back, in the [Webfoot DS tools](https://github.com/huckleberrypie/WebfootDSTools). For MIDI files, OpenMPT comes first: it reads them and lets the author choose the instruments, which no program can guess. Of the 13 songs of the game, 12 come back from the detour without any difference in the recorded sound. `Theme` differs for one second: a few delayed notes never play there, and the game then goes on with the instrument before them, not with the one in the file. Of 219 public test modules, 211 get the same length as in libopenmpt; the others nest loops and jumps in unusual ways.

What is still to be done: sounds of packages under names of their own, also from `.wav` files. Size S.

## Example scenarios

Two ideas that are not mysteries. They show what the framework can carry, and what it still lacks.

### Example 1: a roast

A parody of the scene known as "Lamar Roasts Franklin" from Grand Theft Auto V: one character makes fun of another at length, laughs and leaves. Here Roger stands on his front steps and picks on Kit's clothes while Stirling listens.

![A test of the scene in Roger Street](images/mod-scene.png)

The picture comes from the current client. The three people, the camera and the line of text were set with single commands. No file was added.

| Part | Where it comes from |
|---|---|
| Place, camera, standing spots | Already in the original Roger Street: `Camera_Mys4Confront`, `Spawn_Roger`, `Spawn_Mys4Kit`, `Spawn_Mys4Stirling` |
| Start of the scene | An add-on script for the area. It also has to place Roger if the current case does not. |
| Lines | A dialog file. The player clicks through them, so no sound is needed. |
| Pointing, laughing, waving Kit off | New clips for Roger's skeleton, made in Blender. He only has `stand` and `walk`. An add-on script for `Actors\Roger.lua` adds them to his list. Such clips hold his mesh, which is part of the game, so a package to share needs a character of its own instead. |

This can be built now, except for skipping the scene.

### Example 2: a parade float

A crude version of the music video "Welcome to the Black Parade": five people play on a float that moves through a street.

The difficulty is the float. A script can place a person on a spot, but the person stays there when the spot moves. There are three ways:

| Way | Result | Needs |
|---|---|---|
| **1. The float stands still and the street slides past** | Five separate people with their own clips. They can be tapped and can speak. Any camera angle. Kit cannot walk in the street. | Possible now, with a flash when the street repeats. Without it: long movements, see below. |
| **2. Float and band are one actor** | It really drives, in straight lines from spot to spot. The five share one mesh and one set of clips, and cannot be tapped one by one. The script waits until each stretch is driven, so the camera can only change in between. | Possible now |
| **3. People attached to a moving object** | The real solution. Kit could ride along, and the float could be part of a normal area. | A new command, see below |

Way 1 is recommended for a video. It could be built like this:

- **Street:** a new area. Pieces of the street move past the float and jump back to the start where the camera does not see it.
- **Marchers:** people who walk on the spot. 48 people are possible, including Kit and the band.
- **Crowd at the roadside:** flat cut-outs with animated textures that move with the street. Animated people inside an area model are not drawn.
- **Cameras:** the script changes between camera nodes and waits in between. The band's clips run on by themselves.
- **Captions:** `DialogInstant` shows a text without stopping the script. It disappears by itself after about six seconds.
- **Start:** an object in an existing area, for example a radio.
- **Music:** a song as notes or as `.ogg`, see [Music and sounds](#music-and-sounds).

### What the examples add to the plan

| Missing | Why | Proposal | Size |
|---|---|---|---|
| **Extra spots in original areas** | Cameras, standing spots, traps and props can only be used where the original has them. Replacing the whole area model would mean sharing a file of the game. | A small extra `.dss` in the package that is laid over the area. It also makes real doors to new areas possible. | M |
| **People on moving objects** | Way 3 above, also for carts, swings or lifts | A command that lets a person follow a node or another person until it is ended | S |
| **Long movements** | The Blender export stores the position 30 times per second, 255 times at most. That is 8.5 seconds. It also blends from the last position back to the first, so a sliding street would flash at each repeat. | Let the export write movement as key points. The format has this, the original uses it for the chickens and the coin, and the client plays it. | M |
| **Music with a clock** | Cuts and captions must fit the song | Files of packages can be played. Scripts still have to learn the position in the song. | S |
| **Skipping a scene** | Nobody wants to watch five minutes again. Today a player can only pause. | A key that ends the scene and calls a function of the script, which sets everything to the state at the end | S |

**Rights.** A shared package must not contain the song, its lyrics, or the dialogue and voices of another game. Players can add their own music file. The jokes of a parody should be the author's own.

## Safety

People will run packages from strangers. A package must not be able to touch anything outside the game. All of this is built.

| Danger | Measure |
|---|---|
| Crafted bytecode can take over the Lua machine | Packages may contain only text scripts. Bytecode is accepted only from the game files. `loadstring` refuses it too. |
| Access to files | The client opens no `io` and `os` library. `loadfile`, `debug`, `setfenv` and some others are removed. No original script uses them. Only `ui/patches.lua`, which a package cannot replace, gets `setfenv` while it is read. |
| Scripts that never end or fill the memory | 50 million instructions per tick, 64 MB of memory. The error names the package. |
| Zip files with paths such as `..\..\` | Files are read from the zip in memory and never unpacked. Absolute paths, `..`, links and names that differ only in upper and lower case are refused. |
| Very large files | Limits for each file and for the whole package, checked before unpacking |
| Damaged models, textures, pictures | The loaders reject them. Tried with 33,000 models and textures, 3,800 zip files and 300 whole areas with random damage: no crash and no endless loop. |

This lowers the risk but is no guarantee. A package can still change the story in any way it likes. That is its purpose.

## What is built, and what is left

### Built on 2026-12-23 and 24

| Part | Where |
|---|---|
| Layers: folders and zip files over the game files, with the list of files that are in two packages | [vfs.c](../src/vfs.c), [zip.c](../src/zip.c) |
| `mod.xml`, order, dependencies, switching on and off | [mods.c](../src/mods.c) |
| Add-on scripts, limits, safety rules, the name of the package in errors | [script.c](../src/script.c) |
| Areas and outfits as data; interface files, texts and pictures of packages | [mods.c](../src/mods.c), [gui.c](../src/gui.c), [ui](../ui/README.md) |
| Saving, missing packages | [save.c](../src/save.c) |
| The screens "Mods" and "A place is missing" | `ui/screens/mods.xml`, `place-lost.xml` |
| `--mod`, `--mods`, `--no-mods`, and `--check` for packages | [main.c](../src/main.c), [mods_check.c](../src/mods_check.c) |
| F5 reads models, textures and scripts again too | [area.c](../src/area.c) |
| New cases: list, title, scripts, evidence, clue book, questions, ending, own saves | [script.c](../src/script.c), [save.c](../src/save.c), `user-mysteries.xml` and `user-mystery.xml` in `ui/screens` |
| Samples | `detective_kit`, `meme_plaza` and `lilac`, in a [repository of their own](../README.md#mods) since 2026-12-24 |
| Guides | [modding-guide.md](modding-guide.md), [making-characters.md](making-characters.md), [making-areas.md](making-areas.md), [lua-scripting.md](lua-scripting.md), [making-mysteries.md](making-mysteries.md) |

### How it was tested

| Test | Result |
|---|---|
| Without a package | The pictures of all screens and the tours of all areas are as before |
| 108 packages: good, wrong and hostile ones, folders and zip files | Each is used, or refused with the right reason. The game always starts. |
| Mysteries of packages | The sample is played automatically from the list to the ending: straight, with Classic Controls, and with every mistake first. A notebook and two mysteries in turn: no money, clue or flag of one appears in the other. Also with the package switched off, a damaged save, and a folder that cannot be written. |
| The other samples | Everything in the plaza used once, without an error or a warning. Saved there, went on without the package, and with it again: nothing was lost. |
| F5 with changed, broken and mended files | The change appears, or everything stays as it was and the reason is shown |
| Switching packages on and off 80 times | The program needs as much memory as after 8 times |
| The guides | Each block of Lua compiles, each command, sound and song exists, and the packages of the walkthroughs were built and played |

The 108 packages can be tested again at any time with [tests/mods/packages.py](../tests/mods/packages.py), and the samples with `zig build check` and `zig build play`.

### Left

Size as in the roadmap: S is small, M touches several systems, L needs a lot of work or content.

| Part | Size | Result |
|---|---|---|
| Extra spots, cameras, doors and props in original areas | M | Real doors to new areas |
| Skipping a scene; people on moving objects; commands such as `ActorStop3D` | M | Longer scenes, see [What the examples add to the plan](#what-the-examples-add-to-the-plan) |
| Sounds of their own, also from `.wav`; music with a clock | S | Scenes to music such as [Example 2](#example-2-a-parade-float) |
| PNG files as textures of models; long movements in the Blender export | M | Faster work for authors |

## Other ways that were considered

| Way | Opinion |
|---|---|
| Mods for the original DS game | Possible in principle for replaced files, but separate from this plan. The archive would have to be packed again. The tool named in [filesystem-pak.md](filesystem-pak.md) does not exist, and new files have never been tried on a DS or in a DS emulator. New cases would also need the original Flash movies and Lua bytecode in the DS number format. |
| Changed files directly in `gamedata` | Works today: a loose file comes before the one in `FileSystem.pak`. But several mods get mixed up there, cannot be switched off, and cannot add cases or places. |
| Replacing whole scripts only | Simpler to build, but two mods for one area exclude each other, and authors would start from faulty decompiled sources. |
| Importing glTF models directly | Not needed. Blender already writes `.dss`. |

## Risks

- **The client becomes a promise.** Once people share packages, a change to a command or table can break them. The `api` number makes this visible but does not prevent it.
- **Original scripts were not written for guests.** An area script can assume something that only holds in cases 1 to 6. Loading all areas showed no error, but not every conversation was tried.
- **Story mistakes are silent.** A wrong condition raises no error, in the original as in a mod.
- **Rights.** Packages should contain only the author's own work, never files of the game. Edited original textures are a grey area. The guide says so, and the check reports files that are identical to original ones.

## Decisions for you

The recommended answers were used for what is built. Each can still be changed.

| Question | Used now | If you want it differently |
|---|---|---|
| May a package replace a whole script of the game? | Yes, and `--check` gives a note | Allowing only add-on scripts would be a small change |
| Fixes for original bugs | They stay in `ui/patches.lua`, always on | They could become a package that can be switched off |
| Progress of new cases | A save file for each case, with fresh values | Money, items and outfits could be shared, as in the original |
