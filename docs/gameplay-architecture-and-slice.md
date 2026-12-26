# Gameplay architecture and Testroom slice analysis

## Scope and sources

This document analyses the decompiled game code and data. It does not contain reimplementation code.

Sources used:

- `AGWebfoot_decomp/decomp/ARM9_main.c` - main ARM9 pseudo-C decompilation.
- `AGWebfoot_decomp/extract/arm9/arm9.bin` - ARM9 binary, string table, RTTI names, and dispatch tables.
- `AMERICANGRL2_CAME78_00.nds_c/` - 3,551 small Ghidra C files named by address. They contain no string names and are less useful than `ARM9_main.c` unless matched to addresses.
- `decompiled_lua/` - cleaned Lua source with fixed-point literals converted to decimal numbers.
- `AGWebfoot_unpacked/` - unpacked areas, actors, scripts, dialogs, menus, and textures.
- `docs/model-format.md`, `wftools/model_list.csv`, and `wftools/view_webfoot.py` - model format and parser notes.

The ARM9 pseudo-C uses indirect dispatch tables. Function names below are raw addresses unless a descriptive name comes from a string or RTTI record. Conclusions marked "confirmed" come from code or data inspected in this workspace. Items marked "not fully traced" need more work before implementation.

## 1. Engine and Lua bridge

### 1.1 Lua runtime and startup

The engine embeds a Lua 5.1 derivative. RTTI and string data contain `DSLua 5.1` (`0x0209b294`), `LuaExecute` (`0x0209f888`), `LuaVar`, and `LuaVarShared`.

The main startup function (`main`, `0x02000bd8`) sets up Lua and executes these files in order:

1. `Scripts\Save.lua`
2. `Scripts\SaveString.lua`
3. `Scripts\Commands.lua`
4. `Scripts\Sounds.lua`
5. `Scripts\Music.lua`
6. `Scripts\FileEnumeration.lua`
7. `Scripts\main.lua`

`func_0203b404` references `DSLua 5.1` and performs state setup and registration.

The game uses Lua as the main gameplay state machine, not as optional mod support. `Scripts/main.lua` runs a loop on `LuaVar.StateNext`. It loads fonts, errors, area data, music, sounds, and balance tables. It then handles states such as `License`, `MainMenu`, `Flash`, `SlotMenu`, `LoadGame`, `TitleScreen_Mystery`, `MysteryEnding`, and `MainGame`.

### 1.2 Command interface

`func_02072ebc` registers 102 Lua commands. Each command uses a small generated wrapper such as `__vssmethodproxy` or `__vsnnnnmethodproxy`. The wrapper encodes the argument and return types.

The command set covers:

- UI and menus: `Flash_DoFlashUI`, button show/hide commands, `SolveMode_OnTap`.
- Timing and utility: `GetTick`, `GetTime`, `GetFrameCounter`, `Random`, `RandomSeedSet`, `RandomSeed1Get`, `RandomSeed2Get`, `Pause`, `Halt`, `DebugMenu`.
- Audio: `MusicPlay`, `MusicStop`, `MusicVolumeSet`, `SoundLoad`, `SoundPlay`, `SoundStop`, `SoundVolumeSet`.
- Areas: `AreaGo3D`, `AreaClose3D`, `AreaPause3D`, `AreaUnpause3D`, `AreaReload3D`.
- Actors and animation: `ActorAdd3D`, `ActorAddNamed3D`, `ActorRemove3D`, `MoveToNode3D`, `MoveToPoint3D`, `AnimStart3D`, `AnimLoop3D`, `AnimPlay3D`, `FaceActor3D`, `FaceNode3D`, `ActorIsWithinNode3D`, `ActorSetUpdateDistance3D`, `ActorFleeActor3D`, `ActorStop3D`, `ActorPause3D`.
- Scene nodes: `NodeDelete3D`, `NodeRemove3D`, `NodeRestore3D`, `TransformSetToNode3D`, `TransformSetToActor3D`.
- Camera: `CameraFollowActor3D`, `CameraAttachToNode3D`.
- Dialog and text: `DialogAppend`, `DialogInstantAppend`, `DialogClear`, `DialogFinish`, `DialogLoad`, `DialogIsTyping`, `DialogWindowSet`, font commands.
- Save and progress: `SlotReady`, `SlotSave`, `SlotLoad`, `SlotErase`, `ItemGiveBinding`.
- WiFi and minigame commands, which are outside the Testroom slice.

The wrapper signatures give the Lua-to-engine calling convention. Examples:

- `AreaGo3D`: two strings (area name, entry name).
- `ActorAddNamed3D`: three strings (actor type, actor instance name, spawn node).
- `MoveToNode3D`: two strings and one number (actor, node, speed/parameter).
- `CameraFollowActor3D` and `CameraAttachToNode3D`: one string.
- `Pause`: one integer in milliseconds.
- `SlotSave` and `SlotLoad`: one string and one integer.

