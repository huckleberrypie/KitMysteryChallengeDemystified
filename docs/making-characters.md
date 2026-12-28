# Making characters

How to give Kit a new look, make outfits, and bring new people and animals into the game. You need Blender 5.1 or later with the Webfoot DS add-on (`INSTALL_BLENDER_ADDON.md` in the repository of [the tools](../README.md#not-in-this-repository)), and a package to put the result in, see the [modding guide](modding-guide.md).

Contents: [How a character is stored](#how-a-character-is-stored) · [Quick start](#quick-start-change-the-sample) · [Your own model](#your-own-model) · [Clips](#clips) · [Texture](#texture) · [Export](#export) · [Replace Kit](#replace-kit) · [An outfit](#an-outfit-for-the-trunk) · [A new person](#a-new-person) · [If something looks wrong](#if-something-looks-wrong) · [Limits](#limits)

## How a character is stored

| File | Contents |
|---|---|
| `game/Actors/Hello_Clara.lua` | A short list: which clips there are, and which file belongs to each |
| `game/actors/Hello_Clara/*.dss` | One file for each clip. Every file holds the whole mesh, the skeleton and one movement. |
| `game/actors/Hello_Clara/*.dstex` | The textures |

The folder has the same name as the Lua file. (`Actors` and `actors` are the same folder for the game.)

## Quick start: change the sample

1. Copy `detective_kit`, one of [the samples](../README.md#mods), to a new folder and give it a new `id` and `name` in `mod.xml`.
2. Open `source/detective_kit.blend`. It holds one mesh, one skeleton and seven actions.
3. Paint. In the Texture Paint or Shading workspace, choose the image `detective_kit`. Then choose Image > Pack, so that the Blender file keeps your changes.
4. In the Outliner, click the collection `Detective_Kit`.
5. Choose File > Export > Webfoot DS Model (.dss), and set **Export** to *Active Collection* and **Animation** to *All Actions*. Go to `game/actors/kit` of your package. The file name does not matter, because each file is named after its action. Export.
6. Start the game with `--devtilde`, which lets F5 work, and with `--mod` and the path of your package.

From here on, export again and press F5 to see a change.

## Your own model

**Scene.** Units are metres, Z is up, and the figure looks along **+Y**, so her left side is at −X. The feet stand at Z = 0, in the middle of the scene. Apply rotation and scale of all objects (Ctrl+A).

**Measures.** A new Kit fits the doors, chairs and cameras of the game best if she has these measures. They are those of the original.

| Point | Height | Sideways |
|---|---|---|
| Top of the head | 1.40 | |
| Joint between neck and head | 1.18 | |
| Shoulders | 1.09 | 0.10 |
| Hips, hip joints | 0.76 | 0.06 |
| Knees | 0.37 | |
| Ankles | 0.08 | |
| Hips when sitting | 0.50 | |

**Skeleton.** Bones can have any names. Use 40 at most, see [below](#fast-on-every-system). The one in the sample has 17 and fits the measures above, so you can start with it. All clips of a character have to share one skeleton and one mesh.

**Mesh.**

- One mesh with an Armature modifier, and vertex groups with the names of the bones. Up to four bones for each vertex.
- The original Kit has 409 triangles, Detective Kit 1,858. A PC can take many more. For the PS Vita, 2,000 is a sensible limit.
- Back faces are not drawn. Hair, collars and coat tails that can be seen from both sides need faces on both sides.
- The game works out the light from the shape. Your own normals and sharp edges have no effect, but separate vertices along an edge make it look sharp.

### Fast on every system

The graphics chip moves a character by itself if the mesh hangs on at most **40 bones**, and each vertex on at most **four**. With more, up to six for a vertex, the character looks right too, but the processor has to move it. A PC does not notice that. A PS Vita does.

**More clips cost hardly any memory.** Each file holds the whole mesh, but the game keeps it once for all clips that have the same one. It finds that out by itself. A clip that was exported before the mesh changed keeps a mesh of its own, and `--check` names it. Only the files get larger with each clip, and loading takes a little longer.

## Clips

A clip is an action in Blender, at 30 frames per second, with 255 frames at most.

**Repeating clips need the same pose in the first and the last frame.** A walk that lasts 20 frames is an action from frame 1 to frame 21, and frame 21 is frame 1 again.

These are Kit's. The name in the first column is the one that scripts use.

| Clip | File | Shown when | Length in the original, in the sample |
|---|---|---|---|
| `Stand` | `Kit_stand` | She stands, or talks | 31, 61 frames |
| `Walk` | `Kit_walk` | 3 metres per second | 31, 21 |
| `Run` | `Kit_run` | 6 metres per second | 20, 15 |
| `Turn` | `Kit_turn` | She turns on the spot (classic controls) | 31, 21 |
| `Reverse` | `Kit_walkbackwards` | She walks backwards (classic controls) | 31, 25 |
| `Sit` | `Kit_sit` | A script lets her sit | 31, 61 |
| `Skip` | `Kit_skip` | A script lets her skip | 37, 33 |

- Move the body in place. The game moves the figure over the floor; if the clip does it too, she jumps back at every repeat.
- The feet slide a little at three metres per second, because Kit's steps cannot be that long. Short, quick cycles hide it best.
- The game blends from one clip to the next. That works only if both have the same mesh and skeleton, so export all clips together. Then the game also keeps the mesh in memory only once, see [below](#fast-on-every-system).

Other people need `Stand`. `Walk` is needed as soon as a script lets them walk. Everything else, such as `Wave` or `Dance`, is up to you.

## Texture

- Each side has 8 to 1024 pixels, in powers of two: 8, 16, 32, 64 ... The sample uses one picture of 256 × 256 for everything.
- At most 256 colours. The add-on reduces them if there are more.
- Pixels are shown crisp unless the player turns smoothing on. Paint with hard edges, not with fine gradients.
- Leave two or three pixels of the same colour around each part of the picture, so that no neighbour shows at the seams.
- If parts of the picture are transparent, a pixel is either solid or clear. Soft transparency is possible, but with 8 or 32 colours only.
- The texture in the game has the name of the image in Blender. Names must be unique in the folder.

**Moving textures.** A material can show several pictures in turn, for blinking eyes for example. In the material properties, panel **Webfoot DS**, set the type to *Animated Bitmap*, set the frame rate and add the images. MemeBot's face shows one picture nine times and the picture with closed eyes once.

## Export

File > Export > Webfoot DS Model (.dss):

| Setting | Value |
|---|---|
| Export | *Active Collection*, with nothing in it but the character, and its [box](#the-box-around-a-person) if it is not Kit |
| Animation | *All Actions*: one file for each action, named after it |
| Bones per Vertex | 4 |
| Write Textures | On |
| Largest Texture | 256, or more if your picture is larger |

Every action in the Blender file that moves this skeleton is written. Delete old attempts first: in the Outliner, set the display mode to *Blender File*, open Actions, and delete them there.

## Replace Kit

Name the actions as in the table under [Clips](#clips) and export them to `game/actors/kit`. That is all: no Lua file, no change in `mod.xml`. This is what `detective_kit` does.

**Replace all seven files.** If one is missing, the original Kit appears for that movement.

This is Kit in her purple everyday clothes, the "Meet Outfit" in her trunk. Her other clothes are characters of their own: `KitOveralls`, `KitChristmas`, `KitSchool`, `KitStriped`, `KitYellow`, `KitBirthday`, `KitScooter`, `KitOrange`. To replace one of them, put your files into its folder with the names that are used there. `gamedata` shows them after `kit-extract ... --gamedata`.

## An outfit for the trunk

A new outfit does not replace anything. It is a character that Kit can choose:

**`game/Actors/Hello_Kit_Raincoat.lua`**

```lua
Actor_Anim_Names = { "Stand", "Walk", "Run", "Turn", "Reverse", "Sit", "Skip" }
Actor_Anim = {
    Stand_File = "Raincoat_stand.dss",
    Walk_File = "Raincoat_walk.dss",
    Run_File = "Raincoat_run.dss",
    Turn_File = "Raincoat_turn.dss",
    Reverse_File = "Raincoat_back.dss",
    Sit_File = "Raincoat_sit.dss",
    Skip_File = "Raincoat_skip.dss",
}
```

In `mod.xml`:

```xml
<outfit actor="Hello_Kit_Raincoat" name="Raincoat"/>
```

The files go to `game/actors/Hello_Kit_Raincoat`. Only `Stand` and `Walk` are really needed: `Run` and `Reverse` fall back to `Walk`, and `Turn` to `Stand`. `Sit` and `Skip` are used in two scenes, in the attic and in the front yard. Without them Kit stands there, as she does in most outfits of the game.

## A new person

The robot of Meme Plaza is a complete example: `source/memebot.blend`, and this file.

**`game/Actors/Meme_Plaza_Bot.lua`**

```lua
Actor_Anim_Names = { "Stand", "Walk", "Wave", "Dance" }
Actor_Anim = {
    Stand_File = "MemeBot_stand.dss",
    Walk_File = "MemeBot_walk.dss",
    Wave_File = "MemeBot_wave.dss",
    Dance_File = "MemeBot_dance.dss",
}
Actor = { Height = 1.2 }
```

- `Actor_Anim_Names` lists the clips. The first one is shown when the person appears.
- For each clip `X` there is an `X_File`.
- `Height` tells the camera how tall the person is. Kit, who is 1.40 metres tall, has 1.3, and this is also the value if you leave it out.

A script then puts him into a place and makes him talk:

```lua
function Area.OnLoad()
    ActorAddNamed3D("Meme_Plaza_Bot", "MemeBot", "Spawn_MemeBot")
end

function Area.MemeBot_OnTap()
    FaceActor3D("MemeBot", "Player")
    AnimLoop3D("MemeBot", "Wave")
    Dialog("<font=ArialBold>MemeBot:</font> Beep.")
    AnimLoop3D("MemeBot", "Stand")
end
```

The first name is the character, the second is what this one is called here, and the third is a spot in the place. So one character can appear several times: Meme Plaza has three chickens, and one of them is called "Pigeon". More about this is in [lua-scripting.md](lua-scripting.md#people).

**Kit herself can be anybody.** `--player Meme_Plaza_Bot` starts the game as the robot, which is a quick way to see all sides of a new character.

### The box around a person

A person needs a box around the body. Without it, Kit walks through the person, and a click with the mouse goes past.

1. Add a cube to the collection of the character and call it `?Collision`. The question mark hides it in the game. You can also call it `Collision` and tick *Not Drawn (?)* in Object Properties > Webfoot DS.
2. Let it stand on the ground around the body, without the arms. For a grown-up, 0.4 metres wide, 0.3 deep and as tall as the person is about right. MemeBot's is 0.54 × 0.34 × 1.24 metres. Apply the scale (Ctrl+A).
3. Do not give it an Armature modifier. It does not move with the clips: the box in the first clip of `Actor_Anim_Names` counts all the time.
4. Export all clips again.

Kit needs no box, and her outfits do not either.

### The people of the game

They can be used by name, without a file in your package. Some of them and their clips:

| Character | Clips |
|---|---|
| `AuntMillie` | Stand, Walk, WorkUpright |
| `Ruthie` | Stand, Walk, LookAround, Run, Sigh |
| `Stirling` | Stand, Walk, Draw |
| `Charlie`, `Roger`, `Walter`, `Chicken` | Stand, Walk |
| `UncleHendrick` | Stand |

All others are in the folder `Actors` of the game. Its Lua files are compiled, but `kit-mystery --area Attic --mod PATH --player NAME` shows any of them.

**A new clip for a person of the game cannot be shared.** Each clip holds the whole mesh, so the file would contain a model of the game. It is fine for a package that stays on your own computer. The same is true for imported and changed models.

## If something looks wrong

| What you see | Reason |
|---|---|
| Kit is lying down, or looks to the side | She has to look along +Y with Z up. Apply the rotation of mesh and skeleton. |
| Holes in hair or clothes | You are looking at a back face. Add a second face, or turn the normal round. |
| She jumps at every repeat | First and last frame are different, or the clip moves her over the floor |
| She changes back into the old Kit now and then | One of the seven files is missing |
| No smooth change between two clips | They were exported from different meshes or skeletons. `--check` says so. |
| A part has the wrong colour | Its texture coordinates reach over the edge of their part of the picture |
| Kit walks through a person, or a click on them does nothing | The [box](#the-box-around-a-person) is missing, or its name does not begin with `?` |
| Part of the body stays behind | Its vertices belong to no bone, or to a bone with Deform switched off |

`kit-mystery --check --mod PATH` reports missing files, missing clips, names that are too long, and clips with different meshes.

## Limits

| Thing | Limit |
|---|---|
| Clips for each character | 24 |
| Characters in one place | 48, with Kit |
| Frames in a clip | 255, which is 8.5 seconds |
| Length of a character's name; of a clip's name | 47; 23 characters |
| Texture | 1024 × 1024, 256 colours |
| Triangles for each material | 65,535 |

The model file is described in [model-format.md](model-format.md).
