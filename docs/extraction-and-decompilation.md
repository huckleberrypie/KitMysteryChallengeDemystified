# Extraction and decompilation

The tool is `ds-decomp` from `https://github.com/AetiasHax/ds-decomp`.
This work used version 0.12.1.

The original ROM and the model samples were not changed.

## ROM extraction

The ROM is `AMERICANGRL2_CAME78_00.nds`.
It is the American Girl: Kit Mystery Challenge! cartridge, game code `CAME`,
maker code `78`. The image is decrypted and 16 MiB.

For the game files alone, `kit-extract` of the native client is enough, see
its [README](../README.md#game-files). For the decompilation,
`dsd rom extract` produced `extracted/`:

```text
extracted/arm9/arm9.bin        696,576 bytes
extracted/arm7/arm7.bin        159,160 bytes
extracted/arm9/itcm.bin          9,024 bytes
extracted/arm9/dtcm.bin             96 bytes
extracted/files/FileSystem.pak  10,212,052 bytes
extracted/banner.bin
extracted/header.yaml
extracted/config.yaml
```

The main code image is ARM9. The ARM7 image, ITCM, and DTCM are also
present in `extracted/`. The archive is `extracted/files/FileSystem.pak`.

## Project setup

`dsd init` created `decomp/arm9/`:

```text
decomp/arm9/config.yaml
decomp/arm9/symbols.txt       4,534 function symbols
decomp/arm9/relocs.txt
decomp/arm9/delinks.txt
decomp/arm9/itcm/
decomp/arm9/dtcm/
```

`dsd init` needs `--allow-unknown-function-calls` for this ROM. Without
it, `dsd init` stops at `0x0204035a` and `0x0203f834`.

`dsd delink` created relocatable ELF files in `build/delinks/`.

`dsd dis` created the full assembly listing:

```text
decomp/arm9/asm/_dsd_gap@main_7.s    238,960 lines
decomp/arm9/asm/_dsd_gap@itcm_1.s      2,538 lines
decomp/arm9/asm/_dsd_gap@dtcm_1.s         34 lines
```

## Building the hidden decompiler

The 0.12.1 release binary has no `decomp` command. The 0.12.1 source has a
hidden command:

```text
dsd decomp --config-path <config.yaml> <function_name>
```

The command prints this warning:

```text
Hilariously bad decompiler. Seriously do not use this
```

The source was built with the GNU Rust toolchain because the machine has
the Windows SDK libraries but no MSVC linker runtime libraries. The build
used `w64devkit` as the C linker. The command output comes from a local
`dsd.exe` build of the same 0.12.1 source.

## Decompiled output

`dsd decomp` writes one C file per function. The files are in
`decompiled/arm9/<function>.c`. `decompiled/main.c` and
`decompiled/Entry.c` are top-level entry points. 4,517 of the 4,534
symbols produced C output.

The output is raw decompiler output. It uses temporary register names
(`r0`, `r1`, `lhs`, `rhs`, stack slots) and keeps the original ARM
instruction in a comment. It is not clean C and does not compile as-is.
It is useful as a guide next to `decomp/arm9/asm/`.

17 functions produced no C output. 15 return `Error: NotSupported`:
`func_02011bc0`, `func_0201a9b8`, `func_0201b7fc`, `func_0201c638`,
`func_0201cca8`, `func_0201ddd4`, `func_020261f4`, `func_0202625c`,
`func_020262c4`, `func_02029490`, `func_02029928`, `func_02080fd4`,
`func_02085494`, `func_0208b1b4`, and `func_0208ba18`.
2 symbols return `ERROR: Symbol not found`: `func_0203f835_unk` and
`func_02062229_unk`. Their assembly is still in the disassembly listing.

The ARM9 binary also contains C++ RTTI names for the Webfoot engine. These
names are visible in the string table of `arm9.bin`, for example:

```text
N7Webfoot13RootSceneNodeE
N7Webfoot14GroupSceneNodeE
N7Webfoot15RenderSceneNodeE
N7Webfoot15CameraSceneNodeE
N7Webfoot16TextureSceneNodeE
N7Webfoot22AnimatedShapeSceneNodeE
```

These strings confirm that the game uses Webfoot scene nodes, materials,
cameras, controllers, and texture classes. They do not give the function
names, because the binary has no symbols for these methods.

## Commands used

```bash
dsd.exe rom extract \
  --rom AMERICANGRL2_CAME78_00.nds \
  --output-path extracted

dsd.exe init \
  --rom-config extracted/config.yaml \
  --output-path decomp \
  --build-path build \
  --allow-unknown-function-calls

dsd.exe delink --config-path decomp/arm9/config.yaml

dsd.exe dis \
  --config-path decomp/arm9/config.yaml \
  --asm-path decomp/arm9/asm

dsd.exe decomp \
  --config-path decomp/arm9/config.yaml \
  main > decompiled/main.c
```

## Related documents

- `docs/filesystem-pak.md`: archive layout, chunk headers, compression,
  CRC32 names, and unpacking results.
- `docs/model-format.md`: model header, node records, flags, meshes, and
  texture names.