### 1.3 LuaVar, LuaVarShared, and save data

`LuaVar` is the global gameplay state table. `LuaVarShared` is used for parent/child shared variables and WiFi sync. Functions `func_02025d8c` and `func_020268dc` reference `LuaVarShared.Parent*`, `Child*`, `Parent%d`, and `Parent%dSignal`.

Scripts read and write LuaVar fields directly. Examples in Testroom and Testroom2:

- Flags: `Flag_PlayShellGame`, `Flag_GetTestResults`, `Flag_TalkToRightChickFirst`, `Flag_ExitFlash`.
- Counters and choices: `Number_BeadTotal`, `Number_ShellNumber`, `Number_Answer`, `Item_RabbitFood`, `Item_Ball`, `Item_Bead1`..`3`.
- Flow state: `StateNext`, `AreaNext`, `EntryNext`, `AreaCurrent`, `EntryCurrent`, `PlayerActor`, `ExitFlash`.

`SaveString.lua` lists the saved fields. The list includes all item, counter, flag, and area state variables.

Save slots use a `GSID` header and a fixed-size slot record. `func_020846f0` serializes LuaVar fields. It handles booleans, numbers, and strings, and reports "Tried to save a variable with an unsupported type" or "Tried to save too much data to fit in one slot". `func_02084a48` loads the fields again. Data is stored in chunks of `0x400` bytes.

The engine also evaluates small Lua statements from C. For example, area loading executes `LocationSave("...", "...")` and `AreaInit("...")`; flash setup executes `LuaVar.ExitFlash = 0` and `LuaVar.ExitFlash = 1`.

### 1.4 Fixed-point numbers

Original Lua bytecode stores numeric constants as 32-bit fixed-point values with scale 4096 (`4096 = 1.0`). The cleaned `decompiled_lua/` tree already converts these constants to decimal numbers. `docs/lua-scripts.md` records this conversion.

This matters for a reimplementation. A stock Lua 5.1 runtime uses floating-point numbers. If the reimplementation runs the cleaned Lua sources, normal numbers work. If it loads original bytecode, the host must reproduce the fixed-point number format and arithmetic conventions.

## 2. Actor, model, and animation model

### 2.1 Per-state model swapping is confirmed

The game does not play all player animations from one multi-clip character model. It loads a separate `.dss` model for each named animation state and swaps the active model at runtime.

`Actors/kit.lua` defines:

- `Actor_Anim_Names`: `Stand`, `Walk`, `Run`, `Turn`, `Reverse`, `Sit`, `Skip`.
- `Actor_Anim` mappings:
  - `Stand_File = "Kit_stand.dss"`
  - `Walk_File = "Kit_walk.dss"`
  - `Run_File = "Kit_run.dss"`
  - `Turn_File = "Kit_turn.dss"`
  - `Reverse_File = "Kit_walkbackwards.dss"`
  - `Sit_File = "Kit_sit.dss"`
  - `Skip_File = "Kit_skip.dss"`

`Actors/chicken.lua` uses the same pattern:

- `Stand_File = "Chicken_idle.dss"`
- `Walk_File = "Chicken_Run.dss"`

The asset folders match these tables. `AGWebfoot_unpacked/Actors/kit/` contains `kit_stand.dss`, `kit_walk.dss`, `kit_run.dss`, `kit_turn.dss`, `kit_walkbackwards.dss`, `kit_sit.dss`, and `kit_skip.dss`. `AGWebfoot_unpacked/Actors/chicken/` contains `chicken_idle.dss` and `chicken_run.dss`. The unpacked manifest lists these files with separate CRCs.

### 2.2 Actor loading and animation selection

`func_0207b7d8` loads actor configuration:

