# The PS Vita version

The game itself is the same as on a PC: everything in `src` and `ui` is shared. This folder holds only what the Vita does differently.

**It has been tested in the emulator Vita3K only, never on a real console.** How fast it runs there is not known yet. What was tested is in [vita-port-plan.md](../docs/vita-port-plan.md#state-of-2026-12-25).

| File | What it does |
|---|---|
| `build.zig` | `zig build vita`: compiles the game and packs the `.vpk` |
| `src/start.c` | Where the program begins: folders, log, and what the system does not have |
| `src/window.c` | The screen, and the start of vitaGL |
| `src/gl.c` | The part of OpenGL that `src/gfx.c` uses |
| `src/input.c` | The corners of the rear touch pad as L2, R2, L3 and R3 |
| `src/measure.c` | What the profiler asks: graphics chip, processor and memory |
| `shaders` | Three compiled shaders from [ClassiCube](https://github.com/ClassiCube/ClassiCube) |
| `sce_sys` | Icon and pictures for the home screen of the Vita |

## Playing

1. Install `kit-mystery-…-vita.vpk` with VitaShell.
2. Copy `FileSystem.pak` to `ux0:data/kit-mystery/gamedata`. On a PC, `kit-extract` takes it out of your ROM. Starting the game once creates the folders. If the file is missing, a message says so.
3. Packages go into `ux0:data/kit-mystery/mods`.

`libshacccg.suprx` is not needed. The logo of vitaGL, the graphics library, appears for a moment at the start.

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

## How it stays out of the shared code

- **The linker redirects a few calls of SDL.** `SDL_GL_SwapWindow`, for example, goes to `__wrap_SDL_GL_SwapWindow` in `window.c`. The list is `wrapped` in `build.zig`. The shared code does not know about it.
- **The shared code asks what the system has**, not which system it is. `start.c` fills in `sys` (see `System` in `src/ui.h`), and the files in `ui` ask for `system.window`, `system.mouse` and `system.corners`. That is why the options offer no resolution and no anti-aliasing here, and why the prompts always show the buttons of a PlayStation controller. Another console can use the same.
- **Holes in textures are made a little smaller.** The shader for them leaves out what is less than 50 % opaque, and the PC draws the line at 40 %. Without a correction, thin things such as the wire of the chicken coop disappear from a distance. `gl.c` makes the smaller versions of such textures itself for this reason.
- **The shaders are compiled already.** The Vita cannot compile shaders without a file by Sony, and those of `src/gfx.c` would need it. The three here can only move a corner and multiply a texture by a colour. `gl.c` does the rest: it works out the light on the processor, and draws tints and the blur in several passes.

A new function of OpenGL in `src/gfx.c` has to be added to the list at the end of `gl.c`. If it is missing, the log says so and the game does not start.

## Tests

The Vita has no command line. If `ux0:data/kit-mystery/options.txt` exists, it holds what would be on it, for example:

```
--fast --auto "area:Attic:1 wait:60 shot:ux0:data/kit-mystery/attic.png tour mem"
```

Without `options.txt`, the game starts as usual. The log is `ux0:data/kit-mystery/log.txt`.

### Measuring on a console

How fast the game runs on a real Vita is the largest open question. To find out:

1. Start the game once and end it. Create `ux0:data/kit-mystery/saves/settings.txt` with the line `profiler 3`, or change that line if the file is there already.
2. Play: the title, the menus, the back yard, the dining room, some conversations.
3. End the game with QUIT in the main menu. Only then the log gets its summary; the file is complete up to the last second in any case. The measurement is `ux0:data/kit-mystery/saves/profile.csv`.

What the numbers mean is in [docs/profiling.md](../docs/profiling.md). For the graphics chip, a scene gets a number that the chip writes into memory when it is done, and a thread of its own looks for it.

### In the emulator Vita3K

- Choose **OpenGL** as the renderer. With Vulkan, version 0.2.1 (build 4739) crashed before it reached the game.
- `ux0:` is the folder `ux0` in the emulator's own folder for files.
- The left mouse button is a finger on the screen, the right one a finger on the rear touch pad.
- The picture and the logic can be judged there, the speed cannot.
