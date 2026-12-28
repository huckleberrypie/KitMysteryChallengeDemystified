# PS Vita port: feasibility and plan

The first section says what is built. Everything after it is the plan of 2026-12-23, kept because of its measurements and reasons. Where the two differ, the first section is right.
It belongs to the [native client](../README.md) and extends the [roadmap](native-roadmap.md).

## State of 2026-12-25

**The Vita version runs on a real console, and it can be finished in the emulator Vita3K.** On the console, the menus and all places of the story were measured, but no mystery is known to have been played to its end there yet. How to build, install and use it is in [vita/README.md](../vita/README.md).

| Step of the plan | State |
|---|---|
| 1. Shared improvements | Done, except for the `.new` files |
| 2. First picture | Done, in the emulator |
| 3. Measurement | Done, for the menus and all places of the story, see [below](#measured-on-a-real-console) |
| 4. Playable | Done |
| 5. Speed | Done: 60 frames per second in every place of the story |
| 6. Release | The package is there. Still missing is a mystery played to its end on a console. |

### What became different

| The plan said | Now |
|---|---|
| VitaSDK's GCC compiles the game | Zig compiles and links it. VitaSDK gives the C library, SDL, vitaGL and the packing tools. |
| Players need `libshacccg.suprx` | They do not. The package has four compiled shaders: three simple ones, and one that moves people and animals, see the [sixth round](#measured-on-a-real-console). |
| Solve Mode and the closer look need other places, because L2 and L3 are missing. The rear touch pad stays unused. | The corners of the rear touch pad are L2, R2, L3 and R3. R3 has no function yet, as on a PC. |
| Button pictures from a folder `ui/buttons/vita` | The PlayStation pictures that were there already |
| A scale of about 1.3 for text | The whole interface grows, to 150 % at first. It is an option on every system, see [Interface size](../ui/README.md#interface-size). |
| Hide options without a meaning | The shared code asks what a system has, see `system` in [ui/README.md](../ui/README.md). Resolution, anti-aliasing and mouse are left out. |

### Measured on a real console

The [profiler](profiling.md) ran nine times on 2026-12-25, for 57 minutes in all: with the first version, and after the rounds of changes below. The table shows the second, the third and the last time. **Every place of the story runs at 60 frames per second now.** At that rate, a frame has 16.7 ms. The numbers include about 1 ms for the profiler itself.

| Place | Processor, second time | Processor, third time | of that, drawing the place | Graphics chip | Processor, last time |
|---|---|---|---|---|---|
| Main menu | 9.6 ms | 6.8 ms | 2.0 ms | 13.3 ms | 4.3 ms |
| **Front Yard** | **17.6 ms, 56 frames per second** | **11.9 ms** | 6.2 ms | 8.0 ms | **5.0 ms** |
| **Dining Room** | **17.8 ms, 56 frames per second** | **11.6 ms** | 6.3 ms | 6.8 ms | **5.6 ms** |
| Backyard | 12.9 ms | 8.3 ms | 4.0 ms | 11.6 ms | 5.3 ms |
| Hallway | 12.1 ms | 7.7 ms | 3.4 ms | 11.2 ms | 5.3 ms |
| Sleeping Porch | 7.9 ms | 5.7 ms | 1.6 ms | 12.4 ms | |
| Roger's street, Downtown | | 9.5 and 9.7 ms | 4.5 and 4.6 ms | 10 ms | |
| The four places of the school | | 6.5 to 7.5 ms | 2.6 to 3.3 ms | 10.8 to 12.9 ms | |
| The two shops, Ruthie's street, Mr. Hugo's block, the hobo jungle | | 6.0 to 8.4 ms | 2.1 to 3.9 ms | 10.5 to 13.6 ms | |
| Living Room, attic, four bedrooms | 7.5 to 13.5 ms | | | 5.8 to 10.9 ms | attic 4.4 ms |
| Chicken coop | | | | | 5.4 ms |
| Meme Plaza, a sample package | | | | | 4.8 ms |

The time of the graphics chip contains waiting for the screen, see [profiling.md](profiling.md#what-to-keep-in-mind). It gets longer when the processor is ready earlier.

**The last recording** is 9 minutes long, with the packages Meme Plaza and Detective Kit in use. All its places ran at 59.9 to 60 frames per second, and 51 of 32,273 frames were late, nearly all of them while something was loading. The log had no warnings. At the end, the program used 36 of 128 MB, and the graphics chip 30 MB.

The longest stops used to be those when Kit enters another place. The [seventh round](#entering-a-place) is about them. What is left:

| Stop | How long |
|---|---|
| Start of the game, before and at the beginning of the logos | 1.0 and 0.55 s |
| First visit to a place, behind the black picture | 0.13 to 0.3 s |
| Showing a notebook in Load Game | 35 to 75 ms |
| The profiler itself, now and then | up to 108 ms, only while it is on |

**First round.** The steady work was fine then, except for the credits. What disturbed were single long frames:

| What was slow | Reason | Change | Second measurement |
|---|---|---|---|
| About 60 frames of 60 to 70 ms, all over the game | Each time a new letter was needed, vitaGL copied the whole texture with all letters, 4 MB, out of the slow memory of the graphics chip | The letter is written into the texture directly | Gone |
| Credits, 24 ms per frame for the interface | In every frame the whole text was wrapped twice and drawn once, also what is outside of the window | The line breaks are remembered, and only visible lines are drawn | 3.9 ms |
| Entering the hallway, about 400 ms | More than half of it went into about 160 small reads | The archive is read in blocks, and the last ones are kept | About 250 ms |
| The title, once 411 ms | The logo with its shadow was drawn just when it had to appear | It is drawn at the start, while the screen is still black | 37 ms |

**Second round.** Drawing took too long in the front yard and the dining room. It takes half the time now. The number of draw calls was not the reason, but the work for each corner of a triangle, more than 200 cycles of the processor:

| Reason | Change |
|---|---|
| Most corners of a place bring fixed colours, 9,500 of 13,300 in the front yard. They were converted and copied again in every frame. | They go to the graphics chip once, together with the model |
| The light on the others called four functions of the C library for each corner | It is worked out for eight corners at once, with the vector unit of the processor. The colours are exactly the same: 10 million corners were compared. |
| The compiler did not count on a C library, and called functions to copy four bytes or for a square root | It is told what the console has |

**Third round.** The first three measurements drew everything in a place, also what is behind the camera. Now the game leaves out what lies outside the view: every mesh of the place on its own, every person and animal before their mesh is put onto the bones, and every shadow. The bones still move, because taps and collisions need them. Textures are loaded as early as before, so nothing stops when the camera turns.

| While the camera turns and Kit walks about | Before | Now |
|---|---|---|
| Draw calls per frame, front yard | 220 | 99 |
| Draw calls per frame, dining room | 270 | 94 |
| Draw calls, all 22 places of the story together | 100 % | 39 % |
| People and animals drawn, all places together | 100 % | 64 % |
| Drawing the front yard in Vita3K, mean of four directions | 1.0 ms | 0.5 ms |
| Drawing the dining room in Vita3K, mean of four directions | 1.3 ms | 0.8 ms |

Only the ratio counts in the last two lines, a console takes longer. The frame does not get faster where everything is in front of the camera.

The console confirmed it. Means of all seconds in a place without loading, third and fourth measurement:

| Place | Processor before | Now | of that, drawing the place | Draw calls |
|---|---|---|---|---|
| Front Yard | 11.1 ms | 7.4 ms | 5.7, now 3.4 ms | 244, now 124 |
| Hallway | 7.2 ms | 6.0 ms | 3.3, now 2.2 ms | 260, now 109 |
| Main menu | 6.9 ms | 5.6 ms | 2.3, now 0.9 ms | 175, now 56 |

**Fourth round.** The fourth measurement also had two sample packages as a worst case: Meme Plaza, an open place where Kit and ten others can be in view at once, and the detective outfit, which has 4.5 times as many triangles as Kit's own. With a view over the whole plaza it was too much: 18.6 ms and 53 frames per second, and with the outfit 25 ms and 40 frames. There were only about 85 draw calls. The time went elsewhere:

| Reason | Change | Count in the plaza, one frame |
|---|---|---|
| Three corners were moved, lit and copied for every triangle of a person, although most triangles share theirs with others. The outfit alone took 6 ms. | Each point is done once. A list that stays in the memory of the graphics chip says which triangles use it. | 10,560 corners, now 3,205 points; with the outfit 14,907, now 4,292 |
| A shadow looked at every triangle of each mesh around the feet. The meshes of the plaza are large. | Every 8 triangles of a mesh have a box around them, and a shadow leaves out the boxes that are too far away | 21,114 triangles, now 1,526 and 2,642 boxes |

Both help every place with people in it, on every system. In Vita3K, moving and drawing the plaza takes 0.8 instead of 1.1 ms, and the game needs 8.8 instead of 11.1 MB there. The pictures are the same.

The console confirmed it, with the plaza in wide view, 80 draw calls or more:

| | Before | Now |
|---|---|---|
| Frames per second | 50.4 | 59.9 |
| Processor | 19.9 ms | 10.2 ms |
| of that, bones and points | 4.0 ms | 3.0 ms |
| of that, drawing the place and the people | 12.9 ms | 4.7 ms |

Reading in 16 blocks of 8 KB instead of 4 of 32 KB was tried as well. It should have been faster, but took 7 % longer in the five places that were entered both times, so the larger blocks are back.

**Fifth round.** The chicken coop was in none of the recordings, but playing showed that it was heavy. The interface was the reason: with 20 eggs it took more than six times as long as in the backyard, and every second frame took twice as long as the others. The 3D picture behind it is cheap.

| Reason | Change |
|---|---|
| Each of the 30 logic steps per second built the whole interface again to see what a key or a click hits, also when there was none | Only when something was pressed, moved or typed |
| Numbers from Lua became a text and then a number again. Fixed numbers and colors were read from their text in every frame. | Numbers stay numbers, and what is fixed in a file is read once, when it is loaded |
| The coop worked out the size of its picture several times for every egg, also for eggs that lie still | Once when the window changes, and an egg only while it moves, is pointed at or is carried |

The time of the interface for one frame. Only the ratio counts here, a console takes about three times as long as Vita3K:

| Screen | On the PC, before | Now | In Vita3K, before | Now |
|---|---|---|---|---|
| Chicken coop with 20 eggs | 0.43 ms | 0.16 ms | 2.0 ms, every second frame 2.6 | 0.63 ms, all frames alike |
| Chicken coop, empty | 0.18 ms | 0.09 ms | | |
| Clue book | 0.10 ms | 0.05 ms | | |
| Evidence | 0.16 ms | 0.08 ms | | |
| Pause | 0.17 ms | 0.10 ms | | |
| Backyard, only the lines at the edge | 0.06 ms | 0.05 ms | 0.30 ms | 0.22 ms |

Opening the coop also made one frame longer, 35 ms in Vita3K: its picture, the eggs, three pictures of buttons and 59 letters were needed all at once. Now the coop is got ready while the backyard loads, behind the black picture. The longest frame when it opens is an ordinary one, and nothing is read. Loading the backyard takes 35 ms longer for that in Vita3K the first time, and 2 ms after that. Other screens can do the same with `ready-in`, see the [interface files](../ui/README.md#behaviour).

The console confirmed the first part, but not the second. Means of all seconds in the coop:

| | Before | Now |
|---|---|---|
| Processor | 12.0 ms | 6.1 ms |
| of that, the interface | 9.0 ms | 3.2 ms |

Opening it still took 58 ms once. The coop has a song of its own, and the song with its instruments was read and unpacked at that moment. The test had opened the screen without the song. A screen now names its song in `ready-music`, and it is loaded with the place too. In Vita3K, opening the coop reads nothing any more. The backyard needs 0.3 MB more memory for it. The console confirmed this: the first time the coop opened, the longest frame had 53 ms, but 42 of them were the profiler. The second time it was an ordinary one.

The first test also showed dark squares around the pictures of the buttons at an interface size of 100 %. vitaGL makes the smaller versions of a texture wrongly if its width is a multiple of 8 plus 1, and those pictures were 17 and 25 pixels wide. Pictures among letters have no smaller versions any more, and for other textures of such a width the game makes them itself. This error does not show in Vita3K. On the console it is gone.

**Sixth round.** Other games with vitaGL show far more triangles at the same speed. The difference: their graphics chip moves the figures, and here the processor did. It put every point onto its bones, lit it, and copied it, in every frame. About half the time for the plaza went into that. It had been a decision, so that nobody needs `libshacccg.suprx`.

| Reason | Change |
|---|---|
| The processor moved and lit every point of a person | The points stay in the memory of the graphics chip, and a shader moves and lights them. The processor only works out the bones. On the Vita, the shader was compiled once on a console and comes with the package, so nobody needs `libshacccg.suprx` for it. |
| The shadow of each person was cut out of the floor again in every frame | It is kept until the person or the floor moves |
| Each shadow was a draw call | Shadows that follow each other are one |

| Meme Plaza with the detective outfit, in Vita3K | Before | Now |
|---|---|---|
| Bones and points | 0.27 ms | 0.13 ms |
| Drawing the place and the people | 0.62 ms | 0.41 ms |
| Draw calls | 60 | 52 |

Only the ratio counts here too. On the console it helped even more. The plaza in wide view, with about 9,000 triangles both times:

| | Before | Now |
|---|---|---|
| Processor | 10.2 ms | 4.7 ms |
| of that, bones and points | 3.0 ms | 0.6 ms |
| of that, drawing the place and the people | 4.7 ms | 1.7 ms |

The points take 0.5 MB more memory there. A clip is prepared when it is first shown, which takes 0.2 to 0.7 ms in Vita3K.

**The shades differ a little.** The positions are exact in all 157 skins of the game and the sample packages. The light is not: the processor took the direction of a surface from the triangles as they lie in that moment, and the shader turns directions that were worked out before. They are 1.2 degrees off on average. A fold of a long skirt can look darker or lighter while somebody walks. This is the same on a PC, where the shader is used as well.

**The first version tore the figures apart on the console**, but not in Vita3K. The shader makes a whole number out of the number of a bone, and had added a half to it first. A PC and Vita3K cut off what follows the point. The chip of the Vita rounds to the nearest number, and took the next bone for every odd one. Now a quarter is added, which is right both ways. With rounding built into the emulator's translation of the shader, Vita3K showed the same torn figures as the console, and whole ones after the change. The console compiled the corrected version as well, and what it made is now in the package.

### Entering a place

**Seventh round.** On the console, the game stood still for 0.2 to 0.75 seconds whenever Kit entered a place. In the two longest stops, more than half of that was reading.

| Reason | Change |
|---|---|
| A place was released when Kit left it, and loaded again when she came back | Places stay in memory as long as all models, textures and vertices together need at most 48 MB. After that, the one she left first goes first. All 24 places of a mystery need up to 44 MB. |
| The memory card is slow, and a place has a hundred small files | A thread reads `FileSystem.pak` (9.7 MB) and up to 16 MB of packages into memory while the logos and the title are showing. What has not arrived yet is read as before. |
| Unpacking took one bit at a time | It takes as many as it needs at once, in the archive and in zip files |
| The format of a texture was looked up again for every pixel | Once for each texture. Decoding takes about a quarter of the time. |
| The search for ceilings put every triangle into its place before it looked which way it faces | It looks first |
| The memory of the scripts was cleared up all at once | A little in every tick |

The longest frame each time, on the console:

| Place | First visit, before | of that, reading | First visit, now | Later visits, before | Later visits, now |
|---|---|---|---|---|---|
| Meme Plaza, a sample package | 759 ms | 431 ms | 294 ms | 509 ms | 35 ms |
| Front Yard | 640 ms | 354 ms | 170 ms | 318 to 466 ms | 31 to 45 ms |
| Backyard | 458 ms | 168 ms | 261 ms | 329 ms | 63 ms |
| Backyard, out of the chicken coop | | | | 160 to 177 ms | 71 to 88 ms |
| Hallway | 206 to 238 ms | 64 to 87 ms | 126 ms | the same | 26 to 42 ms |
| Attic | 223 to 254 ms | 70 to 92 ms | there already, from the title | the same | 20 to 51 ms |
| Dining Room | not recorded | | 180 ms | not recorded | 27 ms |

Entering a place reads next to nothing from the card any more, 4 KB at most. The log says `read ahead: 32 files, 11.2 MB in 1.2 s`, that is the archive and the two packages, and it is done while the logos are showing. After six places, their models, textures and vertices took 27 of the 48 MB. What is left of a first visit is preparing textures and models.

The emulator reads from the disk of a PC, so it shows only what the processor does. The longest frame in Vita3K:

| Place | First visit, before | First visit, now | Later visits, before | Later visits, now |
|---|---|---|---|---|
| Hallway | 36 ms | 27 ms | 25 ms | no longer than any other frame |
| Front Yard | 46 ms | 35 ms | 38 to 39 ms | the same |
| Backyard | 81 ms | 73 ms | 46 ms | the same |
| Attic | 27 ms | 19 ms | 26 to 32 ms | the same |
| Living Room | 25 ms | 24 ms | 25 ms | the same |

The first visit to the Backyard also prepares the chicken coop, see the fifth round. It is the longest one on the console too, after the plaza.

`start.c` switches both on with `sys.keep`. On a PC they are off, because files are fast there; `--keep 48` switches them on for tests.

Tried and left out: making the smaller versions of textures four bytes at a time in `gl.c`. That work takes only 0.1 ms for a place. The waiting for the graphics chip around it takes longer in Vita3K, but that says nothing about the console.

### The blur behind the title

Without a shader of its own for it, the Vita has to blur by drawing a picture many times over itself. It did so with 14 layers, and once more over the whole window. Now the place is made four times smaller first, blurred there, and stretched over the window once. Beside the old picture, no difference can be seen.

| At 960 x 544 | Before | Now |
|---|---|---|
| Pixels to paint for the blur, without the place itself | 10.5 million | 1.0 million |
| Preparing the logo with its shadow, in Vita3K | 1,085 ms | 133 ms |

The logo is drawn by the processor, with a blur of its own for the shadow. It was drawn larger than it is shown, and it divided for every pixel, which the processor of the Vita has no instruction for.

### What was tested in Vita3K

| Test | Result |
|---|---|
| Tour of all 24 areas in all 6 mysteries | 144 of 144 good, no script errors |
| The automated player | Mysteries 2 to 6 and the sample mystery of a package, each to its ending. Mystery 1 has no list of steps for it. |
| Pictures of rooms and menus, beside those of the PC at 960 x 544 | Equal, except for smoothed edges |
| Sticks, Cross, Circle, Square, L, Start, tapping, the four corners | They do what they should |
| Saving | Notebooks are there again after a restart |
| Memory | 4 to 5 MB of textures, as on the PC |

**Not tested, or nothing known from the console:** how the sound comes out, how the corners feel under the fingers, and typing on the Vita's keyboard. The keyboard opens for Aunt Millie's questions and closes afterwards, but Vita3K passed no letters to it.

## Summary

- **The port is feasible.** The client already compiles for the Vita's processor type, runs correctly as a 32-bit program, and uses only libraries that exist for the Vita.
- **60 frames per second look reachable.** The largest obstacle is gone: the client looked up every texture by name for every surface it drew, which took 97% of the time of a frame in the dining room. Now all rooms and the five menus that were measured should fit.
- **Memory is no problem any more.** The game needs 7 to 8 MB of data in any place, about 12 MB at most with many pictures of the interface, and this does not grow while playing. SDL and vitaGL need memory of their own, which only a console can show.
- **The story does not have to be finished first.** Scripts, interface files and nearly all of the C code are shared. A story bug that is fixed on the PC is fixed on the Vita.
- **The main work is around the game:** the graphics start-up, a build with VitaSDK, a place for the game files, buttons the Vita does not have, and larger text.
- **Largest uncertainties:** the real speed of the processor with this program, and the shader compiler that players have to install themselves.

**Recommendation:** make the shared improvements first (step 1), then a small prototype on a real Vita (steps 2 and 3). Decide about the rest with its measurements. Release only after mysteries 2 to 6 have been played through on the PC.

## What was tested

These tests used the source of 2026-12-22, before the memory work. The times and memory figures under [Does it fit?](#does-it-fit) were measured again on 2026-12-23. Only the time measurements used a scratch copy with timers in it.

| Question | Result |
|---|---|
| Does the code compile for the Vita's processor? | Yes. All 14 files of the client and 24 of Lua compile for a Cortex-A9 with Zig's compiler. VitaSDK uses GCC instead, which has not been tried. |
| Does the game work as a 32-bit program? | Yes. A 32-bit Windows build toured all 24 areas in all 6 mysteries. All 144 results are equal to those of the 64-bit build. No script errors. |
| Do the graphics calls exist? | Yes. All 52 OpenGL functions that the client uses are declared in vitaGL. Whether each behaves the same is open. |
| Is SDL3 available? | Yes. VitaSDK packages 3.4.22, the same version that the client uses. |
| Can Zig build for the Vita alone? | No. Zig 0.17.1 knows the target `arm-vita`, but has no C library for it. |
| How much is drawn? | 62 to 267 draw calls and 1,700 to 4,600 triangles per frame in the 17 areas counted. That is little. The shadows added since then cost one more draw call per character. |
| Does the interface work at 960 × 544? | Yes, but the text is small, see [Screen](#screen). |

## Does it fit?

### Processor

Time on the PC (Ryzen 5 5600, one core) for two frames and one logic tick. The Vita has 33.3 ms for that at 60 frames per second.

| Place | Before | Now | On the Vita now, estimated |
|---|---|---|---|
| Dining room | 5.6 ms | 0.14 ms | 6 ms (4 to 9) |
| Dining room after ten other places | 8.5 ms | 0.14 ms | 6 ms (4 to 9) |
| Back yard, slowest of all 22 places | not measured | 0.24 ms | 10 ms (6 to 14) |
| Evidence, slowest of five menus | 2.8 ms | 0.37 ms | 15 ms (9 to 22) |

- **The estimate assumes that one core of the Vita at 444 MHz is 40 times slower than the PC**, with 25 to 60 as the range. This factor is a guess from the known data of the processor. Only a real console can confirm it.
- **Graphics calls come on top.** Another port measured about 18 µs per draw call with vitaGL. For the back yard that is about 9 ms, so 19 of 33.3 ms in all.
- **The lookup is done once now.** Each material remembers its texture. Before, it also became slower with every place visited, because the list of textures only grew.
- **Menus are the largest cost now.** All of their expressions are evaluated again in every frame. Since the [fifth round](#measured-on-a-real-console) this takes about half the time.
- **The camera is a small part.** It takes 0.0075 ms per logic tick on the PC, so about 0.3 ms on the Vita. Before it stayed below ceilings, it took 0.010 ms, because it sent out more rays than it needed. The ceilings of a place are listed once while it loads, which takes up to 0.2 ms on the PC and 14 KB. Asking the list takes 0.0003 ms at most there, and nothing while Kit stands still.
- **There is a reserve.** The client uses one thread. The Vita gives a game three cores.

### Memory

| | In one place | Available |
|---|---|---|
| Models | 1 to 2 MB | 256 MB, or about 356 MB with a setting in the package |
| Scripts | about 1 MB | the same |
| Textures and vertices | 1 to 2 MB | 112 MB of video memory |
| Music and sounds | 0.2 to 0.5 MB. All of them together would be 1.7 MB. | the same as models |
| Letters for the interface | 4 MB | the same |
| Pictures of the interface | up to 4 MB | the same |

While a place is loading, the last one is still in memory, so both count for a moment. Then everything that only the last place needed is released. Kit and people who are in both places stay loaded.

Since the [seventh round](#entering-a-place), places stay loaded on the Vita, up to 48 MB for models, textures and vertices together. Textures and vertices are in the memory of the graphics chip. The archive takes 9.7 MB of the 128 MB for the program, and packages up to 16 MB more.

Before, nothing was ever released, and each model file took at least 1 MB. All 174 models took 189 MB, more than the 128 MB that a program gets on the Vita by default.

F3 shows the memory in use (on a PC, with `--dev` or `--devtilde`), and the test step `mem` writes it to the log. This will also serve for the measurement on the console.

### Loading

The game has 2,030 small files, and other ports report that opening files on a memory card is slow. One archive avoids this. The client can read `FileSystem.pak` directly since 2026-12-23, so nothing has to be unpacked. Entering a room should then take about 1 to 3 seconds. This is an estimate as well.

## What has to change

Size: S is a small, contained job. M touches several systems. L needs research.

| Part | Today | On the Vita | Size |
|---|---|---|---|
| Game files | `FileSystem.pak` or loose files in the folder `gamedata` | `FileSystem.pak` in `ux0:data/` | S |
| Graphics start-up | SDL opens an OpenGL 3.3 window | SDL opens a plain window, vitaGL starts by itself | S |
| Shaders | Two small programs in GLSL 3.30 | The same two in a form that vitaGL accepts | S |
| Opaque surfaces | One shader tests every pixel for transparency | Second shader without the test, which suits the Vita's graphics chip | S |
| Build | `zig build` | `zig build vita` calls VitaSDK and makes a `.vpk` | M |
| Buttons | Solve Mode is on L3, the closer look on LT | The Vita has neither | S |
| Button pictures | Xbox pictures for unknown controllers | A folder `ui/buttons/vita`, chosen in `main.c`. ControllerImage has a set for the Vita. | S |
| Touch | None | Arrives as mouse clicks already, but prompts then switch to keyboard names. The control kind with the mouse view makes no sense there and is left out. | S |
| Typing | Real keyboard, or the one of the system through SDL | Tell vitaGL while the Vita's keyboard is open | S |
| Text size | Fixed | A scale for the interface | M, shared |
| Options | Display, resolution, anti-aliasing, vertical sync | Hide what has no meaning | S |
| Saving | Works | Also accept the `.new` file, see below | S, shared |
| Tests | Command line | Test steps from a file, log to a file | S |
| Sound | Works, mixed in software | The same code, through SDL. On this PC it takes about 0.4 % of one processor core. With the factor above that would be about 16 % of one on the Vita, in a thread of its own. | No extra work expected |

**Typing.** Four of Aunt Millie's questions want a typed answer. The Vita's own keyboard is enough for that: SDL opens it when text input starts, and sends the finished answer as one text. The client needs no letters of its own.

The client is ready for this. The keyboard opens only when a question wants a text, a whole answer is accepted at once, and "Write again" opens the keyboard once more. This was tested with a stand-in that behaves like SDL's code for the Vita, not on a console. One thing is left: while the keyboard is open, vitaGL has to be told so with each frame (`vglSwapBuffers(GL_TRUE)`).

Other systems where SDL opens a keyboard, such as the Steam Deck and the Xbox, use the same way.

**Saving.** The client writes `slot1.txt.new` and then swaps it with the old file. The Vita's C library deletes the old file first and renames after that. If the console switches off between the two, only the `.new` file is left. The client has to look for it when a notebook is missing. If the card is full, the new "Not saved" screen already handles it.

## Graphics layer

| Way | For | Against |
|---|---|---|
| **vitaGL** (recommended) | All functions exist, maintained, packaged, used together with SDL3 by other ports | Players need `libshacccg.suprx`. Licence LGPL 3. |
| PVR_PSP2 (OpenGL ES 2) | Supported by SDL3 itself | Several driver files must be added to the package. Their licence has to be checked. |
| Sony's sceGxm directly | Fastest, no extra files for players | A second version of `gfx.c` |
| SDL's 2D renderer | Simple | It has no depth buffer, so it does not suit 3D rooms |

`libshacccg.suprx` is Sony's shader compiler. It may not be shipped with the game. Players extract it once from their own console, and many other ports need it too.

It may be possible to avoid this. The client has only two shader programs, and vitaGL has functions to store and load compiled ones. SDL's own Vita renderer ships compiled shaders in the same way. Whether vitaGL then starts without the file has to be tried.

All drawing is in `gfx.c`, so a later change to sceGxm stays inside one file.

**Depth buffer.** The picture starts 0.05 units from the camera or closer. That needs a depth buffer with 24 bits: things 50 units away are then told apart from 0.003 units on, with 16 bits only from 0.8 units on, and distant walls would flicker. If the console only offers 16 bits, raise `near` in `<camera>` in `ui/theme.xml`.

## Controls

| Action | Vita | Change |
|---|---|---|
| Walk, look around | Left and right stick | None |
| Look, talk, pick up | Cross, or tap the thing | None |
| Back | Circle | None |
| Clue book | Square | None |
| Kit's eyes | Triangle | None |
| Evidence, previous page | L | None |
| Run, next page | R | None |
| Pause, past conversations | Start, Select | None |
| **Solve Mode** | L3 is missing | Proposal: an entry in the evidence and pause screens, for Cross or a tap |
| **The closer look** (aim at things that A does not get otherwise) | LT is missing, L and R are taken | None: a tap on the thing does the same. If it is wanted for the zoom as well, hold Triangle for it and press it briefly for Kit's eyes. |
| Free Play (any place directly) | In the main menu | None |

- **Tapping suits the game.** The DS version was built around it. Dragging eggs and answers works with the same code as the mouse.
- **The rear touch pad** stays unused, so that holding the console does nothing.
- **PlayStation TV** has L3, R3 and L2 with a DualShock, but no touch screen. The game must therefore stay fully playable with buttons.

## Screen

This was the state before the option "Interface size" was made:

![The evidence screen at the resolution of the Vita](images/vita-evidence.png)

The layout works at 960 × 544 without changes. The body text is about 15 pixels high, which is less than 2 mm on the 5-inch screen. It is sharp, but tiring to read. A scale of about 1.3 for text would help. Some screens then need another layout, mainly the evidence, the cases and the options. The roadmap already lists a text size option for all systems.

## Steps

| Step | Content | Done when |
|---|---|---|
| **1. Shared improvements** | Done: texture lookup, memory, text input for the keyboard of the system. Left: `.new` files | All tests pass, pictures are unchanged, a long session stays fast on the PC |
| **2. First picture** | VitaSDK build, graphics start-up, shaders, game files from `ux0:data/` | The main menu appears on a real Vita |
| **3. Measurement** | Test steps from a file, tour of all areas on the console, times written to a log | Real numbers for rooms, menus, loading and memory. **Decide here whether to go on.** |
| **4. Playable** | Buttons, touch, button pictures, text size, options | Mystery 1 played from start to end on the console |
| **5. Speed** | Only what step 3 shows: menus at 30 Hz, second shader, second thread | 60 frames per second in all areas and menus |
| **6. Release** | One archive, precompiled shaders if possible, icon and pictures, guide for players | All six mysteries played on the PC, at least two on the Vita |

Step 1 is useful even if the port is never made.

## The other mysteries

Mystery 1 was played from start to end on the PC without noticeable problems. Mysteries 2 to 6 have been finished by the automated player, with nothing but controller input (`zig build play`). So there is no dead end on the way to their endings. Wording, camera, sound and timing still need somebody who looks.

- **Play them on the PC.** Finding and repairing a story bug is much faster there, and the result counts for both systems.
- **Steps 1 to 3 do not depend on it**, so both can go on side by side.
- **Mystery 6 needs special attention on the Vita**, because of the typed answers.

## What players will need

- A Vita or PlayStation TV that can run homebrew
- `libshacccg.suprx`, unless step 6 makes it unnecessary
- The game files from their own copy. The package contains none.

## Risks

| Risk | Effect | Answer |
|---|---|---|
| The processor is slower than estimated | Menus or full rooms below 60 frames per second | Step 3 measures early. Reserves: menus at 30 Hz, second thread. A picture rate of 30 would still be playable. |
| vitaGL behaves differently in a detail | Wrong picture | Compare with the PC's pictures: the test steps can take the same ones |
| GCC rejects something that Zig's compiler accepts | Build errors | Expected to be small. Shows at once in step 2. |
| Testing without a console | Wrong conclusions about speed | The emulator Vita3K helps with the picture and the logic, not with speed. Its support for vitaGL is unclear. |
| Two builds drift apart | Bugs on one system only | One source tree, and `zig build check` for both |

## Decisions for you

1. **Do you have a Vita that runs homebrew?** Without one, the plan ends after step 1. The rest cannot be judged on an emulator.
2. **May the first version require `libshacccg.suprx`?** Recommended: yes. Removing the need can come later.
3. **Where should Solve Mode go?** Recommended: an entry in the evidence and pause screens, on all systems.
4. **Is PlayStation TV a goal?** Recommended: yes, as long as it needs no extra work beyond the button prompts.

## Sources

Read on 2026-12-22:

- [SDL 3 on the Vita](https://github.com/libsdl-org/SDL/blob/main/docs/README-vita.md), and SDL's Vita source files in `zig-pkg`
- [vitaGL](https://github.com/Rinnegatamante/vitaGL), description and header file
- [VitaSDK](https://vitasdk.org/), its [packages](https://github.com/vitasdk/packages), [build scripts](https://github.com/vitasdk/buildscripts) (GCC 15.2) and [C library](https://github.com/vitasdk/newlib)
- [Memory of the Vita](https://vita-rust.github.io/book/dev/mem.html), from the Rust community
- Other ports: [Engstrom](https://github.com/fthdgn-gh/Engstrom/blob/main/docs/port/vita.md) (SDL3 with vitaGL, with measurements of memory and draw calls), [SuperTux](https://github.com/SuperTux/supertux/pull/3908) (SDL3, slow file access), [drl-vita](https://github.com/xob0t/drl-vita) (vitaGL, SDL3 and Lua 5.1.5)
- [PVR_PSP2](https://gamebrew.org/wiki/PVR_PSP2_Vita)
