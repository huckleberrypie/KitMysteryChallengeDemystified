# FileSystem.pak format

`FileSystem.pak` is the main archive in the ROM. It is a flat file table.
It has no directory tree. Each entry is identified by a CRC32 hash of its
path.

There are two unpackers: `kit-extract` of the native client ([README](../README.md#game-files)), which also reads the ROM directly, and `tools/unpack_filesystem_pak.py`.
The parser in this document was checked against all 2,029 entries. Every
entry decoded to its declared size.

## File header

The archive starts with one little-endian `u32` entry count.

```text
0x0000  u32 entry_count
0x0004  entry table, 16 bytes per entry
```

For `FileSystem.pak`, `entry_count = 2029`. The table ends at `0x7ed4`.

## Entry table

Each entry is 16 bytes, all fields little-endian:

```text
+0x00  u32 path_crc32
+0x04  u32 chunk_table_offset
+0x08  u32 uncompressed_size
+0x0c  u32 chunk_count
```

`chunk_table_offset` is an absolute file offset. It points to an array of
`chunk_count` absolute `u32` offsets.

```text
chunk_table[0 .. chunk_count-1]  u32 chunk_end
```

The first chunk starts after this array:

```text
first_chunk = chunk_table_offset + 4 * chunk_count
```

Each `chunk_end` is the offset just after that chunk. The next chunk starts
at the previous `chunk_end`.

Example for entry 0:

```text
entry 0:    crc=0xebce24c0
            chunk_table_offset=0x7ed4
            uncompressed_size=422
            chunk_count=1
chunk list: [0x7fd4]
chunk head: 0x7ed8
```

## Chunk header

Each chunk starts with an 8-byte header:

```text
+0x00  u32 compression      0 = stored, 1 = Webfoot LZSS
+0x04  u32 output_size
+0x08  payload
```

The payload ends at the matching `chunk_end`. The payload of a stored chunk
can be 1 to 3 bytes longer than `output_size`, because it is filled up to a
multiple of 4. These bytes do not belong to the file. The Python unpacker
keeps them, so 116 of its files are a little longer than the declared size.

The output of one chunk is at most 0x2000 bytes (8,192 bytes). A file with more than 8,192 bytes uses
several chunks.

Archive statistics:

```text
entries              2029
entries with >1 chunk  406
total chunks          5094
stored chunks          175
compressed chunks     4919
largest chunk output   8192 bytes
total unpacked size   28,518,470 bytes
archive size          10,212,052 bytes
```

## Path names

`path_crc32` is standard CRC32 of the path after ASCII lowercasing.
The known names use backslashes, for example:

```python
crc = zlib.crc32(b"scripts\\main.lua") & 0xFFFFFFFF
```

The hash list has to come from outside the archive. The game-specific
namelist is `tools/namelists/american_girl_kit_mystery_challenge.txt`.
It contains 2,029 paths, one for every entry. The first 1,931 are the known
named entries from the earlier extraction and the CRC matches in
`tools/unnamed_crc_paths.csv`. The last 98 were recovered later (see
"Recovered names" below).

The unpacker writes an entry without a known path as `XXXXXXXX.bin`, where
`XXXXXXXX` is the uppercase CRC32. Named entries are written under nested
folders that mirror their asset path (for example
`actors/walter/walter_clothes.dstex`). The manifest keeps the CRC32 and the
file name side by side.

### Table order

The entry table is sorted. Entries are ordered by folder depth, then by folder
name, then by file name, compared in upper case. So the order puts each unknown
entry between two known names. For example, entry 1943 has to sort between
`areas\sleepingporch\dresserleg.dstex` and `areas\sleepingporch\floor01.dstex`.
Its name is `fanlight.dstex`.

### Recovered names

The last 98 names were found on 2026-12-22. `tools/recovered_names.csv` lists
each one with its CRC, its size, a confidence level and the evidence. Every name
matches its CRC and sorts correctly. A random string can also match a CRC-32,
so the evidence column records what else supports each name. The case of the
letters cannot be recovered from the hash. The CSV uses the case from the game's
code where it has one, and otherwise the case of the neighbouring names.

| Entries | Names | Evidence |
|---|---|---|
| 39 | `menus\<menu>.tbf` | each follows the `menus\<menu>.sdf` of the same name; all are 256x192 16-bit screens |
| 26 | `musics\00.sample` to `musics\25.sample` | the music player sets the folder to `Musics\` and loads `"%02d.sample"` (`FUN_0206c00c`, `FUN_02071488`), see [sound-format.md](sound-format.md) |
| 6 | `Scripts\Scripts_Bedroom_Mys1.lua` to `Mys6.lua` | the area loader builds `Scripts\Scripts_<Area>_Mys<N>.lua`; `Music.lua` still lists an area `Bedroom` |
| 1 | `Scripts\Scripts_TestScript.lua` | a test stub (`DiffChick_OnTap`); rests on the CRC (probable) |
| 4 | `actors\doorman\TicketTaker_Clothes.dstex`, `TicketTaker_HeadHair.dstex`, `TicketTaker_stand.dss`, `TicketTaker_walk.dss` | `Actors\doorman.lua` uses `TicketTaker_stand.dss`; the model names its textures |
| 3 | `actors\willpicking\Will_picking.dss`, `Will_Clothes.dstex`, `Will_HeadHair.dstex` | `Actors\willpicking.lua` uses `Will_picking.dss` |
| 2 | `actors\chicken\chicken_peck.dss`, `actors\kitoveralls\kitoveralls_walkbackwards.dss` | extra animations that the actor scripts do not use |
| 1 | `ImagePackFiles\ImagesWifi.ipf` | DS wireless icons; image 0 in the pack is named `wireless_on.bmp` |
| 16 | textures in `areas\` | not used by any model; see below |

The 16 textures are pre-rendered views from one room into the next, plus one
window:

- `areas\hallway\`: `bedroom_charlies_entry01`, `bedroom_nurses_entry01`,
  `bedroom_stirling_entry01`, `sleepingporch_entry01`, `diningroom_entry02`,
  `diningroomrender`, `livingroom_projectors`
- `areas\livingroom\hallway_entry`
- `areas\sleepingporch\hallway_entry05b-01`
- `areas\sleepingporch\fanlight`
- `areas\diningroom\`: `livingroom-backdrop`, `livingroom-backdrop02`
- `areas\bedroom_charlies\` and `areas\bedroom_nurses\`, with the same two files
  in each: `hallway_entry07-01-resised` and `hallway_entry07-02-resised`
  (probable: "resised" is the artist's misspelling)

Two methods found most of these names:

- Guessing from the game data and testing each guess against its CRC.
- Meet-in-the-middle searches over words from the game, filtered by the sort
  order.

CRC-32 is affine, which gave two extra facts. The two bedroom pairs must have the
same file name in both folders, 26 characters long. In each pair, the two names
differ in one character only.

An earlier report saw five models among the unknown entries. These are
`chicken_peck`, `kitoveralls_walkbackwards`, `TicketTaker_stand`,
`TicketTaker_walk` and `Will_picking`.

### Corrected name

The sort order also fixed one name that was already in the list. Entry 649
(CRC `3CE6BA91`, 16,631 bytes) used to be named
`areas\hendrick_nomoretasks\overhang02.dstex`. That name matches the CRC, but
the entry sorts between `actors\ragman\ragman_walk.dss` and
`actors\roger\roger_headhair.dstex`. It is really
`actors\roger\roger_clothes.dstex`, which has the same CRC. Both names are in
the shared lists `tools/webfoot_common_names.txt` and
`tools/webfoot_extended_names.txt`. The game's own name list now uses the
Roger name.

## Compression

Compression type 1 is a Webfoot LZSS variant. It is not Nintendo LZ10 or
LZ11. The decoder reads a stream of 32-bit words, most significant bit
first. Tokens are split into literal bytes, short copies from a recent
distance, and longer distance/length matches. The bitstream also has
commands to change the literal width and to fill a block with raw bytes.

The full token logic is in [`src/pak.c`](../src/pak.c), function `wf_unpack`, and in
`tools/unpack_filesystem_pak.py`, function `decompress`. It is a bounds-checked port of the format implemented by
`irdkwia/webfoot-ds-pak` (`webfoot/compression.py`).

The decoder checks two things for every chunk:

1. It must not read past the compressed payload.
2. It must produce exactly `output_size` bytes.

The unpacker also checks that the sum of chunk outputs equals the entry's
`uncompressed_size`.

## Usage

```bash
python tools/unpack_filesystem_pak.py \
  extracted/files/FileSystem.pak \
  unpacked \
  -l tools/namelists/american_girl_kit_mystery_challenge.txt
python tools/gen_manifest.py unpacked
```

The output is `unpacked/`. The manifest is `unpacked/_manifest.csv`,
generated by `tools/gen_manifest.py` after extraction. It lists the entry
index, CRC32, file name (relative path, with backslashes), and size in
bytes.

## Archive contents found

The archive contains 274 Lua bytecode files (magic `\x1bLua`) and 174
Webfoot scene models. A scene model starts with `node_count`, version 1,
and a `Scene Root` record. The four files in `models/` are byte-identical
to four archive entries:

```text
models/TEST_683   = 458DBCCD  Actors\walter\walter_stand.dss
models/TEST_848   = 2D56049A  areas\bedroom_charlies\bedroom_charlies.dss
models/TEST_693   = 58FE8C3D  areas\attic\attic.dss
models/TEST_1661  = 1F74922F  areas\rogerstreet\rogerstreet.dss
```

See `docs/model-format.md` for the model layout.

## Repacking for modding

`tools/repack_filesystem_pak.py` rebuilds a `FileSystem.pak` from a
directory. It uses stored chunks (compression 0), so the output is larger
than the original but readable by the unpacker and the game.

```bash
python tools/repack_filesystem_pak.py modified_dir FileSystem.pak
```

## File classification

745 of 2,029 entries match the shared name list in
`tools/webfoot_common_names.txt`. The rest are identified by CRC32 only. `tools/classify_filesystem_pak.py` adds a best-effort
detected type column based on file content (model, lua, audio, etc.).
`tools/extract_texture_refs.py` lists every `.dstex` reference found in the
models.

Texture files (`.dstex`) are separate archive entries named by the CRC32 of
their lower-case asset path, e.g. `actors\\walter\\walter_clothes.dstex`
(`0319CC13`). With named extraction the file is written as
`actors/walter/walter_clothes.dstex`. See `docs/model-format.md` for the `.dstex` header, palette,
pixel formats, and material references.
