# Engine review

How the original game works, as far as a native version needs to know. It leaves out the model, texture and animation formats, which [model-format.md](model-format.md) covers.

Findings come from the ARM9 code, the original Lua bytecode, the SDF files, and the original code run in an emulator (Unicorn). Where something is a guess, the text says so. Addresses are in `arm9.bin`.

## Four findings that shape the port

1. **Run the original bytecode, not `decompiled_lua/`.** The decompiled files get compound conditions wrong. In `SetMinigameProperties`, a test of the form `if a and not b then … else …` has its branches in the wrong place. `BirthdayFeedSackTap`, `CheckForSixEggs` and Grace's tap handler in `Scripts_Attic_Mys1` show the same pattern. The files are good for reading, but the game breaks in small ways if it runs them.
2. **Area logic runs at 15 Hz.** It is updated on every fourth screen refresh. The melonDS recordings confirm it: the picture usually changes every four frames. Every speed constant is per 1/15 s. A host that applies them 30 or 60 times a second runs two to four times too fast, which probably explains `toofast.mp4`.
3. **The interface is thin.** Scripts open a screen with one call, `Flash_DoFlashUI("<name>.sdf")`, and read the result from `LuaVar`. The SDF files can be replaced one at a time without changing a script.
4. **The player collides through rays, not a box.** One ray goes down and three go forward. They meet the area and the people in it.

## Start and main loop

The engine creates `LuaVar` and `LuaVarShared`, runs `Save`, `SaveString`, `Commands`, `Sounds`, `Music`, `FileEnumeration` and `main`, then calls `OnStartup`. That ends in `MainLoop`, which never returns. It is a state machine on `LuaVar.StateNext`:

License → MainMenu → SlotMenu → LoadGame → TitleScreen_Mystery → MainGame, with side states for the map, evidence, clue book, trunk, questions, endings, credits and minigames.

A state opens its screen and waits. The screen sets `StateNext` (and `AreaNext`, `EntryNext` or other variables), then `ExitFlash = 1`. The 3D game is one of these screens: `MainGame.sdf`.

## Bytecode

Standard Lua 5.1 bytecode, except that numbers are 32-bit fixed point (4096 = 1.0). The native loader converts them to floating point when it loads a file. Everything else is stock Lua 5.1.5. All 274 files load.

## Blocking commands

`Dialog`, `Pause`, `MoveToNode3D` and others stop the script while the game keeps running. In the native client each callback is a coroutine and these commands yield.

| Rule | Detail |
|---|---|
| Cutscene queues | One queue per actor. The queues run in parallel. |
| `BatchBegin`, `BatchExecute` | Fill the queues, then run them together |
| Instant commands | `FaceNode3D`, `FaceActor3D`, `AnimLoop3D`, `AnimStart3D`, `TransformSetToNode3D` |
| `MoveToNode3D` | Takes `distance * 30 / speed + 1` ticks of 1/15 s |
| `AnimPlay3D` | Waits for the length of the clip |
| `Pause(ms)` | Lasts twice as long as it says: its counter assumes 30 ticks a second and gets 15 |
| `Random(n)` | Returns 1 to n |

## Life of an area

1. Run `Scripts_<Area>.lua`, which ends by running `Scripts_<Area>_Mys<N>.lua`.
2. `Area.PreLoad`, dialogs, player at the entry node, traps.
3. `Area.OnLoad`, fade in, `Area.PostLoad`, then the player has control.
4. On leaving: fade out, `Area.OnExit`, save the location.

**Taps.** A ray from the camera finds the nearest triangle, at most 10 units away. Only triangles that face the ray count. The node's name gives the callback, `Area["<node>_OnTap"]`. Nodes named `Item_…` are picked up, unless `<node>_AllowPickup` returns false.

**Traps.** Nodes named `Trap_<X>` with an entry in the `Traps` table. The test is whether the player's origin is inside the box `[-hx, hx] × [-hy, hy] × [0, 2hz]` of the node.

| Usage | Number shipped | Rule |
|---|---|---|
| `Once` | 119 | Fires, then disappears |
| `NonContinuous` | 52 | Fires on entering |
| `Continuous` | 1 | Fires on every tick |
| `Activate` | 1 | Needs the A button |
| `ActivateOnce` | 0 | Needs the A button, then disappears |

One trap fires per tick, the last one in the list first.

## Player controller (`0207c5a8`, `0207ccc4`)

Per 1/15 s tick:

- Speed: `v = 0.7 v + acceleration × facing`. For Kit that is 3.0 units a second walking and 6.0 running. She turns 150° a second.
- Speed turns with the heading, so she does not drift in curves.
- Ground: a ray down from 0.3 above the feet. She snaps to the ground if it is within this tick's fall, otherwise the fall continues. Surfaces steeper than 63° do not lift her.
- Walls: rays from three points, at x = −0.13, 0 and 0.13, with margins of 0.1, 0.21 and 0.1. On a hit she slides, once. If she would hit again, or faces the wall within 18°, she stops and the turn of that tick is undone.
- The rays go through the whole world, and that holds the people as well as the area: `0207b7d8` adds the model of each person to it. So people and animals block her. `0207c088` leaves only the shapes whose names begin with `?`, an upright box around the body, about 0.4 units wide and 0.3 deep for a grown-up. Kit's own models have none, so she does not meet herself. The model of the first clip counts, whatever is being played.

