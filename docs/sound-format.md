# Music and sound formats

The game does not use Nintendo's sound formats: the ROM holds no `SDAT`, `SSEQ`, `SBNK` or `SWAR` data. Webfoot used its own two file types and its own player, which runs in the ARM9 program. Nothing of the sound hardware has to be emulated to play them.

| Files | Contents |
|---|---|
| `musics\00.music` to `12.music` | 13 songs, as patterns of notes like those of a tracker |
| `musics\00.sample` to `25.sample` | 26 instruments, shared by all songs |
| `sounds\00.sample` to `41.sample` | 42 sound effects |

Rates, loops, tempos and the order of the patterns are **not** in these files. They are in tables of the program, see [Tables in the program](#tables-in-the-program). The native client has them in [`ui/sounds.xml`](../ui/sounds.xml). Its player is [`src/sound.c`](../src/sound.c). Packages can bring songs in the same formats, and recordings, see [Songs of your own](modding-guide.md#songs-of-your-own).

## `.sample`

IMA ADPCM, one channel, as the sound hardware of the DS reads it.

| Offset | Size | Contents |
|---|---|---|
| 0 | 2 | First value, signed |
| 2 | 1 | First step index, 0 to 88 |
| 3 | 1 | 0 |
| 4 | rest | 4 bits for each sample, the lower half of each byte first |

- The number of samples is `(file size - 4) * 2`.
- Decoded values are limited to -32767 to 32767.
- All 68 files together have 1.7 MB as 16-bit samples: 0.8 MB of instruments and 0.9 MB of sounds.

## `.music`

The songs are close to Impulse Tracker modules, packed in another way. All numbers are little-endian.

| Offset | Size | Contents |
|---|---|---|
| 0 | 4 | Number of patterns, `n` |
| 4 | 4 × `n` | Position of each pattern in the file |

A pattern begins with one byte, the number of its rows. Each row is a list of entries that ends with a 0 byte.

The first byte of an entry has the channel in its lower half (1 to 10) and a code in its upper half. The code says which flags apply:

| Code | Flags |
|---|---|
| 0 | The next byte. It is remembered for this channel. |
| 1 | The remembered ones |
| 2 to 15 | Number `code - 2` of this list: `04 84 08 80 25 34 61 70 07 69 C0 40 0C 0F` |

| Flag | Meaning |
|---|---|
| `01`, `02`, `04` | A byte follows: note, instrument, volume (0 to 64) |
| `08` | Two bytes follow: effect and its value |
| `10`, `20`, `40`, `80` | Use the last note, instrument, volume, or effect of this channel again |

An effect works in a row only if flag `08` or `80` is set.

**Notes** are semitones. Note 60 plays a sample at its own rate, so the pitch factor is `2^((note - 60) / 12)`. Note 255 ends the note.

**Time** is counted in ticks of `2.5 / tempo` seconds. A row lasts `speed` ticks, 3 in all songs. A row is read on its first tick; slides and vibrato work on the others.

### Effects

The number of an effect is the position of its Impulse Tracker letter in the alphabet, and it means the same.

| Number | Letter | Effect | In the songs |
|---|---|---|---|
| 1 | A | Speed | yes |
| 2 | B | Go on at another place of the order | yes |
| 4 | D | Volume slide, also in single steps | yes |
| 5, 6 | E, F | Pitch down, pitch up. A step is 1/16 semitone per tick; `Fx` one step only, `Ex` a quarter of it. | yes |
| 7 | G | Slide to the note | yes |
| 8 | H | Vibrato | yes |
| 21 | U | A finer vibrato | no |
| 11, 12 | K, L | Volume slide together with vibrato or note slide. Not in the client. | no |
| 15 | O | Start inside the sample. The function in the original is empty, so it does nothing. | yes |
| 17 | Q | Play the note again every few ticks | yes |
| 20 | T | Tempo | no |
| 24 | X | Panning | yes |
| 27 | | Start the note some ticks later (`SDx` in Impulse Tracker) | yes |

The original has tables for pitch and vibrato. They hold powers of two and a sine: calculated values agree with every entry of the slides within 0.05 cents, with the notes within 1.5 cents (rounding in the original), and with the sine exactly. So the client calculates them.

### Volume and panning

- Loudness of a channel: `volume * m >> 5`, where `m` is the volume option (0 to 7) times 8, at most 63. The result is a linear factor out of 128.
- Ten channels play music and six play sounds. A sound starts in the first free channel. If all six are busy, it is not heard.
- Panning goes from 0 (left) to 127 (right). The songs use values around 64 to 72 for the centre.
- The original adds 64 to these values and lets the sum wrap around, so centred notes end up almost entirely on the left. That looks like a mistake. The client uses the positions as they are written.

## Tables in the program

Addresses in memory. The ARM9 program (`arm9.bin`) starts at `0x02000000`.

| Address | Contents |
|---|---|
| `0x0209634c` | 13 songs, 0x18 bytes each: pointers to the patterns, the order (bytes, ends with `FF`, then the song starts again), the list of its instruments, the instrument table and the flag list; then tempo, speed, number of instruments and file number as bytes |
| `0x020a507c` | 26 instruments, 0x14 bytes each |
| `0x020a5284` | 42 sounds, 0x14 bytes each |

An instrument or sound:

| Offset | Size | Contents |
|---|---|---|
| 0x00 | 4 | Pointer to the data, 0 while it is not loaded |
| 0x04 | 1 | Bit 0: it loops. Bit 2: ADPCM. |
| 0x05 | 1 | File number |
| 0x08 | 4 | First sample of the loop |
| 0x0C | 4 | End, always the length of the file |
| 0x10 | 2 | Samples per second at note 60 |

16 instruments have a loop, no sound has one.

## Commands of the scripts

| Command | Function | What it does |
|---|---|---|
| `MusicPlay(id)` | `0x0207394c` | Changes to a song at once, without a fade. Does nothing if it is being played already. |
| `MusicStop()` | `0x02073990` | Ends the music |
| `MusicVolumeSet(v)`, `SoundVolumeSet(v)` | `0x020739a8`, `0x02073ae0` | 0 to 7 |
| `SoundLoad(id)`, `SoundFree(id)` | `0x020739fc`, `0x020739c4` | Called for the sounds of an area when Kit enters and leaves it. `SoundFree` also stops the sound. |
| `SoundPlay(id)`, `SoundStop(id)` | `0x02073a48`, `0x02073ab4` | `SoundPlay` loads the sound if it is not there yet |

The names of the ids are in `Scripts\Musics-inc.lua` and `Scripts\Sounds-inc.lua`. `Scripts\Music.lua` says which song belongs to which area or screen.

**Ambient sounds** (`0x0207b120`, `0x0207b22c`). The scripts of eight outdoor areas fill the table `AmbientSounds` with birds, dogs and horns. The engine plays one of them at random, waits, and plays the next. The pause is a random time between `Area.AmbientIntervalMin` and `Area.AmbientIntervalMax`. All areas set 1.5 and 3 seconds, but the engine reads whole seconds, so the pauses are 1 to 3 seconds long. The client does the same.

All sounds stop when Kit leaves an area.

## Who plays which sound

26 of the 42 sounds can be heard in the original:

| Played by | Sounds | When |
|---|---|---|
| Scripts | `change_clothes`, `chicken_01` to `03`, `confront_success`, `dog_medl`, `dog_small`, `money`, `sfx_coin` | At the event |
| Ambience | `bird_01` to `05`, `city_bell`, `city_dog`, `city_dog_02`, `horn01`, `horn02` | See above |
| Engine, all menus (`0x02072064`) | `on_tap` | At every tap on the screen, wherever it is |
| Engine, typed answers (`0x02087e30`, `0x02087db4`) | `typewriter_key_space`, `typewriter_key01` to `03` | Space and delete have the first. For the others, the character code modulo 3 chooses one of the three. |
| Engine, chicken coop (`0x0208ba84`) | `sfx_eggbreak` | An egg breaks |
| Engine, areas (`0x02079c3c`) | `menu_back` | Start is pressed while a scene is running, so that the menu cannot open |
| `OptionsMenu.sdf` | `bird_01` | The volume of the sounds is changed. The movie asks for `Sounds.menu_switch`, which does not exist, and a missing number counts as 0. |

The client plays them on the same occasions. A click, Enter or A in a menu takes the place of the tap. Only `menu_back` is not used: the menu of the client also opens during scenes.

**Never played:** `bush_01` to `03`, `door_open`, `egg_drop`, `egg_pickup`, `evidence`, `evidence_add`, `evidence_open`, `evidence_take`, `evidence_turnpage`, `gift_unwrapped`, `menu_move`, `menu_select`, `pages_rustling` and `woman_crying`. The function `SoundMenuTap` in `Sounds.lua` would play `menu_select`, but nothing calls it.

## What the client does differently

| Difference | Why |
|---|---|
| Panning as written in the songs | See above |
| Samples are smoothed with a curve through four points, and volumes change within about 2 ms | The low rates of the samples cause hiss on good loudspeakers, and hard changes click. "Sound quality: Raw" in the options turns both off. |
| 0.7 of the original level, and a limiter | The channels of a song can add up to more than three times the full level at the highest volume. The original cuts that off. The client turns it down for a moment. |

## How it was checked

- All 140 patterns can be read to their exact last byte, and all 68 lengths in the program agree with the file sizes.
- 15 of the 16 clearly pitched instruments sound a C at note 60, within 0.2 semitones. So the rates are right.
- A second player was written in Python straight from the ARM code. All 13 songs of the client were recorded from beginning to end and compared with it, sample by sample. With "Raw" they agree with a correlation of at least 0.999. What is left comes from rounding in the last digits of the pitch.
- For the list of sounds, every call of the player in the whole program was looked up, and every movie and script was searched.
- All 13 songs were converted into Impulse Tracker modules and played by libopenmpt, the player of OpenMPT. The loudness in 24 frequency bands was compared with that of the client from moment to moment, for the first 16 seconds of each song: the similarity is 0.99 to 1.00. So the effects do what their Impulse Tracker letters say.
- Nobody has compared the client with the sound of the original yet. The gameplay videos in this project have no usable sound.
