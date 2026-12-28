# Profiler

The profiler shows where the time of a frame goes, and how much memory and disk the game uses. It works on every system, on the screen, in a file, or both. It is not in the options of the game.

## Switching it on

| Where | How |
|---|---|
| `settings.txt`, next to the save slots | A line `profiler 1`: on the screen. `profiler 2`: into the file. `profiler 3`: both. `profiler 0`: off. It stays that way until you change it. |
| Command line, for one run | `--profiler screen`, `file`, `both` or `off`. This goes before the line in `settings.txt` and is not saved. |
| [Console](../README.md#console), while the game runs | `opt.profiler = 1`, with the same numbers as in `settings.txt` |

If there is no `settings.txt` yet, create one with only this line. The game may write this file while it runs, so edit it before you start the game.

On a PS Vita the file is `ux0:data/kit-mystery/saves/settings.txt`. `--profiler` can stand in `ux0:data/kit-mystery/options.txt`, see [vita/README.md](../vita/README.md#tests).

## On the screen

The numbers are means of the last second. They change about three times a second.

| Shown | Meaning |
|---|---|
| Graph | The last 120 frames. Pale: how long the frame took. Gold: how long the processor worked on it. The line is at 16.7 ms, which is 60 frames per second. The top is 50 ms. |
| Frame, 99 %, longest, late | Mean time of a frame; the time that 99 of 100 frames stay below; the longest one; how many took more than 25 ms |
| Processor | The work of the main thread for one frame, without waiting. The parts below it add up to this number, except for "Waiting". |
| Graphics chip | The work of the graphics chip for one frame. "-" if the driver does not tell. |
| Memory | See below |
| Disk | Reads, amount and time in the last second, and what was written |
| Last late frame | What took the longest in the last frame above 25 ms, and which files were loaded in it |

| Part of the processor's time | Contains |
|---|---|
| Input | Keyboard, mouse, controllers, events of the system |
| Logic | Movement, camera, collisions, conversations: 30 times a second |
| Scripts | The Lua scripts of the game and of packages |
| Animation | Poses of characters and moving parts of a place |
| Scene | Sorting the place and the characters and handing them to the graphics chip |
| Interface | Menus, prompts and texts |
| Sound | Starting and stopping sounds. The mixing runs in a thread of its own: "of it sound" under "Load, one core". |
| Loading | Unpacking and preparing models, textures and pictures |
| Disk | Waiting for files. What a thread reads ahead (`--keep`, and always on the Vita) is not in it, and does not count as a read either. |
| Profiler | What the profiler itself needs |
| Other | Everything else |
| Waiting | The processor is done with this frame and does nothing until the screen shows the next one. **More is better**: it is the reserve that is left. At 60 frames per second, the work and the waiting together are about 16.7 ms. Only when frames are late can a long wait mean something bad: then the graphics chip is not ready in time. |

"Load, one core" is what all threads of the game use together. 100 % is one core that is always busy, so it can be more.

| Part of the graphics chip's time | Contains |
|---|---|
| Scene | The place with everything in it |
| Blur | The blurred place behind the title |
| Smoothing | FXAA. The cost of MSAA is part of the scene. |
| Interface, Profiler | Menus, prompts and texts; the numbers of the profiler |

| Memory | Meaning |
|---|---|
| Program | Everything the system has given to the game |
| Video memory | On the PS Vita only |
| Models, Textures, Vertices, Sounds, Scripts | What the game itself has loaded. Textures and vertices are usually in the memory of the graphics chip. |

## In the file

`profile.csv` is written next to `settings.txt`, one line per second. Every spreadsheet program can open it. A new start overwrites it, so keep a copy of a measurement that you still need.

| Columns | Meaning |
|---|---|
| `second`, `place` | Seconds since the profiler was switched on; the area or the menu |
| `frames`, `fps`, `frame_ms`, `frame_ms_99`, `frame_ms_longest`, `slow_frames` | As on the screen. Slow is more than 25 ms. |
| `cpu_ms`, `cpu_…_ms` | Work of the main thread for one frame, and its parts. `cpu_wait_ms` is not in `cpu_ms`. |
| `gpu_ms`, `gpu_…_ms` | The graphics chip for one frame, and its parts. Empty if it is not known. |
| `cpu_load_percent`, `sound_load_percent` | All threads, and the one that mixes the sound, in percent of one core |
| `program_mb`, `video_mb`, `models_mb`, `textures_mb`, `vertices_mb`, `sounds_mb`, `scripts_mb` | Memory in MB. Empty if it is not known. |
| `draws`, `triangles`, `script_allocations` | For one frame. The last one counts how often the scripts asked for memory. |
| `disk_reads`, `disk_read_kb`, `disk_read_ms`, `disk_written_kb` | In this second, not for one frame |
| `longest_frame` | What took the longest in the longest frame of this second, and which files were loaded in it |

When the profiler is switched off or the game ends, the log gets one line for each place: number of frames, their mean time, processor, graphics chip, longest frame and late frames. For automatic tests, the step `profile` of `--auto` writes the numbers of the last second to the log.

## What to keep in mind

- **Vertical sync.** With it, a frame always takes 16.7 ms or more. To compare two versions, look at "Processor" and "Graphics chip", or switch vertical sync off in the options.
- **The first second** after a start or a change of place contains the loading.
- **A graphics chip with little to do** slows itself down to save power. Its times then get longer although the work is the same.
- **PS Vita: the window counts as one part.** The chip draws the whole picture in one go, so scene and interface cannot be told apart. Only the blur is separate. The time may also contain a wait until the screen has released the picture. If the chip shows about 16.7 ms at 60 frames per second, it is not necessarily busy all that time.
- **PS Vita in an emulator:** the times say nothing about a real console, and the graphics chip always shows about 16 ms. Video memory is missing there.
- **PS Vita: the load is missing**, on a console as well. The system does not tell a game how busy the processor is.

## How it works

`src/prof.c` keeps a record for each of the last 1,024 frames. Exactly one part counts at any moment: `prof(P_DISK)` switches to another one and returns the one before. The graphics chip is asked with the timers of OpenGL, and its answers are collected some frames later, so that nobody has to wait. If the profiler is off, each of these places costs one comparison.

The look of the numbers is in `ui/screens/profiler.xml`. It gets them in the table `profile`, see [ui/README.md](../ui/README.md#functions-and-data). With `--dev` or `--devtilde`, F5 reads the file again. The picture of the numbers is made new about three times a second and repeated in between. Together the profiler takes about 0.03 ms of a frame on a PC (Ryzen 5 5600).

On the PS Vita, `vita/src/measure.c` answers in place of OpenGL and the system.
