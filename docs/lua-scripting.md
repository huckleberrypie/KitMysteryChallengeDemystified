# Lua scripting

What happens in a place is written in Lua 5.1: who is there, what they say, what a door does. This guide is for scripts in packages, see the [modding guide](modding-guide.md). You should know a little Lua: variables, functions, tables, `if`. The game does the rest with a few dozen commands.

The best example is `meme_plaza/game/Scripts/Scripts_Meme_Plaza.lua` in [the samples](../README.md#mods). It uses almost everything on this page, with comments.

Contents: [Which file does what](#which-file-does-what) · [The life of a place](#the-life-of-a-place) · [Talking](#talking) · [People](#people) · [Scenes](#scenes) · [Things and traps](#things-and-traps) · [Variables and saving](#variables-and-saving) · [Items and evidence](#items-and-evidence) · [Sounds and music](#sounds-and-music) · [Change a place of the game](#change-a-place-of-the-game) · [Screens of your own](#screens-of-your-own) · [Mistakes that are easy to make](#mistakes-that-are-easy-to-make) · [All commands](#all-commands)

## Which file does what

| File in the package | Runs |
|---|---|
| `game/Scripts/Scripts_NAME.lua` | Each time that Kit enters the place `NAME` |
| `game/Dialogs/English/Dialogs_NAME.lua` | Directly after it. Fills the table `Dialogs`. |
| `game/Actors/NAME.lua` | Whenever this character appears, see [making-characters.md](making-characters.md#a-new-person) |
| `addons/...` | Directly after the script of the game with the same path |
| `game/Scripts/Hello_Tools.lua` | Only when another script calls `dofile("Scripts/Hello_Tools.lua")`. Good for functions that several places need. |

Scripts are text files in UTF-8. The game shows accented letters, but no emoji.

## The life of a place

The game calls functions of the table `Area` at fixed moments. All of them can be left out.

| Moment | Function | Good for |
|---|---|---|
| 1. Before anything is there | `Area.PreLoad()` | The colour of the sky. **Must not wait** (no `Dialog`, no `Pause`). |
| 2. The picture is still black | `Area.OnLoad()` | Putting people in their places, removing what Kit has taken already |
| 3. The picture has appeared | `Area.PostLoad()` | A scene at the start, a greeting |
| 4. The player walks around | `Area.X_OnTap()`, `Traps.X_OnUse()` | Everything else |
| 5. The picture is black again | `Area.OnExit()` | Seldom needed |

While one of these functions runs, the player cannot walk. Only one runs at a time.

`Area`, `Traps`, `Dialogs` and `AmbientSounds` are empty whenever Kit enters a place, and the script fills them again. So a `local` variable at the top of the file starts anew on each visit.

## Talking

```lua
Dialog("<font=ArialBold>Ruthie:</font> Is this a pigeon?")
Dialog("<font=ArialBold>Kit:</font> That's a chicken, Ruthie.")
```

`Dialog` shows a text and waits until the player goes on.

| Markup | Use |
|---|---|
| `<font=ArialBold>Name:</font> words` | Somebody speaks. The name at the beginning moves to the edge of the panel. |
| `<font=ArialGreen>words</font>` | Kit's thoughts, descriptions, notes of the game |
| `<font=ArialRed>words</font>` | Important words |

Markup cannot be nested, and there is no other kind.

**Keep the texts in the dialog file** and use them by name. They are easier to correct and to translate there:

```lua
-- game/Dialogs/English/Dialogs_Hello_Garden.lua
Dialogs = {
    Ruthie_1 = "<font=ArialBold>Ruthie:</font> Is this a pigeon?",
    Ruthie_2 = "<font=ArialBold>Kit:</font> That's a chicken, Ruthie.",
}
```

```lua
Dialog(Dialogs.Ruthie_1)
```

`Dialogs` is filled *after* the script of the place. Use it inside of functions, not at the top of the script.

**A note without waiting:** `DialogInstant(text)` shows it, and the script goes on at once. It disappears after six seconds, or with `DialogClear()`. If a note only changes its end, like `The egg counter says 4210.`, it is updated in place.

**Something else each time:**

```lua
local asked = 0
function Area.Roger_OnTap()
    asked = asked % 3 + 1                       -- 1, 2, 3, 1, 2, 3 ...
    Dialog(Dialogs["Roger_" .. asked])
end
```

There is no list of answers to choose from. Let the player answer by doing something: two people to talk to, two plates to stand on, or a [screen of your own](#screens-of-your-own).

## People

```lua
function Area.OnLoad()
    ActorAddNamed3D("Chicken", "Pigeon", "Spawn_Pigeon")    -- character, name here, spot
end

function Area.Pigeon_OnTap()
    FaceActor3D("Player", "Pigeon")
    FaceActor3D("Pigeon", "Player")
    Dialog("<font=ArialBold>Pigeon:</font> Coo.")
end
```

- The **character** is a file in `Actors`. The **name here** is what all other commands use, also `Area.<name>_OnTap`. It has to be different for each person in the place.
- The **spot** is an empty in the model, see [Spots](making-areas.md#spots).
- Kit is always called `"Player"`, whatever she wears.
- `ActorRemove3D("Pigeon")` takes somebody away.

**Movement and gestures:**

| Command | What it does | Waits? |
|---|---|---|
| `FaceActor3D(who, whom)`, `FaceNode3D(who, spot)` | Turns to a person or a spot | No |
| `WalkToNode3D(who, spot, 3)` | Turns, walks there and stands | Until there |
| `RunToNode3D(who, spot, 5)` | The same with the clip `Run`. Only for characters that have it. | Until there |
| `MoveToNode3D(who, spot, 3)` | Only moves. Direction and clip are up to you. | Until there |
| `AnimLoop3D(who, "Wave")` | Shows a clip again and again | No |
| `AnimPlay3D(who, "Wave")` | Shows a clip once | Until its end |
| `AnimStart3D(who, "Wave")` | Shows a clip once and keeps its last pose | No |
| `TransformSetToNode3D(who, spot)` | Puts somebody somewhere at once | No |

**Times and speeds are those of the original game, which was only half as fast as its numbers say.** `Pause(1000)` takes two seconds, not one. A speed of 3 is a walk of 1.5 metres per second, and 5 to 6 is a run.

People walk in a straight line, through walls if need be, and through Kit. She cannot walk through them. If somebody comes to a stop where she stands, she can still walk away.

## Scenes

A scene is a series of commands. Each waits until it is done, then the next one follows.

```lua
function Traps.Plan_OnUse()
    FaceActor3D("Player", "Stirling")
    Dialog(Dialogs.Plan_1)
    CameraAttachToNode3D("Camera_Coop")         -- a camera of the model
    WalkToNode3D("Stirling", "Waypoint_Gate", 5)
    Pause(500)                                  -- one second
    CameraFollowActor3D("Player")               -- back to Kit
end
```

- **Always give the camera back** with `CameraFollowActor3D("Player")`. Otherwise it stays where it is until Kit leaves the place.
- `CameraFollowActor3D` puts the camera behind the person and looks where the person looks. If Kit has to face something afterwards, turn her first.
- `FadeOut()` and `FadeIn()` darken the picture and brighten it again. In between, people can be moved without being seen.
- `AreaGo3D("Hello_Garden", "Entry01")` takes Kit to another place. The function runs on to its end first, so let it be the last command.

**Several people at the same time.** Between `BatchBegin()` and `BatchExecute()`, commands are only collected. Then they start together: those for one person one after the other, those for different people side by side. `BatchExecute` waits until everybody is done.

```lua
BatchBegin()
WalkToNode3D("Roger", "Waypoint_Left", 3)
ActorPause3D("Ruthie", 400)                     -- she begins a little later
WalkToNode3D("Ruthie", "Waypoint_Right", 3)
BatchExecute()
```

Use only commands for people in between, 32 for each person at most. `Dialog` and `Pause` do not belong there. `ActorPause3D` is the pause for one person.

**Chance and time.** `Random(6)` is a number from 1 to 6. `GetTime()` counts real milliseconds.

## Things and traps

How they are made is in [making-areas.md](making-areas.md#traps). In short:

```lua
function Area.Crate_OnTap() Dialog(Dialogs.Crate) end               -- the mesh Crate
Area["?Fire_OnTap"] = function() Dialog(Dialogs.Fire) end           -- the invisible region ?Fire

Traps = {}
Traps.Exit_Type = "Code"                                            -- the box Trap_Exit
Traps.Exit_Usage = "NonContinuous"
Traps.Exit_Appear = true
function Traps.Exit_OnUse() AreaGo3D("FrontYard", "TestSpawn03") end
```

| Command | What it does |
|---|---|
| `NodeRemove3D("Gate")` | Hides a mesh. It cannot be seen, touched or used. |
| `NodeRestore3D("Gate")` | Brings it back |
| `ActorIsWithinNode3D("Player", "Trap_Exit")` | 1 if the person stands in the box of this mesh, otherwise 0. Compare it: `== 1`. |

A removed mesh is there again when Kit comes back. If it has to stay away, remember that in a variable.

## Variables and saving

| Kind | Lives |
|---|---|
| `local x` in a function | Until the function ends |
| `local x` at the top of the file | Until Kit leaves the place |
| `Hello_x` (global) | Until the game is closed |
| `LuaVar.Flag_Hello_x` | The same. If it is in `<save>`, it is kept in the notebook. |

```xml
<save flags="Flag_Hello_Gate" numbers="Number_Hello_Visits" items="Item_Hello_Key"/>
```

```lua
function Area.PostLoad()
    LuaVar.Number_Hello_Visits = LuaVar.Number_Hello_Visits + 1
    if LuaVar.Flag_Hello_Gate then return end
    LuaVar.Flag_Hello_Gate = true
    Dialog(Dialogs.FirstVisit)
end
```

- `flags` begin as `false`, `numbers` and `items` as 0. This is also true for notebooks that are older than your package.
- Only what is in `<save>` may be calculated with at once. Any other new variable is `nil`.
- All names must contain the id of your package.
- The game saves when Kit enters a place.

**Useful variables of the game** (read them, but better not change them):

| Variable | Contents |
|---|---|
| `LuaVar.Number_Mystery` | The mystery: 1 to 6, or the id of the package if it comes from one |
| `LuaVar.PlayerActor` | What Kit wears: `"Kit"`, `"KitSchool"` ... |
| `LuaVar.Item_Money` | Her money in cents |
| `LuaVar.Item_Egg` | Her eggs |

## Items and evidence

An item is a variable with a name that begins with `Item_`, and says how many Kit has.

```lua
ItemGive("Item_Hello_Key")              -- one more, with the note "Received ..."
ItemGive("Item_Money", 25)              -- 25 cents
ItemTake("Item_Hello_Key")              -- one less
if LuaVar.Item_Hello_Key > 0 then Dialog(Dialogs.Unlocked) end
```

To pick something up in a place, no script is needed, see [Items](making-areas.md#items).

For its name and its line in the evidence screen, add to the list of the game:

```lua
-- addons/Scripts/Scripts_Inventory.lua
table.insert(InventoryItemNames, "Hello_Key")           -- without Item_
InventoryItems.Hello_Key_Label = "Rusty key"
InventoryItems.Hello_Key_Description = "It was under the crate in the garden."
InventoryItems.Hello_Key_Type = "Physical"
```

`_Type` chooses the page: `"Testimony"`, `"Fact"` or `"Physical"`. Without it, the item is listed under "Kit's Stuff". It cannot be a proof in one of the six mysteries of the game. In [one of your own](making-mysteries.md#4-list-the-evidence) it can.

## Sounds and music

```lua
SoundPlay(Sounds.door_open)
MusicPlay(Music.Hobo_Jungle)
```

- **Sounds:** `bird_01` to `bird_05`, `bush_01` to `bush_03`, `change_clothes`, `chicken_01` to `chicken_03`, `city_bell`, `city_dog`, `city_dog_02`, `confront_success`, `dog_medl`, `dog_small`, `door_open`, `egg_drop`, `egg_pickup`, `evidence`, `evidence_add`, `evidence_open`, `evidence_take`, `evidence_turnpage`, `gift_unwrapped`, `horn01`, `horn02`, `menu_back`, `menu_move`, `menu_select`, `money`, `on_tap`, `pages_rustling`, `sfx_coin`, `sfx_eggbreak`, `typewriter_key01` to `typewriter_key03`, `typewriter_key_space`, `woman_crying`
- **Songs:** `Accomplishment_Screen`, `Conclusion_Cutscene`, `Generic_City`, `Generic_Indoor1`, `Generic_Indoor2`, `Generic_Outdoor1`, `Generic_Outdoor2`, `Hobo_Jungle`, `Kits_Dresser`, `Menu`, `School_Area`, `Solve_Mode`, `Theme`, and [those of packages](modding-guide.md#songs-of-your-own) under the names that they have there

The song of a place is `music` in `<area>`, see [mod.xml](modding-guide.md#inside-mod). It begins by itself.

**Sounds of the surroundings** come again and again, one of the list at a time, with a pause between the two numbers of seconds:

```lua
AmbientSounds = { Sounds.bird_01, Sounds.bird_02, Sounds.chicken_01 }
Area.AmbientIntervalMin = 4
Area.AmbientIntervalMax = 9
```

## Change a place of the game

An add-on such as `addons/Scripts/Scripts_FrontYard.lua` runs after the script of the front yard, and after the part of it that belongs to the current mystery. It can add something or replace something, but **keep what was there**:

```lua
local before = Area.OnLoad
function Area.OnLoad()
    if before then before() end
    ActorAddNamed3D("Meme_Plaza_Bot", "MemeBot", "TestSpawn02")
end
```

- `if before` is needed, because not every place has every function in every case.
- Wrap functions this way in the add-on itself, not later.
- To find the names, start the game with `--dev`, go there and type `things`. If you decompile the scripts of your own copy, see [lua-scripts.md](lua-scripts.md), use the result for reading, but not for copying: some conditions in it are wrong, and it is part of the game.
- To change only a text, no script is needed, see [Texts, screens and sounds](modding-guide.md#texts-screens-and-sounds).
- For one case only: `if LuaVar.Number_Mystery == 2 then ... end`
- If the add-on brings people or events, keep it out of the mysteries of other packages. Their stories do not know about it. Put this line at the top of the file: `if type(LuaVar.Number_Mystery) == "string" then return end`

## Screens of your own

A file in `ui/screens` with a name for `movie` is a new screen. This one, `ui/screens/hello_ask.xml`, asks for yes or no:

```xml
<screen movie="HelloAsk" min-height="720" on-back="back_to_area()">
  <side-menu title="Buy the hen?" reach="0.6" line="500" top="210" wide="420">
    <menu-item text="YES" on-click="_G.Hello_answer = 'yes' back_to_area()"/>
    <menu-item text="NO" on-click="ui.back()"/>
  </side-menu>
  <menu-hints/>
</screen>
```

A script opens it:

```lua
function Area.Counter_OnTap()
    FlashShow("HelloAsk")
end
```

`min-height="720"` lets the screen grow with the option [Interface size](../ui/README.md#interface-size). A shop with prices, and everything else that a screen can hold, is in [ui/README.md](../ui/README.md#a-complete-screen).

`FlashShow` leaves the place, and when the screen is closed with `back_to_area()`, the place **begins again**: `Area.OnLoad` and `Area.PostLoad` run once more, and Kit stands where she was. So the screen puts its result into a variable, and `Area.PostLoad` looks at it:

```lua
function Area.PostLoad()
    if Hello_answer == "yes" then
        Hello_answer = nil
        Dialog(Dialogs.ThankYou)
    end
end
```

The `_G.` in the screen is needed, because its own variables end with it.

## Mistakes that are easy to make

| Mistake | What happens | Right |
|---|---|---|
| `if LuaVar.Item_Hello_Key then` | Always true: in Lua, 0 is not false | `if LuaVar.Item_Hello_Key > 0 then` |
| `if ActorIsWithinNode3D(...) then` | Always true | `if ActorIsWithinNode3D(...) == 1 then` |
| `Dialog(...)` at the top of the file or in `PreLoad` | Does not work: these places cannot wait | In `Area.PostLoad` |
| `Pause` or `Dialog` inside of `pcall` or a function for `table.sort` | "attempt to yield across metamethod/C-call boundary" | Outside of it |
| `Area.?Fire_OnTap` | Not valid Lua | `Area["?Fire_OnTap"]` |
| `function Area.OnLoad()` in an add-on, without calling the old one | People of the game are missing | See [above](#change-a-place-of-the-game) |
| `Dialogs.Greeting` at the top of the script | It is still `nil` there | Inside of a function |
| A long scene in a trap with `Continuous` | Kit cannot walk away | `NonContinuous` or `Once` |
| `while true do ... end` without `Pause` | The script is stopped with "runs too long" | `Pause(100)` in the loop, and a way out |

Script errors appear in a red bar with file and line, and the game goes on. A warning, for instance for a wrong name of a spot or for somebody who glides because `MoveToNode3D` was called without a clip, is only in the log (`--dev`). `kit-mystery --check --mod PATH` finds many of these mistakes without playing.

`print("here", x)` writes into the log.

## All commands

*Waits* means that the script goes on only when it is done.

| Command | Meaning |
|---|---|
| **Texts** | |
| `Dialog(text)` | Shows a text. Waits for the player. |
| `DialogInstant(text)` | Shows a note |
| `DialogClear()` | Closes text and note |
| `DialogLoad(file)` | Runs another file from `Dialogs/English`, which has to add to `Dialogs` |
| `WaitForPlayer()` | Waits for a click or the button |
| `DefaultDialog(name)` | A short, random "Hi, Kit" with the person of this name |
| **People** | |
| `ActorAddNamed3D(character, name, spot)` | Brings somebody |
| `ActorAdd3D(character, spot)` | The same. The name is that of the character. |
| `ActorRemove3D(name)` | Takes somebody away |
| `FaceActor3D(name, name)`, `FaceNode3D(name, spot)` | Turns |
| `WalkToNode3D(name, spot, speed)`, `RunToNode3D(...)` | Turns, walks or runs, stands. Waits. |
| `MoveToNode3D(name, spot, speed)` | Moves only. Waits. |
| `TransformSetToNode3D(name, spot)` | Puts somebody somewhere |
| `AnimLoop3D(name, clip)`, `AnimStart3D(name, clip)` | Shows a clip repeatedly, or once |
| `AnimPlay3D(name, clip)` | Shows a clip once. Waits. |
| `ActorPause3D(name, ms)` | A pause for this person. Waits, if it is not in a batch. |
| `BatchBegin()`, `BatchExecute()` | Collects commands for people, and lets them run side by side. The second one waits. |
| `ActorIsWithinNode3D(name, mesh)` | 1 or 0 |
| **Place** | |
| `AreaGo3D(place, spot)` | Goes to another place |
| `NodeRemove3D(mesh)`, `NodeRestore3D(mesh)` | Hides a mesh, shows it again |
| `NodeDelete3D(mesh)` | Hides it for as long as Kit is here |
| `AreaSkyDay3D()`, `AreaSkyNight3D()` | A blue or a black sky. Only in `Area.PreLoad`. For other colours set `LuaVar.AreaClearRed3D`, `AreaClearGreen3D` and `AreaClearBlue3D` there, 0 to 31. |
| **Picture and time** | |
| `CameraAttachToNode3D(camera)` | Jumps to a camera of the model |
| `CameraFollowActor3D(name)` | Goes behind a person |
| `FadeOut()`, `FadeIn()` | To black and back. Both wait. |
| `Pause(ms)` | Waits twice this time |
| `GetTime()` | Real milliseconds |
| **Items** | |
| `ItemGive(variable, number)`, `ItemTake(variable, number)` | More or less of an item. Without a number, one. |
| `ItemGetLabel(name)` | The name from the evidence screen. `name` is without `Item_`. |
| `MoneyString(cents)` | 250 becomes `"2.50"` |
| **Sound** | |
| `SoundPlay(sound)`, `SoundStop(sound)` | See [above](#sounds-and-music) |
| `MusicPlay(song)`, `MusicStop()` | |
| **Screens** | |
| `FlashShow(movie)` | A [screen of your own](#screens-of-your-own) |
| `MapShow()`, `DresserTrunkShow()`, `InventoryShow()`, `ObjectivesShow()` | Map, trunk, evidence, clue book. The place begins again afterwards. |
| **Other** | |
| `Random(n)` | 1 to n |
| `dofile(path)` | Runs another script of the game or of a package |
| `print(...)` | Writes into the log |

Of the Lua libraries, `string`, `table` and `math` are there. What is missing on purpose is listed under [Limits for scripts](modding-guide.md#limits-for-scripts).

The original program has some more commands that none of its scripts uses, for example `ActorStop3D`, `MoveToPoint3D` and `ActorFleeActor3D`. They are not built: calling them only writes a warning into the log.