1. It reads `Actor_Anim_Names` from the actor Lua table.
2. It builds `%s_%s` keys and reads `Actor_Anim["<name>_File"]`.
3. It resolves files under `Actors\<actor folder>\`.
4. It loads each `.dss` model as a separate animation entry.
5. It stores a list of entries with per-entry durations or timing metadata.

The engine error string is `The actor file "%s" could not be found.` under `Actor Load Error`.

`func_0207b6d0` sets up the actor object and calls `func_0207b7d8`. Actor objects in area load are created through `func_0207d6c0` on the actor container at `data_020964fc + 0x34`. `func_0207d858` finds an actor by name from that container, and `func_0207d884` finds an actor by index.

`ActorAddNamed3D` (`func_02073f78`) creates a named actor at a scene node. `ActorAdd3D` (`func_02073e88`) does the same without a persistent name. The actor name is the key used by `MoveToNode3D`, `FaceNode3D`, `FaceActor3D`, and `ActorRemove3D`.

For the player, area loading reads `LuaVar.PlayerActor` (normally `Kit`), uses the fixed instance name `Player`, and creates the actor at the area entry node. Testroom2's script then refers to `"Player"` in `CameraFollowActor3D`, `FaceNode3D`, and `WalkAroundTestroom2`.

### 2.3 Implication for a reimplementation

The player and chickens can be implemented as model-switching actors:

- Each actor state selects one `.dss` model from `Actor_Anim`.
- Scripted animation commands select state names such as `"Walk"`, `"Stand"`, `"Run"`, or `"Turn"`.
- Movement code selects `Walk`, `Run`, `Reverse`, and `Turn` states from player input.
- No skeletal clip blending is required for the Kit and Chicken slice actors.

The `.dss` models are still proprietary scene/model files. `docs/model-format.md` and `wftools/view_webfoot.py` show that the project already parses their node trees, geometry, materials, textures, and collision/helper nodes. The parser and renderer need to be checked against Kit's skeletal models before they can be treated as production-ready.

## 3. Player movement and physics

### 3.1 Input and tank-style movement

The player uses tank-style controls. The implementation is visible through the `TankPlayerActorPhysicsDelegate` RTTI record and its dispatch table at `0x020a6c88`.

The relevant methods are:

- `func_0207d928`: reads the current key state and produces forward/walk or run acceleration.
- `func_0207d9ec`: reads the current key state and produces turn speed.
- `func_0207d9e4`: returns zero for another control axis.
- `func_0207da84`: empty hook.

The control bit masks used by these methods are:

| Input | Effect |
|---|---|
| D-pad Up (`0x40`) | Walk forward with `Walk_Acceleration` |
| D-pad Up + X (`0x400`) | Run forward with `Run_Acceleration` |
| D-pad Down (`0x80`) | Reverse with `Reverse_Acceleration` |
| D-pad Left/Right (`0x20` / `0x10`) | Rotate using `Rotate_Speed` with opposite signs |
| No movement input | Target acceleration becomes zero; slowdown applies |

The same methods gate movement when gameplay is paused or when the actor is inactive. The condition checks actor state fields and the game pause/input state before reading keys.

This confirms a simple vehicle-style model:

- Up/Down change forward speed.
- Left/Right change facing direction.
- X selects the run acceleration.
- No jump, strafe, or free 3D movement is used for the player.

### 3.2 Movement constants

`func_0207b7d8` reads these Lua values from the actor table and falls back to defaults when absent:

| Lua key | Default raw value | Decimal value | Kit override |
|---|---:|---:|---:|
| `Actor.Rotate_Speed` | `0x3f` (63) | 0.015380859375 | 0.02783203125 |
| `Actor.Walk_Acceleration` | `0xf5` (245) | 0.059814453125 | 0.059814453125 |
| `Actor.Run_Acceleration` | `0x1eb` (491) | 0.119873046875 | 0.119873046875 |
| `Actor.Reverse_Acceleration` | `-0xf4` (-244) | -0.0595703125 | -0.059814453125 |
| `Actor.Slowdown` | `0xb33` (2867) | 0.699951171875 | not set in `kit.lua`, so default applies |

The values are fixed-point units where 4096 equals 1.0. Kit's `Rotate_Speed` is higher than the default. Its walk, run, and reverse accelerations match the defaults closely. `Actors/chicken.lua` overrides the defaults with different values, so each actor type can use its own movement feel.

### 3.3 Physics controller

RTTI records name `IActorPhysicsDelegate`, `ActorController_Physics`, and `TankPlayerActorPhysicsDelegate`. `ActorController_Physics` is the actor controller that combines the physics delegate, actor transform, animation state, and collision queries.

The player actor has a physics controller backed by the tank delegate. Non-player actors can use other controllers, including `ActorController_FleeActor`, which supports the scripted `ActorFleeActor3D` command.

Movement is constrained by scene collision geometry. Testroom2's model contains explicit collision nodes `Collision01` through `Collision05`. Testroom's model has room, ground, and furniture geometry. Testroom2's script also uses `ActorIsWithinNode3D` to test proximity to trigger volumes. The exact collision response (slide, stop, or floor snapping) is not fully traced in the pseudo-C and should be measured before implementation.

### 3.4 Scripted movement

Lua commands can move actors along nodes:

- `MoveToNode3D(actor, node, speed)` moves an actor toward a scene node.
- `MoveToPoint3D` moves an actor toward a point.
- `FaceNode3D` and `FaceActor3D` set facing.
- `AnimLoop3D` and `AnimPlay3D` select the state model.
- `Pause(ms)` suspends script execution for the given time.
- `WaitForPlayer` waits for player input or arrival.

`WalkToNode3D` is not a C command. It is a Lua helper in `Commands.lua`. It calls `FaceNode3D`, `AnimLoop3D("Walk")`, `MoveToNode3D`, and then `AnimLoop3D("Stand")`.

`WalkAroundTestroom2` is also a Lua helper. It walks a named actor through `Waypoint_Corner1` to `Waypoint_Corner4` and back to `Waypoint_Corner1`, then returns to `Stand`. Testroom2 uses it in the `Walk` trap callback.

The scripted movement commands use the same actor system and the same per-state model swapping as player input. A reimplementation must support blocking script commands or coroutines so sequences such as `Pause`, `MoveToNode3D`, and `FaceNode3D` execute in order.

## 4. Camera

### 4.1 Camera classes and dispatch

RTTI names in the ARM9 binary identify these camera classes:

- `CameraSceneNode`, `ICameraSceneNode`
- `ICameraController`, `ICameraController2D`
- `EmptyCameraController`
- `CameraController_Stationary`
- `CameraController_AttachToSceneNode`
- `CameraController_HybridOrbitActor`
- `CameraManager2D`, `CameraManager2DA`, `CameraManager2DB`

The area scene has a `Camera_Default` node. `func_02078b64` looks up `Camera_Default` when it loads an area. If the area does not contain one, it falls back to `Cameras\ActorRender.DSS`, handled by `func_0208adf4`. Both testroom and testroom2 contain `Camera_Default`.

### 4.2 Follow and attach commands

`CameraFollowActor3D(actor)` dispatches to `func_0207a5f4`:

1. It finds the actor by name with `func_0207d858`.
2. It allocates a camera controller object.
3. It constructs `CameraController_HybridOrbitActor`.
4. It adds the controller to the camera manager at `data_020964fc`.

The controller's vtable includes `func_02082824`, a large per-frame update function. It computes camera position and orientation from the followed actor and orbit parameters. The controller has setup state for angles, distance, and target offset. The exact orbit clamp values are not documented here because the 4,464-byte update function still needs a focused trace. The key fact is confirmed: the normal gameplay camera is an orbit-follow controller attached to the actor named `"Player"`.

`CameraAttachToNode3D(node)` dispatches to `func_0207a664`:

1. It looks up the scene node in the active scene.
2. It reads the node's world transform matrix.
3. It copies that matrix into the camera controller state.
4. It builds a controller with `CameraController_AttachToSceneNode` behaviour.

This is a fixed camera at the node transform. It does not follow an actor.

Camera errors use the strings around `0x020a6570` and `0x020a65c0`. Examples include failed actor lookup for follow and failed node lookup for attach.

### 4.3 Scene camera nodes in Testroom and Testroom2

Testroom contains:

- `Camera_Default`

Testroom2 contains:

- `Camera_Default`
- `Camera_Confrontation`
- `Camera_ChickenCloseup`
- `Camera_KitCloseUp`

Testroom2 uses `Camera_Confrontation` during `LeftChick_OnTap`, then returns to `CameraFollowActor3D("Player")` at the end of the cutscene.

### 4.4 Camera rendering details

`func_0208adf4` loads `Cameras\ActorRender.DSS` and `Camera_Default`.

`func_0208b01c` reads `LuaVar.ActorRenderRotation`, `ActorRenderPosX`, `ActorRenderPosY`, and `ActorRenderPosZ` and applies the transform to the actor render camera or node. These variables control an actor-render pass, separate from the gameplay camera used by area scenes.

### 4.5 Input and camera raycasting

The tap interaction path (`func_0207a1b4`) takes the touchscreen point, unprojects it through the active camera, casts a ray into the scene, and tests scene nodes. It selects the nearest eligible object. This means the camera's projection and inverse projection must work correctly for clickable boxes to resolve properly.

## 5. Interactions, pickups, and traps

### 5.1 Tap/click dispatch

Tap handling is implemented in `func_0207a1b4` (0x0207a1b4 to 0x0207a5f4). It:

1. Checks that area interaction is active and that gameplay is not paused or covered by UI.
2. Converts the touch position into a camera ray.
3. Tests active scene nodes or geometry for intersections.
4. Selects the nearest hit node.
5. Checks for `_AllowPickup` on the hit node.
6. Builds the callback name `<node>_OnTap`.
7. Calls `Area.<node>_OnTap()` through the Lua bridge.

The string table confirms `_OnTap` at `0x020a6558`, `_AllowPickup` at `0x020a6644`, and the `Area` table name.

`func_0207a780` handles the `_AllowPickup` gate. If `Area.<node>_AllowPickup` exists, it calls the Lua function. If the function returns false, the pickup or tap is rejected. If no callback exists, pickup is allowed.

The tap callback call is performed by `func_0207afa4`. After the callback returns, the engine checks and clears or restores the flash/input pause state as needed.

Testroom and Testroom2 define tap callbacks on named model nodes:

- Testroom: `MomWarp_OnTap`, `DadWarp_OnTap`, `RandallWarp_OnTap`, `Book_OnTap`, `LavaLamp_OnTap`, `Box02_OnTap`, `lampshade_OnTap`, `lampbottom_OnTap`, `Item_Ball_OnTap`.
- Testroom2: `LeftChick_OnTap`, `RightChick_OnTap`, `ItemChick_OnTap`, `TestChick_OnTap`, `DebugChick_OnTap`, `Box01_OnTap`, `Box02_OnTap`, `Box03_OnTap`, `Item_Bead1_OnTap`..`3`, `Item_Bead2_AllowPickup`, and `Item_Bead3_AllowPickup`.

Some decompiled keys show a leading `^` (for example `"^Item_Bead1_OnTap"`). Treat this as a decompiler string-escaping artifact or special-name marker to verify against the raw bytecode before implementing key matching.

### 5.2 Clickable boxes in area models

Area `.dss` models contain named nodes that serve as clickable regions or trigger volumes. Examples:

- Testroom: `Box02`, `Book`, `LavaLamp`, `Item_Ball`, `Item_RabbitFood~1`, `Item_RabbitFood~2`, `Trap_Corner1`, `Trap_Corner2`, `MomWarp`, `DadWarp`, `RandallWarp`, `lampbottom`.
- Testroom2: `Box01`, `Box02`, `Box03`, `Item_Bead1`..`3`, `Trap_TestTrap`, `Trap_Walk`, `Teleport`, `Spawn_Chicken`..`5`, `Camera_Confrontation`, `Waypoint_*`, `Collision01`..`05`.

The names link model nodes to Lua callback keys and trap table entries. A node with no matching Lua callback remains visible but has no gameplay action.

### 5.3 Traps and trigger volumes

Traps are defined in the Lua `Traps` table. Testroom and Testroom2 both define entries.

Each trap has these fields:

- `<Name>_Type = "Code"`: a code trap.
- `<Name>_Mode = "Touch"`: trigger mode.
- `<Name>_Usage`: `Activate`, `ActivateOnce`, `Once`, `Continuous`, or `NonContinuous`.
- `<Name>_Appear`: true, false, or an expression.
- `<Name>_OnUse`: Lua callback.

`func_0207ab54` loads the trap table for an area. It reads `Traps`, `<Name>_Type`, `<Name>_Mode`, `<Name>_Usage`, and `<Name>_Appear`. It creates a code trap object for each active entry. `func_0207dfd0` initializes the trap with the node transform and the `_OnUse` callback. `func_0207e114` and related helpers check the `Traps` table and trigger mode.

The mode and usage strings in the binary are:

- `Continuous`
- `NonContinuous`
- `Once`
- `Activate`
- `ActivateOnce`
- `Code`

How each usage is timed depends on the trap update loop. The code allocates objects for the `Continuous`, `NonContinuous`, `Once`, `Activate`, and `ActivateOnce` branches. `Activate` creates a callback object for activation; `NonContinuous` uses a shared or persistent trigger object; `Once` stores a once-only state; `ActivateOnce` combines both ideas.

Testroom traps:

- `Corner1`: `Type="Code"`, `Mode="Touch"`, `Usage="Activate"`, `Appear=true`. `OnUse` prints "It's a trap!".
- `Corner2`: `Type="Code"`, `Mode="Touch"`, `Usage="NonContinuous"`, `Appear=(LuaVar.Item_Ball < 1)`. `OnUse` prints "It's a trap too!".

Testroom2 traps:

- `TestTrap`: `Type="Code"`, `Mode="Touch"`, `Usage="Once"`, `Appear=true`. `OnUse` shows `Dialogs.Kit_TrapTalk_01` and calls `AreaGo3D("BackYard", "Entry03")`.
- `Walk`: `Type="Code"`, `Mode="Touch"`, `Usage="Continuous"`, `Appear=true`. `OnUse` shows `Dialogs.Kit_Walktrap_01` and calls `WalkAroundTestroom2("Player", 3)`.

Trap volumes are distinct from tap targets. Tap callbacks respond to a ray hit on a node. Traps respond to the player actor entering a bounding volume.

### 5.4 Testroom2 interaction model

Testroom2 is the richer gameplay test area:

- `OnLoad` adds five chickens at `Spawn_Chicken`..`Spawn_Chicken5`.
- `PostLoad` shows the welcome dialog.
- `RightChick_OnTap` turns both chickens toward each other and sets `LuaVar.Flag_TalkToRightChickFirst`.
- `LeftChick_OnTap` runs a multi-step cutscene: attach `Camera_Confrontation`, move `LeftChick` through waypoints, pause, remove it, then return to `CameraFollowActor3D("Player")`.
- `ItemChick_OnTap` checks `LuaVar.Number_BeadTotal` and chooses a dialog.
- `TestChick_OnTap` implements a shell game with `Random(3)`, `Flag_PlayShellGame`, `Number_Answer`, and `Number_ShellNumber`.
- `Box01_OnTap`, `Box02_OnTap`, and `Box03_OnTap` set `Number_ShellNumber` to 1, 2, or 3.
- `Item_Bead1`..`3` callbacks increment `Number_BeadTotal` in order. `Item_Bead2_AllowPickup` and `Item_Bead3_AllowPickup` gate collection by checking earlier beads and show `ItemChick_Incorrect` when unavailable.
- `DebugChick_OnTap` calls `DebugMessageTitled`.

This area exercises most of the gameplay bridge in one room.

## 6. Menus and SDF/Flash UI

### 6.1 What `.sdf` files are

`AGWebfoot_unpacked/menus/` contains 39 `.sdf` files. They are not standard SWF files. They start with ASCII magic `FDS\x06`, while standard uncompressed SWF starts with `FWS\x06`. The 4th byte is SWF version 6.

The body uses SWF-style tag records. Several payloads are zlib-compressed (`78 9c`), and strings from the SWF tags are visible. The files are loaded by the engine's embedded gameswf fork.

The game path is `Menus\<name>.sdf`. `func_02071b08` loads the file and shows the error "The Flash file \"%s\" could not be found." under "Flash File Load Error" if the file is missing.

### 6.2 Lua/Flash integration

The SDF files contain ActionScript-like movie logic and custom Lua bridge actions. Strings in `Intro.sdf` and `MainMenu.sdf` include:

- `LuaExecute`
- `FadeOut(300, 1)`
- `FadeIn(300, 1)`
- `SkipCrap`
- `EndNow`
- `LuaVar`
- `StateNext`
- `MainMenu`
- `LuaVar_StateNext`
- `LuaVar_ExitFlash`
- `StartSel`, `mainMenuSel`, `selector`, `OptionsSel`

`LuaExecute` is the hook that runs Lua code from a movie. `LuaVar_StateNext` and `LuaVar_ExitFlash` are property bindings used by the movie to set gameplay state and close the current Flash UI.

`func_02071b08` sets up the Flash UI state and writes `LuaVar.ExitFlash = 0`. `func_02072064` processes input and checks `LuaVar.ExitFlash`. When `ExitFlash` becomes true, it starts the close/transition flow. During update, it maps key states into gameswf key events and passes touch/pointer input into the movie.

The engine's Flash state name is `State_FlashUI`, and the string table contains gameswf diagnostics such as `gameswf::movie_def_impl::read() -- file does not start with a SWF header!` and `LuaExecute`.

### 6.3 Menu flow in the game

`Scripts/main.lua` drives menus through `Flash_DoFlashUI`:

- Startup `License` state loads `Intro.sdf`.
- `MainMenu` loads `MainMenu.sdf`.
- `SlotMenu` loads `SlotMenu.sdf`.
- `LoadGame` loads `LoadGame.sdf`.
- Mysteries load `TitleScreen_Mystery<n>.sdf`.
- Inventory, map, objectives, clue book, evidence, solve mode, and other screens use their own `.sdf` files.

`FileEnumeration.lua` lists the expected Flash screens: `AccomplishmentScreen`, `ChickenCoop`, `ClueBook`, `Credits`, `EvidenceInventory`, `Failure`, `Intro`, `LoadGame`, `MainGame`, `MainMenu`, `Map`, `MysteryEnding1`..`6`, `OptionsMenu`, `QuestionKeyboard`, `QuestionMultipleChoice`, `ScoreSheet`, `SlotMenu`, `SpendMoney`, `TitleScreen_Mystery1`..`6`, and `Trunk`.

### 6.4 Reimplementation impact

The SDF menu system is the hardest subsystem to reuse directly:

- The files use a modified SWF header and embedded gameswf behaviour.
- The movie scripts expect the custom `LuaExecute` and `LuaVar_*` bindings.
- The engine depends on the gameswf fork for input, animation, and event dispatch.
- Menu exit drives the main Lua state machine.

For a Testroom vertical slice, the menus are not required to prove gameplay. A reimplementation can start directly in `Testroom` or `Testroom2` with a minimal host bootstrap and a simple dialog/text overlay. If the slice later needs the real menus, the practical options are:

1. Convert or wrap the SDF files for a gameswf-compatible runtime and add the Lua hooks.
2. Recreate only the small set of menus needed by the slice in the host UI.
3. Keep the original Lua gameplay scripts and replace the menu state transitions with host callbacks.

## 7. Testroom and Testroom2 vertical-slice feasibility

### 7.1 Conclusion

A playable reimplementation using Testroom and/or Testroom2 as a vertical slice is feasible. The core gameplay loop is a good fit for a small 3D runtime with Lua script execution because:

- The player has simple tank movement with four movement states plus stand/sit/skip.
- Animations are separate models, not skeletal clips that need blending.
- Interaction rules are in Lua `Area` callbacks and `Traps` tables.
- Dialogue, flags, counters, and flow are Lua-driven.
- The area models, actor models, textures, scripts, and dialogs are already unpacked.
- Both areas contain the camera nodes, spawn nodes, waypoints, boxes, and traps needed for the test cases.

The main costs are not gameplay logic. They are asset parsing, raycasting/collision, scripted command scheduling, and the optional SDF menu subsystem.

### 7.2 Recommended slice order

Use both areas, starting with Testroom and then adding Testroom2:

1. **Testroom first**
   - Proves tank movement and camera follow.
   - Proves per-state model swapping for Kit.
   - Proves click raycasts against named nodes.
   - Proves simple Lua callbacks (`Book_OnTap`, `LavaLamp_OnTap`, `Box02_OnTap`, `Item_Ball_OnTap`).
   - Proves `WalkToNode3D` via `lampbottom_OnTap`.
   - Proves node removal from `Item_RabbitFood` state.
   - Proves two trap modes (`Activate` and `NonContinuous`) with `Appear` conditions.

2. **Testroom2 second**
   - Adds five spawned Chicken actors with model swapping.
   - Adds `CameraAttachToNode3D` and the `LeftChick_OnTap` cutscene.
   - Adds blocked pickup callbacks with `_AllowPickup`.
   - Adds flag and counter state across taps.
   - Adds `Random` and the shell game.
   - Adds `Once` and `Continuous` traps.
   - Adds `WalkAroundTestroom2` waypoint movement.

Testroom2 depends on `BackYard` only through `TestTrap_OnUse`, which calls `AreaGo3D("BackYard", "Entry03")`. For the slice, either include enough of `BackYard` to handle the transition or treat that transition as a stop/exit boundary. Testroom's warp callbacks (`MomWarp`, `DadWarp`, `RandallWarp`) are empty, so Testroom does not need extra areas.

### 7.3 Minimum host functionality for the slice

A reimplementation needs these pieces:

| Area | Minimum functionality |
|---|---|
| Asset loading | Parse unpacked `.dss` area and actor models, resolve `.dstex` textures, preserve node names and transforms. |
| Rendering | Draw static scene nodes, textured models, per-state actor models. |
| Input | D-pad, X for run, touchscreen coordinates for taps. |
| Player controller | Tank controls, acceleration, slowdown, rotation, collision with room geometry and trigger boxes. |
| Camera | `Camera_Default`, orbit-follow controller for the player, fixed attach controller for scene camera nodes, ray unprojection for touches. |
| Scene queries | BVH or brute-force triangle/bounds intersection for tap raycasts; actor-vs-trigger volume tests for traps. |
| Lua runtime | Lua 5.1-compatible execution of the cleaned Lua sources, or a fixed-point-compatible loader for the original bytecode. |
| Lua commands | Implement the subset used by the slice and bind the 80 or so commands needed by shared scripts; stub unused WiFi/minigame/save commands if the shared scripts require them at load time. |
| Script scheduling | Support blocking movement, `Pause`, `WaitForPlayer`, cutscene sequencing, and callbacks while the main loop continues. |
| UI | Dialog queue/display, debug message, optional simple button/overlay; SDF menus can be bypassed for the slice. |
| Audio | Optional for first playable; commands can be no-ops until sound/music assets are wired. |
| Save | Optional; start with an in-memory `LuaVar` table and default field values. |

### 7.4 Commands exercised by Testroom and Testroom2

Directly used in Testroom/Testroom2 scripts and related actors:

- Actor: `ActorAddNamed3D`, `ActorRemove3D`, `MoveToNode3D`, `FaceNode3D`, `FaceActor3D`, `AnimLoop3D`, `ActorIsWithinNode3D`, `ActorPause3D`.
- Camera: `CameraFollowActor3D`, `CameraAttachToNode3D`.
- Node: `NodeRemove3D`.
- Area/flow: `AreaGo3D`, `Pause`, `WaitForPlayer`.
- UI: `Dialog`, `DialogClear`, `DialogInstant`, `DebugMessageTitled`.
- Utility: `Random`.
- Helper commands in shared Lua: `LocationSave`, `LocationLoad`, `AreaInit`, `AreaDeinit`, `DialogAppend`, `Font*`, `Music*`, `Sound*`, `Slot*`.

The full 102-command registration is useful as an API checklist, but the slice should implement only the commands that the area scripts and shared bootstrap actually call.

### 7.5 Main risks and unknowns

1. **Collision response**
   - The tank delegate and control mapping are confirmed. The exact collision solver in `ActorController_Physics` is not fully traced.
   - Need to inspect or test how actors slide against `Collision01`..`05` and furniture geometry.

2. **Skeletal actor models**
   - Kit's `.dss` files are listed as skeletal models in `wftools/model_list.csv`. The player runtime must render their skinned meshes correctly per state model.
   - Testroom2's chickens also use skeletal models.

3. **Script blocking and timing**
   - The original engine runs blocking Lua commands such as `Pause` and `MoveToNode3D` inside a single script callback while the game keeps rendering.
   - The host must implement coroutine or scheduler semantics for script commands. A naive synchronous implementation will freeze rendering during cutscenes.

4. **Tap target resolution**
   - The tap handler casts a ray and selects the nearest eligible node. It also applies `_AllowPickup`.
   - Model node bounding boxes and polygon hit tests must match the original layout closely enough that overlapping boxes resolve to the intended node.

5. **Trap trigger semantics**
   - The trap table fields and allocators are confirmed. The exact enter/exit/edge rules for `Activate`, `Once`, `Continuous`, and `NonContinuous` should be validated against Testroom's `Corner1`/`Corner2` and Testroom2's `TestTrap`/`Walk`.

6. **Fixed-point numbers**
   - Using the cleaned Lua sources avoids fixed-point conversion in gameplay scripts.
   - Any attempt to run original Lua bytecode must reproduce the fixed-point number representation.

7. **SDF menus**
   - The modified `FDS` SWF files and gameswf integration are not directly portable to a standard SWF player.
   - Menus should be treated as out of scope for the first playable slice unless the target is the full game flow.

8. **LuaVar defaults**
   - Testroom2 scripts expect fields such as `Number_BeadTotal`, `Number_ShellNumber`, and `Number_Answer` to exist or behave like zero/unset values. The host bootstrap must initialise them to the same defaults as the original save/load path.

9. **BackYard dependency**
   - Testroom2's `TestTrap` transitions to `BackYard`. The slice must include that area or intercept the transition.

10. **SDF-independent bootstrap**
    - Starting directly in Testroom/Testroom2 bypasses `main.lua`'s `License` and `MainMenu` states. The host must load shared scripts, set `LuaVar.AreaCurrent` / `AreaNext` and `EntryCurrent` / `EntryNext`, and call `AreaInit` on the chosen area.

## 8. Quick reference of key addresses

| Address | Role |
|---|---|
| `0x02000bd8` | `main`; Lua startup script chain |
| `0x0203b404` | Lua state setup; references `DSLua 5.1` |
| `0x02072ebc` | Registers 102 Lua commands |
| `0x0207a1b4` | Tap raycast and `_OnTap` dispatch |
| `0x0207a5f4` | `CameraFollowActor3D`; creates hybrid orbit actor controller |
| `0x0207a664` | `CameraAttachToNode3D`; copies node matrix |
| `0x0207a780` | `_AllowPickup` gate |
| `0x0207ab54` | Loads `Traps` table entries for a node |
| `0x0207afa4` | Invokes Lua callback and checks flash/input pause |
| `0x0207b6d0` | Initializes actor object and loads actor animation table |
| `0x0207b7d8` | Reads `Actor_Anim`, `Actor_Anim_Names`, movement constants |
| `0x0207d6c0` | Creates actor instance in actor container |
| `0x0207d858` | Finds actor by name |
| `0x0207d928` | Tank delegate forward/walk/run/reverse input |
| `0x0207d9ec` | Tank delegate turn input |
| `0x0207dfd0` | Initializes code trap object with `_OnUse` callback |
| `0x02078b64` | Area loader; loads area script, entry node, `Camera_Default`, player actor |
| `0x02071b08` | Flash UI loader and setup |
| `0x02072064` | Flash UI input/update/exit handling |
| `0x020846f0` | `LuaVar` slot save |
| `0x02084a48` | `LuaVar` slot load |
| `0x0208adf4` | Loads `Cameras\ActorRender.DSS` / `Camera_Default` |
| `0x0208b01c` | Applies actor render camera transform from `LuaVar` |

## 9. Bottom line

In short:

- Player movement is tank-style input with acceleration and rotation.
- Animation is model swapping by state, not a multi-clip character playback system.
- Named area nodes act as click targets and trigger volumes.
- Most gameplay, interactions, cutscene sequencing, flags, and dialog are driven by Lua.

A Testroom/Testroom2 playable vertical slice is realistic without recreating the full game engine. The best path is to keep the original Lua gameplay scripts and assets, build a focused 3D host with tank movement, raycast taps, trigger volumes, camera follow/attach, per-state model swapping, and scripted command scheduling, and bypass the SDF menus for the first playable build.
