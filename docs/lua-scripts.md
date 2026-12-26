# Lua scripts

The archive contains 274 Lua 5.1 bytecode files. All have known archive
paths. The last 7 were recovered later: `Scripts\Scripts_Bedroom_Mys1.lua` to
`Scripts\Scripts_Bedroom_Mys6.lua` (scripts of an early "Bedroom" area) and
`Scripts\Scripts_TestScript.lua` (see `docs/filesystem-pak.md`).

## Source tree

`decompiled_lua/` holds clean Lua source for all 274 scripts:

- Named scripts keep their archive path, for example
  `decompiled_lua/Scripts/Commands.lua`,
  `decompiled_lua/Actors/auntmillie.lua`, and
  `decompiled_lua/Dialogs/English/Dialogs_generalstore.lua`.
- No script is unnamed, so `decompiled_lua/_unnamed/` is not created. The
  tool would put a script without a known name in
  `decompiled_lua/_unnamed/<CRC>.lua`.
- `decompiled_lua/_index.csv` maps each CRC to its archive path and source
  file.

`decompiled_lua_bin/` keeps the raw decompiler output, named
`<CRC>.bin.lua`. It is the input for the clean tree.

## Number format

The game uses 12-bit fixed-point numbers. The value `1.0` is the raw
integer `4096`.

The raw decompiler read each number constant as a 32-bit float. This made
small values into denormals such as `5.74E-42` and negative values into
`(0/0)`. For example, `auntmillie.lua` uses:

```text
raw 63    -> 0.015380859375   Actor.Rotate_Speed
raw 245   -> 0.059814453125   Actor.Walk_Acceleration
raw 491   -> 0.119873046875   Actor.Run_Acceleration
raw -245  -> -0.059814453125  Actor.Reverse_Acceleration
```

`wftools/build_lua_source_tree.py` reads the real integer constants from the
bytecode and writes the fixed decimal values in place. It fixed 1,507
number literals in total.

## Rebuild

```bash
python wftools/build_lua_source_tree.py
```

The tool reads `AGWebfoot_unpacked/_manifest.csv`, the Lua bytecode, and
`decompiled_lua_bin/`. It rebuilds `decompiled_lua/` and its index.

## Script layout

- `Scripts/Commands.lua` defines the main gameplay and UI command wrappers,
  such as `InventoryShow`, `MapShow`, `FlashShow`, `Dialog`, and
  `MinigameShow`.
- `Scripts/main.lua` is the entry script. It loads the other scripts with
  `dofile` and controls menu and game states.
- `Scripts/Save.lua` and `Scripts/SaveString.lua` hold save flags, save
  fields, and save string tables.
- `Actors/*.lua` hold actor data, animation file names, movement values,
  and actor callbacks.
- `Dialogs/English/*.lua` hold dialog text and dialog tables.
- `Scripts/Scripts_*.lua` hold the area and mystery logic.

The 7 scripts that used to be in `decompiled_lua/_unnamed/` are now named:

```text
FA8FA3F1  Scripts\Scripts_Bedroom_Mys1.lua
BD2FD921  Scripts\Scripts_Bedroom_Mys2.lua
804FF091  Scripts\Scripts_Bedroom_Mys3.lua
326F2C81  Scripts\Scripts_Bedroom_Mys4.lua
0F0F0531  Scripts\Scripts_Bedroom_Mys5.lua
48AF7FE1  Scripts\Scripts_Bedroom_Mys6.lua
18F809B2  Scripts\Scripts_TestScript.lua
```
