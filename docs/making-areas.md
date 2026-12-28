# Making areas

How to build a place for Kit: the ground, walls, cameras, traps, things to use, and spots for people. You need Blender 5.1 or later with the Webfoot DS add-on (`INSTALL_BLENDER_ADDON.md` in the repository of [the tools](../README.md#not-in-this-repository)), and a package for the result, see the [modding guide](modding-guide.md). What happens in the place is written in Lua, see [lua-scripting.md](lua-scripting.md).

Contents: [How an area is stored](#how-an-area-is-stored) · [A first area](#a-first-area) · [Names decide](#names-decide) · [Ground and walls](#ground-and-walls) · [Spots](#spots) · [Cameras](#cameras) · [Traps](#traps) · [Things to use](#things-to-use) · [Items](#items) · [Light](#light) · [Textures](#textures) · [Flat pictures](#flat-pictures-that-turn) · [Export](#export) · [Connect it to the game](#connect-it-to-the-game) · [The map](#the-picture-for-the-map) · [Test it](#test-it) · [Limits](#limits)

## How an area is stored

| File | Contents |
|---|---|
| `game/areas/Hello_Garden/Hello_Garden.dss` | The model: everything that can be seen, and the names that scripts use |
| `game/areas/Hello_Garden/*.dstex` | Its textures |
| `game/Scripts/Scripts_Hello_Garden.lua` | What happens there |
| `game/Dialogs/English/Dialogs_Hello_Garden.lua` | What is said there. Can be left out. |

Folder, model and scripts have the same name, and `mod.xml` lists it as `<area>`.

The complete example is `meme_plaza`, one of [the samples](../README.md#mods). Open `source/meme_plaza.blend` beside this guide: the collections `Ground`, `Things`, `Traps`, `Regions`, `Places` and `Cameras` hold what the sections below describe.

![The plaza with the boxes of its traps and regions](images/mod-plaza-boxes.png)

*Meme Plaza with F4: the boxes of traps and of things that can be used.*

## A first area

A small garden with a crate to look at, a trap, and Ruthie. It takes about half an hour.

### In Blender

1. Start with an empty scene. Units are metres, Z is up, and north is +Y.
2. Make a collection `Hello_Garden` and click it, so that everything new goes into it.
3. Add a plane of 16 metres and call it `Floor`. Give it a material with a picture. In the UV editor, make the square eight times as large: the picture then repeats every two metres.
4. Add four cubes as walls around it. Press N and enter these numbers in the Item tab. They fit a floor with its middle at 0, 0, 0:

   | Name | Location X, Y, Z | Dimensions X, Y, Z |
   |---|---|---|
   | `Wall_North` | 0, 8, 1.5 | 16.5, 0.5, 3 |
   | `Wall_South` | 0, -8, 1.5 | 16.5, 0.5, 3 |
   | `Wall_East` | 8, 0, 1.5 | 0.5, 16.5, 3 |
   | `Wall_West` | -8, 0, 1.5 | 0.5, 16.5, 3 |

   Then make each one an invisible barrier, which the game does not draw but Kit cannot walk through. There are two ways, and both do the same:
   - type a question mark in front of the name: `?Wall_North`, or
   - tick *Not Drawn (?)* in Object Properties > Webfoot DS. The add-on then puts the question mark in front of the name for you.

   The walls can still be seen in Blender. Hiding them there with the eye icon does not make them invisible in the game.
5. Add a cube and call it `Crate`. Location 2.5, 1, 0.4 and dimensions 0.8, 0.8, 0.8 put it on the floor. Give it a material with a picture as well, even if it is only one colour, see [Light](#light).
6. Add a cube and call it `Trap_Hole`, with location -2.5, 1, 0.75 and dimensions 1.5, 1.5, 1.5. Its origin has to be at the **middle of its bottom**: set the 3D cursor to -2.5, 1, 0 (press N, View tab), then choose Object > Set Origin > Origin to 3D Cursor. The location of the cube is then -2.5, 1, 0.
7. Add two empties of the type Arrows:

   | Name | Location X, Y, Z | Rotation Z | Use |
   |---|---|---|---|
   | `Entry01` | 0, -5, 0 | 0° | Kit begins here and looks north |
   | `Spawn_Ruthie` | 0, 3, 0 | 180° | Ruthie stands here and looks south, towards Kit |

   The **green arrow** (+Y) shows where they look. Rotate them only around Z.
8. Add two cameras:

   | Name | Location X, Y, Z | Rotation X, Y, Z | Use |
   |---|---|---|---|
   | `Camera_Default` | 0, -10, 3 | 75°, 0°, 0° | Its lens is used all the time |
   | `Camera_Trap` | -6, -3, 2.2 | 75°, 0°, -45° | Looks at the trap when Kit steps into it |

9. Apply the scale of all meshes (Ctrl+A > Scale).
10. Click the collection and choose File > Export > Webfoot DS Model (.dss), with *Active Collection* and *Current Pose*. Save it as `hello_garden/game/areas/Hello_Garden/Hello_Garden.dss`.

### In the text editor

**`mod.xml`**

```xml
<mod id="hello_garden" name="Hello, garden" version="1.0" api="1" author="Your name" license="CC0-1.0">
  <description>A small garden with a crate in it.</description>
  <area name="Hello_Garden" title="The garden" music="Generic_Outdoor2" entry="Entry01"/>
</mod>
```

**`game/Scripts/Scripts_Hello_Garden.lua`**

```lua
function Area.PreLoad()
    AreaSkyDay3D()                                  -- a blue sky
end

function Area.OnLoad()
    ActorAddNamed3D("Ruthie", "Ruthie", "Spawn_Ruthie")
end

function Area.Ruthie_OnTap()
    FaceActor3D("Ruthie", "Player")
    Dialog(Dialogs.Ruthie)
end

function Area.Crate_OnTap()
    Dialog(Dialogs.Crate)
end

Traps = {}
Traps.Hole_Type = "Code"
Traps.Hole_Usage = "NonContinuous"
Traps.Hole_Appear = true
function Traps.Hole_OnUse()
    CameraAttachToNode3D("Camera_Trap")
    Dialog(Dialogs.Hole)
    CameraFollowActor3D("Player")
end
```

**`game/Dialogs/English/Dialogs_Hello_Garden.lua`**

```lua
Dialogs = {
    Ruthie = "<font=ArialBold>Ruthie:</font> There's nothing in the crate. I looked.",
    Crate = "<font=ArialGreen>An empty crate.</font>",
    Hole = "<font=ArialBold>Kit:</font> Somebody wanted to dig a hole here.",
}
```

### Try it

```
zig-out\bin\kit-mystery.exe --devtilde --mod path\to\hello_garden --area Hello_Garden
```

Export again after a change in Blender and press F5: the new garden is there, and Kit stands where she stood.

## Names decide

What an object becomes depends on its type and its name in Blender.

| Object | Result |
|---|---|
| Mesh `Crate` | Can be seen, is solid |
| Mesh `?Wall` | Cannot be seen, is solid: an **invisible region** |
| Mesh `-Grass` | Can be seen, not solid: Kit walks through it |
| Mesh `Trap_X` | A **trap**: a box that starts a script. Never seen, never solid. |
| Mesh `Item_X` | Something that Kit takes |
| Empty | A **spot** for people, for Kit, or for moving to |
| Camera | A camera that scripts can use. `Camera_Default` sets the lens. |

- Names are the bridge to the scripts, so they have to be exactly the same there, with capitals. Use letters, digits and `_`.
- Use each name once. Blender adds `.001` to a second one, and the export drops that again, so a script would only find one of them.
- A mark counts for the children of an object too.
- Put the id of the package into names of items, and into the name of the area. The other names are only valid inside your place.

## Ground and walls

- The ground is any solid mesh. Kit walks over slopes, and she steps onto things up to about a quarter of a metre high. For stairs that should feel smooth, lay an invisible ramp `?Ramp` over them, and mark the visible steps with `-`.
- **Close the edges.** Where the ground ends, Kit does not fall, she walks on through the air. Put invisible walls there. Half a metre thick and three metres high is enough.
- People and animals are in Kit's way as well, as far as the [box around them](making-characters.md#the-box-around-a-person) reaches. Do not put anybody into a doorway or a narrow passage: Kit needs half a metre beside them.
- Every solid mesh is tested, triangle by triangle, when Kit is near it. Give detailed things a simple shape: `-Rosebush` for the eye and a plain box `?Rosebush_Box` for the feet.
- Back faces are not drawn, and Kit can walk through them from behind. A fence needs both sides.
- **Ceilings.** A surface that faces down and is at least 1.3 metres long and wide holds the camera below it.
- Split what is large. A mesh stores its points in 1,023 steps along each side: for a floor of 20 metres that is a grid of 2 cm, which is fine for a floor, but not for a floor with a flower bed in the same mesh. It also saves work: the game leaves out every mesh that lies completely outside the view, but draws all of a mesh of which a corner can be seen.

## Spots

An empty is a place and a direction. Its +Y axis is where the person looks.

| Name | Use |
|---|---|
| `Entry01`, `Entry_Stage` ... | Where Kit arrives. `AreaGo3D("Meme_Plaza", "Entry_Stage")` and `entry` in `mod.xml` name one. If the name does not exist, the first one that begins with `Entry` is used. |
| `Spawn_Roger` ... | Where a script puts somebody: `ActorAddNamed3D("Roger", "Roger", "Spawn_Roger")` |
| `Waypoint_Gate` ... | Where somebody walks to: `WalkToNode3D("Roger", "Waypoint_Gate", 3)` |

The words `Spawn_` and `Waypoint_` are only a habit of the game. Any name works, and one spot can be used for everything.

People have no path finding: they walk in a straight line, through walls if there are any. For a way around a corner, use several spots.

Leave about two metres between a person and the things around, so that Kit can stand in front of them and the camera has room.

## Cameras

Behind Kit, the game leads the camera itself. Your own cameras are for scenes: `CameraAttachToNode3D("Camera_Stage")` jumps to one, and `CameraFollowActor3D("Player")` goes back.

- Only the place and the direction of these cameras count. **The lens of all of them is that of `Camera_Default`.** Its own place is not used.
- The cameras of the game show 47.5 degrees from top to bottom: in the camera properties, Lens Unit *Field of View*, Sensor Fit *Vertical*, 47.5°. Clip Start 0.1, Clip End 100.
- The camera view in Blender should be 4:3. On wider screens more can be seen at the sides, so look there, too.
- Put it at the height of Kit's eyes or a little above for a conversation (1.2 to 1.6 metres), and high up for an overview.
- These cameras stand still. For a change of view in a scene, cut from one to the next.

## Traps

A trap starts a script when Kit stands in its box: a door, the edge of a stage, a plate in the floor.

- The object is a mesh with the name `Trap_X`, usually a cube.
- **Its origin is at the middle of its bottom.** The box reaches the same way to both sides of it and upwards, whatever the shape of the mesh.
- It can be turned around Z.
- Make it 1.5 metres high, and at least half a metre deep. Kit runs 20 cm in each step of the game.
- Kit's position is the point between her feet.

The script says what it does. For each `Trap_X` the table `Traps` needs four entries:

| Entry | Value |
|---|---|
| `X_Type` | Always `"Code"` |
| `X_Appear` | `true`, or a condition: `not LuaVar.Flag_Meme_Plaza_Gate`. It is looked at once, when Kit arrives. |
| `X_Usage` | When it runs, see below |
| `X_OnUse` | The function |

| Usage | Runs | In Meme Plaza |
|---|---|---|
| `NonContinuous` | Each time that Kit walks into the box | `Trap_Exit`, `Trap_House` |
| `Once` | The first time that she walks into it, once in each visit | `Trap_Plan`, `Trap_Corner` |
| `Activate` | When the player presses the button for using things (E, A) in the box | `Trap_Respects` |
| `ActivateOnce` | The same, once in each visit | `Trap_Gate` |
| `Continuous` | 30 times per second while she stands in it. The script has to be very short. | `Trap_Eggs` |

If boxes lie over each other, only one of them runs at a time. In a box with `Activate`, the button belongs to the trap and not to things beside it.

Players do not see a trap. Give them a hint: a plate, a door, a light.

## Things to use

Anything that Kit can look at or use needs two parts: a solid mesh, and a function with its name.

```lua
function Area.Crate_OnTap()
    Dialog("<font=ArialGreen>An empty crate.</font>")
end
```

If there is a function, the game does the rest: the thing lights up when the pointer is on it, and its name and the button appear when Kit stands in front of it. Without a function it is scenery.

**Invisible regions** make a part of a larger mesh usable, or something without a solid shape, such as a fire. Lay a box around it and begin its name with `?`. **The question mark belongs to the name in the script**, so it has to be written like this:

```lua
Area["?Fire_OnTap"] = function()
    Dialog(Dialogs.Fire)
end
```

- Kit reaches things that are up to 2.6 metres away and in front of her. What counts is the middle of the thing. If it is further away, use the closer look (hold Z or LT), which reaches ten metres.
- The nearest thing wins. Keep at least one metre between two of them.
- The name on the screen comes from the name of the object: `Egg_Sign` becomes "Egg Sign", `FlowerPot02` "Flower Pot". `ui/texts.xml` can give a better one: `<name of="Egg_Sign">Sign</name>`. For a region it is `of="?Fire"`.

## Items

A mesh with a name that begins with `Item_`, such as `Item_Meme_Plaza_Egg`, can be taken without any script. Kit takes it, it disappears, and the variable `LuaVar.Item_Meme_Plaza_Egg` goes up by one.

- Put the variable into `<save items="Item_Meme_Plaza_Egg">` in `mod.xml`.
- When Kit comes back, the model is complete again. The script has to remove what she has already:

```lua
function Area.OnLoad()
    if LuaVar.Item_Meme_Plaza_Egg > 0 then NodeRemove3D("Item_Meme_Plaza_Egg") end
end
```

- `Area.Item_Meme_Plaza_Egg_OnTap` runs right after she has taken it. `Area.Item_Meme_Plaza_Egg_AllowPickup` runs before, and has to return `true` if she may.
- For its place in the evidence screen, see [Items and evidence](lua-scripting.md#items-and-evidence).

## Light

There are no lamps in the game. Without anything else, a mesh gets a simple light from the direction of the camera, and its sides are darker.

**Give every material a picture.** A material with nothing but a plain colour turns black where it looks away from the camera, and it ignores painted light. For a plain colour, use a picture of 8 × 8 pixels.

The places of the game have their light painted onto the meshes, and so does Meme Plaza:

1. Give the mesh a colour attribute: Object Data properties > Color Attributes > +, *Face Corner*, *Byte Color*.
2. Paint it in the mode Vertex Paint, or bake it: Render properties > Bake with Cycles, type *Diffuse*, target *Active Color Attribute*.
3. It needs a UV map as well.

White leaves the texture as it is, and darker colours darken it. The soft shadows under the tables of the plaza are made in this way: the floor consists of squares of one metre, and the corners near a table are darker.

The shadow under each person comes by itself.

## Textures

- Each side has 8 to 1024 pixels in powers of two, with 256 colours at most.
- A picture may repeat, if it fills the whole texture. A picture that holds several parts may not: each face has to stay inside its part.
- If a picture has transparent parts, each pixel is either solid or clear. Leaves and fences can be flat faces with such a picture.
- **Animated:** material properties, panel **Webfoot DS**, type *Animated Bitmap*, then the frame rate and the images. The fires of the plaza have four pictures and nine frames per second.
- Images need names that exist only once in the folder of the area.

## Flat pictures that turn

Object properties, panel **Webfoot DS**, *Billboard*: with *Upright*, a flat mesh always turns to the camera around the vertical axis, with *Full* in every direction. It is good for flames, smoke and distant trees. **The side that looks to +Y is the one that is shown.** Mark it with `-`, because its shape is not solid in a useful way.

## Export

Click the collection of the area, then File > Export > Webfoot DS Model (.dss):

| Setting | Value |
|---|---|
| Export | *Active Collection*. Collections inside it are included. |
| Animation | *Current Pose*. If objects move, *Active Action*. |
| Write Textures | On |
| Largest Texture | 256, or more if your pictures are larger |

The name of the file is the name of the area. An armature in the collection of an area is not drawn: people have files of their own.

Moving objects, such as a sign in the wind, are possible: animate them and export with *Active Action*. The movement repeats, with 255 frames at most. Kit is not carried along by things that move.

## Connect it to the game

Free Play in the menu lists every area of a package, unless the package has a [mystery](making-mysteries.md#places). To let Kit walk there, change a place of the game with an add-on. It can use what is there already.

**Somebody shows the way.** This is what Meme Plaza does in the front yard:

```lua
local before = Area.OnLoad
function Area.OnLoad()
    if before then before() end
    ActorAddNamed3D("Meme_Plaza_Bot", "MemeBot", "TestSpawn02")
end

function Area.MemeBot_OnTap()
    Dialog("<font=ArialBold>MemeBot:</font> Come and see my plaza!")
    AreaGo3D("Meme_Plaza", "Entry01")
end
```

**A thing leads there.** Any mesh or region of the place can get a function, for example `Area["?Extra_BlueTrunk_OnTap"]` in the attic.

These spots are in the models of the game, and none of its scripts uses them:

| Place | Free spots |
|---|---|
| `Attic` | `TestSpawn01`, `TestSpawn02`, `TestSpawn03` |
| `FrontYard` | `TestSpawn02`, `TestSpawn03` |
| `LivingRoom` | `TestSpawn01`, `TestSpawn02`, `TestSpawn03` |
| `Bedroom_Nurses` | `TestSpawn01`, `TestSpawn02`, `TestSpawn03` |
| `Bedroom_Stirling` | `TestSpawn01`, `TestSpawn03` |
| `School_Class`, `School_Hall` | `TestSpawn01`, `TestSpawn02`, `TestSpawn03` |

New spots, doors and traps cannot be added to a place of the game yet.

**And back again:** a trap at the edge of your place with `AreaGo3D("FrontYard", "TestSpawn03")`. Let Kit arrive outside of any trap, or she is sent back at once.

## The picture for the map

`map="plaza.png"` in `<area>` names a picture in `ui/`. Kit's map shows it while she is in your place. It is shaped 4:3, and 512 × 384 pixels are enough. The one of the plaza is the scene in Blender, seen from above: `map_picture` in `samples/meme_plaza.py`, in the repository of the tools. Without `map`, a general picture is shown. The lines about single spots exist only on the maps of the game.

## Test it

F3, F4, F5 and the console need `--devtilde` or `--dev` at the start.

| | |
|---|---|
| **F4** | Shows the boxes: green for traps, gold for things that can be used |
| **F3** | Shows Kit's position in metres, the same as in Blender |
| `noclip` in the console | Lets her walk through walls |
| `kit-mystery --check --mod PATH` | Finds functions without an object, traps without a function, a missing `Entry01`, names that are too long |
| `kit-mystery --hidden --fast --mod PATH --area NAME --auto "wait:20 tour"` | Uses everything once |
| The same with `--auto "wait:20 reach"` | Counts what can be used with a controller, and names what needs the closer look |

If something does not react, `--check` usually knows why: the name in the script and in the model are different, or the question mark is missing.

## Limits

| Thing | Limit |
|---|---|
| Traps; things to use | 64; 256 |
| People and animals, with Kit | 48 |
| Length of a name | 47 characters |
| Triangles for each material in one mesh | 21,845 |
| Texture | 1024 × 1024, 256 colours |
| Triangles in the whole place | None. The places of the game have about 3,000, the plaza 3,790. A room with 211,000 was no trouble for a PC, see [High resolution and many triangles](modding-plan.md#high-resolution-and-many-triangles). |

The format of the file is described in [model-format.md](model-format.md).
