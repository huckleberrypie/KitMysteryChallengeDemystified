# Webfoot model format (`.dss`)

A `.dss` file is a serialised scene graph. It holds named nodes, transform and
animation controllers, meshes, materials, spline paths and cameras. The game
loads it into C++ objects, and each node type byte selects one class.

The format is fully decoded. Every field in the 174 shipped models has a known
meaning, taken from the ARM9 code and tested against it (see
[Verification](#verification)). [Open questions](#open-questions) lists what is
left, which is behaviour outside the file format.

Function addresses such as `func_02028bbc` refer to `arm9.bin` (base
`0x02000000`). Addresses that start with `01ff` are in ITCM.

## Files

The ROM contains 174 models (`*.dss` in `Actors\`, `Areas\` and `Cameras\`).
The names of 5 of them were recovered later (see `docs/filesystem-pak.md`). They
used to be extracted under their CRC names:

```text
2DA06580  actors\kitoveralls\kitoveralls_walkbackwards.dss
5B91F529  actors\doorman\TicketTaker_walk.dss
901E0B68  actors\chicken\chicken_peck.dss
9B6F485E  actors\willpicking\Will_picking.dss
FEC915E6  actors\doorman\TicketTaker_stand.dss
```

The files in `models/` are copies of four of the 174 models:

```text
sample           archive entry                                 size     nodes
models/TEST_683  Actors/walter/walter_stand.dss                 61,249   72
models/TEST_848  areas/bedroom_charlies/bedroom_charlies.dss    75,357  238
models/TEST_693  areas/attic/attic.dss                         165,261  460
models/TEST_1661 areas/rogerstreet/rogerstreet.dss             208,761  621
```

Tools:

- `tools/view_webfoot.py` parses a model and writes an HTML viewer.
- `tools/parse_webfoot_model.py` checks models and prints or exports the node
  tree.
- `tools/webfoot_dss.py` writes models and textures.
- `kit-dstex` of the native client turns textures into PNG files and back, see
  `README.md`. `tools/dstex_to_png.py` and `tools/png_to_dstex.py` do the
  same in Python.
- `tools/blender_import_webfoot.py` is the Blender add-on, see
  `tools/INSTALL_BLENDER_ADDON.md`.

The add-on, `view_webfoot.py` and `webfoot_dss.py` are in the repository of the
[samples](../README.md#mods). The other scripts are not published.

## Conventions

- All values are little-endian.
- `fx` is a signed 32-bit fixed-point number with 12 fractional bits
  (`0x1000` = 1.0).
- `ref` is a node reference, described below.
- `name` is a `u8` length followed by that many ASCII characters, with no
  terminator.
- Times are in seconds. World space has Z up, and actors face +Y.
- Matrices are written for column vectors: `world = parent * local`.

## Header and references

```text
+0x00  u16 node_count      number of unique nodes
+0x02  ref root            always node 1, type 0x11, "Scene Root"
```

The root node starts at offset `0x02`. The file ends exactly after it.

The first use of a node ID also defines the node. Later uses are 2 bytes
(`func_02028bbc`):

```text
first use:  u16 id, u8 type, payload
later use:  u16 id
null:       u16 0
```

A payload can contain references, so the file is a depth-first dump of the
graph. IDs run from 1 to `node_count`. No shipped file has a null reference.

A node can be defined through any reference, not only through a child list. In
`coin_bounce.dss`, for example, `Bone01` is defined inside the mesh that uses it,
and the root's child list refers back to it.

A node can also have more than one user. Materials are shared often. Shapes are
shared in 9 areas, where 18 render nodes draw a shape that another node defines.
A renderer must therefore loop over render nodes, not over shapes.

## Node types

`func_020284e0` builds the table that maps the type byte to a class. The class
names are from the RTTI data in `arm9.bin`. "Count" and "files" refer to the 174
models.

```text
type  class (N7Webfoot...SceneNode)       count  files  payload
0x10  Group                                   0      0  name, children
0x11  Transform<Group>                     3422    174  name, children, transform
0x12  Render                               2707    173  name, children, transform, shape, material
0x13  Spline                                 10      3  name, children, transform, path
0x14  Helper                               1185    164  name, children, transform
0x20  ConstantTransformController          2911    174  matrix, inverse matrix
0x21  PRSTransformController                 38      6  position, rotation, scale refs
0x22  SequenceTransformController          3920    140  u32 fps, u8 count, matrix[count]
0x23  BillboardTransformController          110     10  fx offset[3]
0x24  UprightBillboardTransformController   452     21  fx offset[3]
0x30  ConstantPositionController             24      4  fx position[3]
0x31  XYZPositionController                  14      6  x, y, z value refs
0x32  PathPositionController                  0      0  see "Position"
0x40  ConstantRotationController              0      0  matrix, inverse matrix
0x41  EulerXYZRotationController             38      6  x, y, z value refs (radians)
0x50  ConstantScaleController                38      6  matrix, inverse matrix
0x60  ConstantValueController                39      6  fx value
0x61  BezierValueController                 117      6  u16 count, key[count] (24 bytes)
0x62  LinearValueController                   0      0  u16 count, key[count] (12 bytes)
0x70  PTNCMeshShape                        1506     25  static mesh, 16-byte vertices
0x71  PTNMeshShape                          888    123  static mesh, 12-byte vertices
0x72  PNCMeshShape                            0      0  static mesh, 12-byte vertices
0x73  PNMeshShape                           149    125  static mesh, 8-byte vertices
0x74  PTPhysiqueShape                       146    146  skinned mesh
0x75  AnimatedShape                           0      0  u32 fps, u16 count, shape refs
0x80  BezierPath                             10      3  u16 count, key[count] (52 bytes)
0x90  CompositeMaterial                     450    169  u16 count, material refs
0x91  ConstantColourMaterial               1287    163  u16 colour
0x92  BitmapMaterial                       1953    172  name, u32 DIF_AMB
0x93  DummyMaterial                          29      9  empty
0x94  AnimatedMaterial                        7      3  fx fps, fx time offset, u16 count, refs
0xA0  Camera                                107     25  transform ref, name, 4x4 fx projection
```

The mesh names list the vertex attributes: Position, Texture, Normal, Colour.

## Named nodes (`0x10`-`0x14`)

```text
name
u16  child_count
ref  child[child_count]
ref  extra[]              0x10: none        0x11, 0x14: transform
                          0x12: transform, shape, material
                          0x13: transform, path
```

The world matrix of a node is its parent's world matrix times its own transform
(`func_020370e8`). The game caches it for the time range in which it stays the
same.

### Marker characters in `0x12` names

`RenderSceneNode` reads the characters at the start of its name
(`func_0202c8d4`). The markers can be combined, and the order does not matter.

```text
mark  nodes  effect
?     333    clears the render flag (+0xB0): the node is not drawn
-     1412   clears the pick flag (+0xB1): rays and collision tests skip the node
^     455    none at run time
*     107    none at run time
```

A node whose flag is clear also blocks its children, because
`func_0202cbcc` (draw), `func_0202cc30` (ray) and `func_0202ce84` (collision)
return before they visit them.

`^` and `*` are notes from the exporter. All 107 `*` nodes use a `0x23`
controller, and 452 of the 455 `^` nodes use `0x24`.

### Names that the area code uses

- `Trap_*`: `func_0207aa7c` clears both flags of these 119 nodes when an area
  loads, then creates a trigger from the node's shape and the Lua table `Traps`.
- `Item_*`: an optional `^` in front is ignored (`func_0207a74c`).
- `Camera_Default`: gives the area its projection matrix and first view
  (`func_02078b64`).

In the models of people and animals, only nodes with `?` can be hit by rays:
`func_0207c088` clears the pick flag of all others. This is the box that stops
Kit and that a tap has to hit.

A node is visible if none of its ancestors, nor the node itself, has the `?`
marker or a name that starts with `Trap_`. Do not test for words such as
"collision": `-Ground (NO COLLISION)` on Roger Street is the visible ground.

## Matrix block

```text
+0x00  fx  m[9]           images of the X, Y and Z axes, 3 values each
+0x24  fx  translation[3]
+0x30  u32 flags
```

In column-vector terms, words 0-2 are column 0, words 3-5 column 1, words 6-8
column 2, and words 9-11 column 3.

The flags tell the engine which terms it can skip. They select one of 64
multiply routines (table at `0x0209223C`), and they do not change the result:

```text
bit 0  no scale          bit 1  no rotation          bit 2  no translation

flags  meaning                  count in 174 models
0      general matrix           0
1      rotation + translation   95,164
2      scale + translation      15,227
3      translation              13,284
5      rotation                 4,409
6      scale                    48
7      identity                 546
```

Types `0x20`, `0x40` and `0x50` store a matrix and then its **inverse**. The game
uses the second matrix wherever it needs an inverse world matrix, for example for
the view matrix and for skinning.

## Transform controllers

### `0x20` constant

`local` = the first matrix.

### `0x21` position, rotation, scale

`local = T * R * S`, built from the three references (`func_0202de98`). The
rotation and scale are `0x40`/`0x41` and `0x50` nodes. The files that use it are
Grace, the chickens (including `chicken_peck`) and the coin.

### `0x22` sequence

```text
+0x00  u32 fps            always 30
+0x04  u8  count          19 to 71
+0x05  matrix[count]
```

One sampled matrix per frame (`func_0202e3c8`):

```text
f     = time * fps
i     = int(f) % count
local = lerp(matrix[i], matrix[(i + 1) % count], f - int(f))
```

The interpolation is linear on all 12 numbers. There is no quaternion step. The
loop lasts `count / fps` seconds, and the last frame blends back to frame 0; the
constructor stores a copy of frame 0 after the last frame for that purpose.

In 3,688 of the 3,920 sequences the last frame already repeats the first one. The
game still plays it, so the pose holds for one frame at the loop point.

### `0x23` billboard, `0x24` upright billboard

The payload is an offset. It goes through the parent's world matrix. The
parent's rotation and scale are then replaced by axes that depend on the camera:

```text
axis   0x23 (func_0202d490)     0x24 (func_0202d6d8)
X      -camera right            normalize(-right.x, -right.y, 0)
Y      camera back              Z cross X
Z      camera up                (0, 0, 1)
```

"Back" points from the scene towards the viewer. If the camera's right axis is
vertical, `0x24` uses X = (1, 0, 0). These matrices cannot be baked; they must be
computed for each view.

## Position, rotation, scale

- **`0x30`**: a constant position.
- **`0x31`**: one value controller for each of x, y and z.
- **`0x40`**, **`0x50`**: a full matrix block and its inverse. A `0x50` matrix has
  all 9 terms, so it could hold a scale along rotated axes. The shipped ones do
  not.
- **`0x41`**: three angles in radians. The rotation is about X first, then Y, then
  Z: `R = Rz * Ry * Rx` (`func_0202fa90`).
- **`0x32`**: a position on one or more splines (`func_0202f374`):

```text
ref  parameter            value controller
u8   count
     count x { ref spline node (0x13), ref weight (value controller) }
```

The result is the weighted mean of the points on the splines. The game keeps
only 4 fractional bits of each weight and rounds the weighted sums down to
integers, so a blend of two splines moves in visible steps. With one active
spline the point is exact.

## Value controllers

Both animated types loop: `t = time mod (time of the last key)`. The last key
only marks the end.

**`0x61` Bezier** (`func_020302a8`), 24-byte keys, all `fx`:

```text
time, inverse_length, c3, c2, c1, c0

u     = (t - time) * inverse_length
value = ((c3 * u + c2) * u + c1) * u + c0
```

**`0x62` linear** (`func_0203054c`), 12-byte keys, all `fx`:

```text
time, slope, value0

value = value0 + (t - time) * slope
```

## `0x80` Bezier path

```text
u16  count                2 to 5
     count x 52-byte key: fx time, c3[3], c2[3], c1[3], c0[3]
```

This is a cubic curve, not a matrix array. The key size of 52 bytes is a
coincidence. The parameter is not a time; the caller supplies it.

```text
u     = (param - key[i].time) / (key[i + 1].time - key[i].time)
point = ((c3 * u + c2) * u + c1) * u + c0
```

A parameter past the last key returns the start point (`func_02035ac0`). The
spline node transforms the point by its own world matrix (`func_0202d134`).

## Static meshes (`0x70`-`0x73`)

```text
+0x00  u8  group_count    0 to 16
+0x01  fx  scale[3]
+0x0D  fx  translation[3]
+0x19  group[group_count]:
         u8  material index
         u16 vertex_count
         vertex[vertex_count]
```

Each group is a triangle list. A vertex is a list of GX command words:

```text
type  size  word 0  word 1    word 2  word 3
0x70  16    VTX_10  TEXCOORD  NORMAL  COLOR
0x71  12    VTX_10  TEXCOORD  NORMAL
0x72  12    VTX_10  NORMAL    COLOR
0x73   8    VTX_10  NORMAL
```

`position = VTX_10 * scale + translation`, in the space of the render node.

- `VTX_10`: three signed 10-bit fields, 1/64 units.
- `NORMAL`: three signed 10-bit fields, 1/512 units.
- `COLOR`: BGR555 (red in bits 0-4).
- `TEXCOORD`: S in the low half, T in the high half, both signed 16-bit. The game
  sets the texture matrix to `(width << 8, height << 8)`, so the normalised
  coordinate is simply `s16 / 256`. It can be negative or above 1.

Which words are sent depends on the material:

```text
type  with a bitmap material (0x92)     with a flat material (0x91, 0x93)
0x70  COLOR, TEXCOORD (no lighting)     NORMAL (lit)
0x71  NORMAL, TEXCOORD (lit)            NORMAL (lit)
0x72  NORMAL (lit)                      NORMAL (lit)
0x73  NORMAL (lit)                      NORMAL (lit)
```

The vertex colour of `0x70` is therefore baked lighting. It is only used with a
texture, and it replaces the normal. With a flat material the vertex colour is
ignored. No shipped material requests the colour of a `0x72` vertex.

## Skinned mesh (`0x74`)

```text
+0x00  fx  translation[3]     note: before the scale, unlike 0x70-0x73
+0x0C  fx  scale[3]           the same on all three axes in every file
+0x18  u8  bone_count
       bone[bone_count]:
         ref bone node
         u16 count
         count x 20-byte record: s32 index, fx X, Y, Z, W
       u16 vertex_count
       u16 uv_count
       u32 texcoord[uv_count]
       u8  group_count
       group[group_count]:
         u8  material index
         u16 triangle_count
         triangle_count x { u16 v0, v1, v2, u16 uv0, uv1, uv2 }
```

`X`, `Y` and `Z` are a bone-space position that is already multiplied by the
weight. `W` is `weight / scale`, so the sum of `W * scale` for a vertex is 1.
`index >= 0` starts a vertex; `index < 0` adds to vertex `~index`.

For each record (`func_020347f8`):

```text
M = inverse(world of the render node) * world of the bone
v = M.rotation * (X, Y, Z) + (M.translation - translation) * W

position = v * scale + translation
```

The result is packed to `VTX_10`, so positions are rounded down to 1/64 of the
scale.

**The file has no normals.** Each frame the game adds up the cross products
`(b - a) x (c - a)` of the triangles around each vertex and normalises the sum.
It uses the positions before they are packed. The result is smooth shading.

The game can share one skin buffer between the animation files of an actor
(`func_02034658`). This saves memory and has no effect on the picture. It adjusts
for the different scales of the files, but it requires the same mesh and the same
bones in the same order.

## Animated shape (`0x75`)

`shape = shapes[int(time * fps)]`. The animation plays once and then draws
nothing (`func_02035834`). The class has a loop flag, but it is not in the file
and the constructor does not set it.

## Materials

The third reference of a `0x12` node. A geometry group supplies an index.

- **`0x90` composite** (`func_02035e74`): uses entry `index % count`, and passes
  the same index on to it. Composites can be nested; 59 entries in the shipped
  files are. In 50 groups the index is not below `count`, so the modulo matters.
- **`0x94` animated** (`func_0203614c`): uses entry
  `int((time + offset) * fps) % count`. The index of the group does **not** select
  the entry. Note that `fps` is `fx` here, but an integer in `0x22` and `0x75`.
- **`0x92` bitmap**: a `.dstex` name and the 32-bit value for the GX `DIF_AMB`
  register. The low half is the diffuse colour and the high half is the ambient
  colour, both BGR555. The usual value, `0x4A52CA52`, is 18/31 grey for both. Bit
  15 (set vertex colour) has no visible effect here.
- **`0x91` flat colour**: the diffuse colour. The ambient colour is black.
- **`0x93` debug**: takes the next of 8 bright colours from a table at
  `0x02092354`. The counter runs from boot, so the colour depends on what was
  loaded before.

## Render state and lighting

Every material uses `POLYGON_ATTR = 0x001F0881`: light 0, modulate, **front faces
only**, opaque alpha, depth writes for translucent pixels, polygon ID 0. Front
faces are counter-clockwise.

`DISP3DCNT` is `0x0019`: textures, alpha blending and anti-aliasing on. There is
no fog, no edge marking and no alpha test. Texture parameters are repeat in S and
T with no mirroring. The DS does not filter textures.

Nothing is left out because it is hidden or outside the view. `func_0202cbcc`
sends every node that has its render flag, with all its children. The game never
uses the box test of the GX: no code refers to `BOX_TEST` (0x040005C0) or to the
register with its result, `GXSTAT` (0x04000600). The GX itself drops back faces
and what lies outside the view. The native client does leave out meshes outside
the view (`gfx_in_view` in `src/gfx.c`). The picture is the same.

There is one white light, and it always shines along the view direction
(`func_0202c218`). For a node without scale:

```text
level  = max(0, dot(normal, camera back))
colour = clamp(diffuse * level + ambient)
```

The game rotates the light into node space before it sends it, and the GX then
applies the node's matrix to both the light and the normal. For a scaled node the
level is therefore multiplied by a power of the scale. `lightVector()` in the
viewer reproduces this.

## Camera (`0xA0`)

```text
ref  transform
name
fx   projection[16]       standard perspective matrix, ready for the GX
```

The view matrix is the inverse of the node's world matrix: the camera looks along
its -Z axis with +Y up. The projection is for the 256x192 screen (4:3).

`Camera_Default` is only a starting value; the follow camera takes over. In 13 of
the 25 files it is a placeholder at the origin. The other cameras are used for
cutscenes and are placed exactly.

## Textures (`.dstex`)

```text
+0x00  u8   format
+0x01  u16  width
+0x03  u16  height
+0x05  u16  palette_count             not in format 7
+0x07  u16  palette[palette_count]    BGR555, not in format 7
...    pixels, row by row from the top
```

```text
format  files  name        pixels
1       5      A3I5        8 bits: index in bits 0-4, alpha in bits 5-7
2       140    4-colour    2 bits, low bits first
3       796    16-colour   4 bits, low nibble first
4       432    256-colour  8 bits
6       18     A5I3        8 bits: index in bits 0-2, alpha in bits 3-7
7       0      direct      16 bits: BGR555, bit 15 is the GX alpha bit
```

Transparency in formats 2, 3 and 4 concerns **colour index 0 only**. The loader
(`func_0202af20`) makes it transparent if bit 15 of palette entry 0 is clear. Bit
15 of the other entries is not read. 323 textures use this.

A texture name has no folder. The loader sets the current directory to
`Actors\<name>\` or `Areas\<name>\` and opens the texture there, so the same name
can be a different picture in another folder. Look in the model's own folder.
All 1,953 texture references resolve that way. `roger_clothes.dstex` (CRC
`3CE6BA91`) used to be extracted as `areas\hendrick_nomoretasks\overhang02.dstex`,
which has the same CRC-32. The entry's place in the sorted archive table shows that
`actors\roger\roger_clothes.dstex` is the right name. The name list now uses it
(see "Corrected name" in `docs/filesystem-pak.md`).

## Review of the earlier documentation and viewer

These are the errors that this review found. All of them are corrected in this
file and in `tools/view_webfoot.py`.

Wrong or missing in the document:

| Topic | Before | Correct |
|---|---|---|
| Class names | not confirmed | known for all 32 types |
| Matrix "extra word" | unknown | flags for skipped terms |
| Second matrix of `0x20` | unknown | inverse of the first |
| `0x80` | array of transforms | Bezier path; its 25 keys were counted as matrices with extra word 0 |
| `0x40`, `0x50` | transform nodes | rotation and scale parts of `0x21` |
| `0x21`, `0x31`, `0x41` | "3 references" | position, rotation and scale controllers |
| `0x23`, `0x24` | 12 raw bytes | billboards |
| `0x60`, `0x61`, `0x62` | raw records | constant, cubic and linear curves |
| `0x92` metadata | unknown colour data | `DIF_AMB` register value |
| `0x94` | "treated like `0x90`" | animated by time |
| `0xA0` | 64 raw bytes | camera with a projection matrix |
| `0x74` normals | not mentioned | computed at run time |
| Palette bit 15 | marks each opaque colour | only entry 0 is tested |

Wrong or missing in the viewer:

| Problem | Effect |
|---|---|
| `0x21` controllers were ignored | Grace, the chickens and the coin collapsed or did not move |
| `0x23` and `0x24` were plain translations | 562 billboards did not face the camera |
| It drew shapes, not render nodes | 18 instances (250 triangles) were missing in 9 areas |
| `0x22` had no interpolation and dropped the last frame | animation in steps; loops one frame short in 136 files |
| No index modulo, no nested materials | wrong or missing textures |
| `0x94` was indexed by group | animated textures did not play |
| `DIF_AMB`, stored normals and the game's light were not used | flat shading from an invented light |
| Vertex colour was multiplied with flat materials | flat parts of `0x70` meshes had the wrong colour |
| A3I5 and A5I3 used the whole byte as the palette index | all 23 textures of these formats were wrong |
| Alpha was only a cut-off | no translucent glass or light rays |
| Back faces were drawn | walls hid the inside of rooms |
| Nodes were hidden by words in their name | 125 hidden nodes were shown, and 2 visible ones were not |
| Texture names were resolved globally | a model could get another model's texture |
| Cameras were ignored | the game's views could not be shown |
| `0x32`, `0x62`, `0x72`, `0x75` could not be parsed | none in shipped files |
| Bilinear texture filter | blurred textures; the DS shows hard pixels |

## Verification

The game's own loader and renderer were run from `arm9.bin` in a CPU emulator
(unicorn). The GX commands that they wrote were compared with the output of
`view_webfoot.py`. The comparison covered all 174 models, each at 4 times and 4
camera positions.

- Draw order, polygon attributes, textures, material colours, texture
  coordinates, vertex colours, static positions and static normals: no
  difference in 2.6 million values.
- World matrices (29,724): at most 0.009 in the rotation part and 0.004 in the
  translation. This is the rounding of the game's fixed-point arithmetic.
- Skinned positions (678,552): 99.97% within one `VTX_10` step (1/64 of the
  mesh's scale), and none more than two steps away.
- Skinned normals: 99.96% within 0.05. The others belong to vertices whose
  triangles are nearly degenerate.
- The types that do not occur in shipped files (`0x10`, `0x32`, `0x40`, `0x62`,
  `0x72`, `0x75`) were tested the same way with a synthetic file.

Further checks on the 174 files: each one parses to its exact end; matrix times
second matrix is the identity for all `0x20` and `0x50` nodes; the flags never
contradict the matrix; and every Bezier segment ends where the next one starts.

The picture itself was checked by eye, not against a DS or a DS emulator.

## Writing files

What the shipped files have in common, beyond what the loader checks. The writer
in `tools/webfoot_dss.py` follows these rules.

- **IDs** count up from 1 in the order in which nodes are first used.
- **Matrix flags**: every flag that applies is set.
- **Sequences**: all `0x22` controllers of a file have the same frame count. It is
  a `u8`, so 255 is the limit.
- **Static grid**: `scale` is the mesh's size on each axis divided by 1023/64, but
  at least 1/16. `translation` is the centre plus half a step.
- **Skin bounds**: `translation` is the centre of the box around all animation
  frames. `scale * 8` is 2.5 times the largest half side of that box.
- **Normals**: +1 is stored as 510 and -1 as -511.
- **Flat colours** (`0x91`) have bit 15 set.
- **Palettes**: opaque entries have bit 15 set. The transparent entry 0 is
  `0x0000`.
- **Texture sides** are powers of two from 8 to 512, with 65,536 pixels at most.
- **Skeletons** come from 3ds Max: a bone points along its X axis.
- A skinned vertex can have several records for the same bone. They add up.

The bind pose of a skinned mesh is not in the file. It can be recovered, because
all bones of a vertex put it in the same place in that pose, and only there. The
add-on solves for it (`recover_bind_pose`); the bones of a vertex then agree to
0.4 mm in the median model and to 2.4 mm in the worst one.

How the writer and the add-on were tested:

- Parsing and writing gives all 174 models back byte for byte.
- All 174 models were imported into Blender and exported again. Static vertices
  move by at most 0.6 mm and skinned vertices by at most 2.3 mm. All 1,573
  textures are byte-identical.
- The game's loader and renderer, run as described above, accept all of these
  exports and draw them as the viewer expects. The same holds for a character and
  an area that were made from scratch, and for the shared skin buffer.
- Blender renders of 20 views agree with the viewer, apart from edges and
  translucent surfaces.

No exported file has been run on a DS or in a DS emulator.

## Remaining differences in the viewer

- **Order of translucent polygons.** The DS sorts them by their Y position on the
  screen. The viewer draws them in file order. This is visible only where two
  translucent surfaces overlap.
- **Colour precision.** The DS works with 5 or 6 bits per channel.
- **`0x73` mesh with a bitmap.** Two shipped nodes have this. The mesh has no
  texture coordinates, so the DS uses those of the previous mesh. The viewer uses
  (0, 0).
- **`0x93` colours** start at the first table entry for each model.
- **Game state** is not simulated: scripts that show, hide or move nodes, the
  follow camera, and the area's clear colour (`LuaVar.AreaClearRed3D` and so on).

## Open questions

- The colours that `ItemMaterialSceneNode` uses to highlight `Item_*` nodes. The
  game adds this material at run time (`func_0207a95c`); it is not in the files.

## Usage

```bash
# View a model; the page opens in the browser
python tools/view_webfoot.py AGWebfoot_unpacked/areas/attic/attic.dss

# One HTML file for each model in a folder
python tools/view_webfoot.py AGWebfoot_unpacked/Actors/walter -o views --no-open

# Check every model
python tools/parse_webfoot_model.py AGWebfoot_unpacked

# Print the node tree, or export the node tables
python tools/parse_webfoot_model.py models/TEST_683 --tree
python tools/parse_webfoot_model.py models/TEST_683 models/TEST_848 -j models_parsed.json
```

In the viewer, `C` steps through the scene cameras, `T` shows the hidden nodes and
splines, and the space bar pauses. The start state can be set in the address, for
example `attic.dss.html#cam=Camera_Mys1Begin&t=0.5&pause`.