One side effect is part of the original: when she touches a wall, she sometimes cannot turn away from it.

`src/phys.c` reproduces this. In a test of 801 ticks it matches the ARM code at every tick to within 0.002 units, with the same heading and the same animation. That test had an area, but no people in it. At 30 Hz it uses rescaled constants and stays within 0.23 units of the original over 40 units of walking. The exception is walking into a steep wall: there the original alternates between sliding and stopping, and the 30 Hz version slides more evenly.

## Camera (`02082824`)

It follows 5 units behind the player and turns at most 0.05 turns per tick. A ray from the player pulls it in when something is in the way. Two more rays keep the view out of walls. The native version follows the decompiled code, but it has **not** been compared with a trace of the original.

This is the camera of the scripts' scenes and of the option Classic Controls. With the default controls, the player turns the camera; see the [README](../README.md#controls). L and R each switched a closer view on and off (`02079c3c`). The client has one closer view, on F and Y.

The rays meet only what stops the player or can be tapped. 79 % of the triangles in the areas are drawn but not solid, among them most ceilings and walls, so the camera of the original could pass through them. With its fixed height that hardly showed. In the client the player can raise the camera, so two things are added for the camera behind the player, with every kind of controls. It stays 0.15 units below a ceiling, and its near plane is at 0.05 units or closer; the areas set 0.036 to 0.285. Cameras placed by the scripts keep the values of the area.

## Interface screens

What each screen must do, taken from the ActionScript in the SDF files:

| Screen | Contract |
|---|---|
| SlotMenu | `SlotGame` = 1 to 3, then state `LoadGame`. Shows `Slot<n>Used` and `Slot<n>Progress`. |
| LoadGame | `Number_Mystery` = 1 to 6, then `TitleScreen_Mystery`. Mystery 1 is always open, 2 to 5 after mystery 1, mystery 6 after five solved cases. |
| ClueBook | `Scripts_ClueBook.lua` prints the to-do list with `DialogInstant` |
| EvidenceInventory | Items from `InventoryItemNames` with `LuaVar["Item_…"] > 0`, in four groups. In solve mode the player picks exactly three. `EvidenceCorrect` = 1 if all three are proof. |
| Question… | Data in the `Questions` table: 11 multiple choice, 4 typed |
| Trunk | Sets `LuaVar.PlayerActor`. `KitBirthday` can be chosen once `Flag_GotGreenDress` is set, `KitScooter` once `Flag_GotOrangeDress` is set: Aunt Millie sews them from the empty feed sacks. The orange dress of the flag is `KitScooter`, not `KitOrange`, which Kit has from the start. |
| Failure | `ErrorDisplay()` prints the message that `ErrorInit()` has chosen. For read and write errors, `ErrorPostFadeIn()` stops the DS for good. After a failed save at a door, `StateNext` is `FailedWrite` and must be changed, or `main.lua` shows the screen again. |
| Map | Shows a picture of the place, no travel. Tapping a spot in it shows a line of `Dialogs_Map.lua`. In the hallway, `Flag_UpstairsMap` and `Flag_DownstairsMap` decide which floor it is. |

## Oddities in the original scripts

- Mystery 5, sleeping porch: Charlie's tap handler reads `Item_TestSomeoneSneaking` instead of `LuaVar.Item_TestSomeoneSneaking`. Until the stranger has been chased away, the script stops with an error and Charlie's warning is never heard. With the right name alone, a second tap would play the talk about the chase too early and set `Flag_Mys5TalkedToCharlie2ndTime`. Both are fixed in `ui/patches.lua`.
- Mystery 2, dining room: Aunt Millie's tap handler tests `Flag_GotOrangeDress` where the six other places test `not Flag_GotOrangeDress`. In the original she does not take the orange feed sack there. Worse, once Kit has the orange dress, she says nothing at all. All four people in the house have to be asked about the necklace, so mystery 2 could not be finished if Kit got the dress before she had asked Aunt Millie. Fixed in `ui/patches.lua`.
- Mystery 1, Ruthie's street: a script adds actors at `TestSpawn01`, which does not exist.
- Piggy bank: `Flag_Bought700` is missing from `FlagNames` and `SaveGameVariables`. The $7.00 card was forgotten after loading, and it also showed as bought in another notebook opened in the same session. Fixed in `ui/patches.lua`.

## Corrections to the older documents

[gameplay-architecture-and-slice.md](gameplay-architecture-and-slice.md) is useful, but these points are wrong or outdated:

| Section | It says | In fact |
|---|---|---|
| 1.4, 7.5 | Using the cleaned Lua sources is the easy way | They contain wrong branches. The bytecode is just as easy to load. |
| 3.3, 7.5 | Collision response is not traced | Traced and tested, see above |
| 4.2 | Camera values are not documented | They are now in `src/area.c` |
| 5.1 | A `^` in a name may be a decompiler artifact | It is part of the node name. The engine leaves it out when it names the item. |
| 5.3 | The timing of trap usages is unknown | See the table above |
| 6.4, 7.1 | Menus are the hardest part and should be skipped | The contract per screen is small. All the main ones are replaced. |
| 2.3 | No blending is needed | True for the original. At 60 fps the change of clip is visible, so the native client blends for 0.16 s. |

[roadmap.md](roadmap.md) belongs to the older Vulkan host. For the native client, see [native-roadmap.md](native-roadmap.md).
