# The PS Vita version

The game itself is the same as on a PC: everything in `src` and `ui` is shared. This folder holds only what the Vita does differently.

**It runs on a real console**, at 60 frames per second in the menus and in every place of the story. Three of the six mysteries have been tested there. Most other tests were made in the emulator Vita3K. What was tested and measured is in [vita-port-plan.md](../docs/vita-port-plan.md#measured-on-a-real-console).

| File | What it does |
|---|---|
| `build.zig` | `zig build vita`: compiles the game and packs the `.vpk` |
| `get-sdk.sh` | Gets the VitaSDK of the releases on Linux, see [Building](#building) |
| `src/start.c` | Where the program begins: folders, log, and what the system does not have |
| `src/window.c` | The screen, and the start of vitaGL |
| `src/gl.c` | The part of OpenGL that `src/gfx.c` uses |
| `src/input.c` | The corners of the rear touch pad as L2, R2, L3 and R3 |
| `src/compile.c` | Hands over the shader for people and animals, and compiles it on the console after a change |
| `src/measure.c` | What the profiler asks: graphics chip, processor and memory |
| `src/trophy.c`, `tools/trophies.c`, `trophy` | Achievements as trophies; the program that packs their list and pictures during the build; the platinum trophy |
| `shaders` | Four compiled shaders: three from [ClassiCube](https://github.com/ClassiCube/ClassiCube), and our own, `skin_v` |
| `sce_sys` | Icon and pictures for the home screen of the Vita. They must be PNG files with a palette of up to 256 colours, or the console may refuse to install the package (error `0x8010113D`). |

## Playing

1. Install `kit-mystery-…-vita.vpk` with VitaShell.
2. Copy `FileSystem.pak` to `ux0:data/kit-mystery/gamedata`. On a PC, `kit-extract` takes it out of your ROM. Starting the game once creates the folders. If the file is missing, a message says so.
3. Packages go into `ux0:data/kit-mystery/mods`.

`libshacccg.suprx`, which many other games with vitaGL ask for, is not needed. The logo of vitaGL, the graphics library, appears for a moment at the start.

With the plugin NoTrpDrm, achievements are also trophies of the console, see [docs/achievements.md](../docs/achievements.md#trophies-of-the-ps-vita). Without it the game shows its own notices.

| Buttons | |
|---|---|
| Sticks, Cross, Circle, Square, Triangle, L, R, Start, Select | As on a PlayStation controller. The options show the list under CONTROLS. |
| L2, R2, L3, R3 | The corners of the rear touch pad: top left, top right, bottom left, bottom right. A finger counts where it is put down, so one that slides into a corner does nothing. |
| Touch screen | Tap things, people and buttons, and drag, as with a mouse |

The interface starts at 150 %, because the screen is small. Options, PICTURE, "Interface size" makes it smaller.

With a PlayStation TV the controller has the real buttons. It has no touch screen, and nothing needs one.

## Building

Zig compiles the game, as for the PC. The C library, SDL, vitaGL and the programs that make a `.vpk` come from [VitaSDK](https://vitasdk.org) with two packages:

```
vdpm sdl3 vitaGL
zig build vita -Dvitasdk=FOLDER
```

FOLDER is the one with `bin` and `arm-vita-eabi` in it. Without `-Dvitasdk`, the variable `VITASDK` counts. The result is `zig-out/kit-mystery-VERSION-vita.vpk`. It contains no files of the game.

`vdpm` gets the newest versions. `gl.c` depends on how vitaGL behaves, so a newer one than that of the releases has to be tried on a console first. On 64-bit Linux, [get-sdk.sh](get-sdk.sh) gets exactly the versions of the releases, and checks each download:

```
sh vita/get-sdk.sh FOLDER
```

[GitHub](../README.md#builds-on-github) builds the package this way, too. To move to newer versions, change the addresses and checksums in the script.

## How it stays out of the shared code

- **The linker redirects a few calls of SDL.** `SDL_GL_SwapWindow`, for example, goes to `__wrap_SDL_GL_SwapWindow` in `window.c`. The list is `wrapped` in `build.zig`. The shared code does not know about it.
- **The shared code asks what the system has**, not which system it is. `start.c` fills in `sys` (see `System` in `src/ui.h`), and the files in `ui` ask for `system.window`, `system.mouse` and `system.corners`. That is why the options offer no resolution and no anti-aliasing here, and why the prompts always show the buttons of a PlayStation controller. Another console can use the same.
- **Entering a place reads as little as possible.** `sys.keep` in `start.c` is the memory in MB that models and textures may take before places that Kit has left are released. If it is not 0, a thread also reads the archive and the packages ahead. Both are in the shared code and work on every system, see `--keep` in the [README](../README.md).
- **Holes in textures are made a little smaller.** The shader for them leaves out what is less than 50 % opaque, and the PC draws the line at 40 %. Without a correction, thin things such as the wire of the chicken coop disappear from a distance. `gl.c` makes the smaller versions of such textures itself for this reason.
- **New letters go straight into their texture.** `glTexSubImage2D` of vitaGL copies the whole texture if the chip has used it lately. For the 4 MB with the letters that takes 60 ms. A new letter is written where nothing has been drawn from yet, so `gl.c` does without the copy.
- **Some smaller versions of textures are made here.** If a width is a multiple of 8 plus 1, such as 25, vitaGL takes the rows for shorter than they are, and its smaller version is slanted. On the console this showed as dark squares around small pictures, but not in Vita3K.
- **The shaders are compiled already.** The Vita cannot compile shaders without a file by Sony, and those of `src/gfx.c` would need it. The three of ClassiCube can only move a corner and multiply a texture by a colour. `gl.c` does the rest: it works out the light on the processor, eight corners at once, and draws tints and the blur in several passes. Corners with fixed colours need no light and stay in the memory of the graphics chip.
- **People and animals have a shader of their own.** `skin_v.cg` does what `VS_SKIN` in `src/gfx.c` does on the PC: it puts them onto their bones and lights them. If one of the two changes, the other has to follow. The option `--cpu-skins` switches the shader off, to compare the two ways.
- **`glDrawArrays` starts at 0 if the colours are new.** For another first corner, this version of vitaGL takes the wrong ones if a part of them is not in a buffer. `attributes()` in `gl.c` moves the addresses instead.

A new function of OpenGL in `src/gfx.c` has to be added to the list at the end of `gl.c`. If it is missing, the log says so and the game does not start.

### Changing the shader for people

`skin_v.gxp` was compiled from `skin_v.cg` on a console, because Sony's compiler exists only there. After a change of `skin_v.cg`, the two do not belong together any more. `compile.c` notices that by a checksum, and the console compiles the new source when the game starts:

1. The console needs `libshacccg.suprx` in `ur0:data`. The file belongs to Sony and must not come with the game. [ShaRKBR33D](https://github.com/Rinnegatamante/ShaRKBR33D) installs it with one press.
2. Start the game. The log, `ux0:data/kit-mystery/log.txt`, has to say `skin_v.cg compiled` and `people and animals are moved by the graphics chip`. If the compiler finds a mistake, its message is there too, and the processor moves people and animals for now.
3. Look at some people while they walk.
4. Copy `ux0:data/kit-mystery/shaders/skin_v-….gxp` to `shaders/skin_v.gxp`, and write the eight digits of its name into `MADE_FROM` in `compile.c`.

## Tests

The Vita has no command line. If `ux0:data/kit-mystery/options.txt` exists, it holds what would be on it, for example:

```
--fast --auto "area:Attic:1 wait:60 shot:ux0:data/kit-mystery/attic.png tour mem"
```

Without `options.txt`, the game starts as usual. The log is `ux0:data/kit-mystery/log.txt`.

### Measuring on a console

To find out where the game is slow:

1. Start the game once and end it. Create `ux0:data/kit-mystery/saves/settings.txt` with the line `profiler 3`, or change that line if the file is there already.
2. Play: the title, the menus, the back yard, the dining room, some conversations.
3. End the game with QUIT in the main menu. Only then the log gets its summary; the file is complete up to the last second in any case. The measurement is `ux0:data/kit-mystery/saves/profile.csv`.

What the numbers mean is in [docs/profiling.md](../docs/profiling.md). For the graphics chip, a scene gets a number that the chip writes into memory when it is done, and a thread of its own looks for it.

### In the emulator Vita3K

- Choose **OpenGL** as the renderer. With Vulkan, version 0.2.1 (build 4739) crashed before it reached the game.
- `ux0:` is the folder `ux0` in the emulator's own folder for files.
- The left mouse button is a finger on the screen, the right one a finger on the rear touch pad.
- After a change of `skin_v.cg`, the emulator cannot compile it without Sony's file. The new shader from a console works there: copy it to `ux0:data/kit-mystery/shaders`.
- Shaders that make whole numbers out of others can look right there and wrong on a console. The chip of the Vita rounds to the nearest number, the emulator cuts off.
- The picture and the logic can be judged there, the speed cannot. Errors of vitaGL with textures may not show there either.
