# Interface files

Every menu, panel and hint of the client is described in this folder. You can change texts, layout, colours and behaviour without compiling anything: edit a file, then press **F5** in the running game. The key works if the game was started with `zig build run`, `--dev` or `--devtilde`.

If a file has a mistake, the game keeps the version it had and shows the file and line at the top of the window. `kit-mystery --check` (or `zig build check`) reads all files and reports mistakes without opening a window.

| File | Contents |
|---|---|
| `theme.xml` | Fonts, colours, skins (backgrounds such as `paper` and `panel`), the shadow under the characters, the zoom of the closer look, how near and how high the camera behind Kit may go, and how fast it moves back out |
| `widgets.xml` | Templates such as `<menu-item>` and `<choice>`, and functions that all screens can use |
| `screens/*.xml` | One file per screen. The file name is the screen's name. |
| `texts.xml` | New wording for texts of the original game, for example those about the Touch Screen |
| `sounds.xml` | Songs, instruments and sounds: which file, how fast, where it loops. Explained in the file, and in [docs/sound-format.md](../docs/sound-format.md). In a package, it adds [songs](../docs/modding-guide.md#songs-of-your-own). |
| `achievements.xml`, `achievements/` | The achievements and when each is earned; their pictures. See [docs/achievements.md](../docs/achievements.md). |
| `patches.lua` | Fixes for bugs in the original scripts, and one rule for the mysteries of packages. The format is explained in the file. It is read when the program starts, not with F5. |
| `demystified_logo.svg` | The logo on the title screen, see `screens/intro.xml` |
| `mystery.svg` | The picture for mysteries of packages that have none |
| `kit-*.png` | The icons of the three programs, see [README.md](../README.md#icons) |
| `fonts/` | TrueType fonts with their licences |

The build copies this folder to `zig-out/bin/ui`, beside the program, and the game reads that copy. **Make your changes here, not in the copy:** the next build replaces changed files there. Start the game with `zig build run` while you work on these files. It then reads this folder directly, so F5 shows every change. `--ui DIR` does the same for any other folder.

Packages can bring screens, texts, colours and templates of their own, which lie over these files. See the [modding guide](../docs/modding-guide.md#texts-screens-and-sounds).

If you remove or rename a screen here, delete the old file in `zig-out/bin/ui/screens` as well. The build only adds and replaces files.

## A complete screen

Save this as `screens/shop.xml` and it answers for the movie `Shop`, which a script opens with `FlashShow("Shop")`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<screen movie="Shop" min-height="720" on-back="back_to_area()">
  <script>
    prices = { { "Ribbon", 5 }, { "Seeds", 15 }, { "Book", 50 } }
    function buy(p) ItemTake("Item_Money", p[2])  back_to_area() end
  </script>
  <side-menu title="General store" reach="0.6" line="500" top="210" wide="420">
    <menu-item each="p in prices" text="{p[1]}" note="{p[2]} cents"
               off="{p[2] > money()}" on-click="buy(p)"/>
    <menu-item text="LEAVE" on-click="ui.back()"/>
  </side-menu>
  <menu-hints/>
</screen>
```

To see it, run `kit-mystery --area Attic --auto "skip:120 eval:FlashShow('Shop') wait:60 shot:shop.png"`, which saves a picture.

- `movie` says which `.sdf` movies the screen replaces. `*` at the end stands for anything, and the longest match wins: `SpendMoney_*` answers for the nine cards, `SpendMoney` for the piggy bank. `placeholder.xml` has `movie="*"` and catches the rest.
- A screen without `movie` is opened by others, for example `ui.open('pause')`.
- `MainGame` is special: its screen, `hud.xml`, is drawn while Kit walks around.
- `min-height` lets the screen grow with the option "Interface size", see [Interface size](#interface-size).

## Texts of the original game

The game's own files stay as they are. `texts.xml` says which parts of their texts are shown differently, in conversations, notes, the clue book and on every screen:

```xml
<replace>
  <was>drag an egg into the basket using the stylus.</was>
  <now>drag an egg into the basket.</now>
</replace>
<name of="PencilTapMe">Pencil</name>
```

- `<was>` is a part of an original text, as short as you like. Spaces and line breaks do not have to match. The first `<replace>` that fits is used.
- Write both in `<![CDATA[ ... ]]>` if they contain the game's `<font=...>` markup.
- `<now>` can contain Lua in braces, as described below. `press {button('inventory')}` shows "press I", or "press" and the picture of the left shoulder button, whichever the player uses. The line changes at once if the player switches between keyboard and controller. `{pad and '...' or '...'}` gives controller players a different wording.
- `<name>` is what the game calls a thing when Kit stands in front of it. `of` is its name in the scripts.
- `<window title="...">` is the name in the title bar of the window.
- `<leftovers>` lists words such as "stylus". `zig build check` reports every text of the scripts that still has one after the replacements, except those listed in `except`. It also reports entries that no script contains.

## Lua in the files

| Where | What |
|---|---|
| `text="Mystery {n}"` | Expressions in braces become part of the value. If the braces are the whole value, it keeps its type. |
| `if="n > 2"` | The element exists only if this is true. 0, `false` and an empty text count as false. |
| `each="item in list"` | Repeats the element. Also `each="i, item in list"` and `each="i in 5"`. |
| `on-click="..."` | Statements that run when it happens |
| `<script>` | Runs once when the screen opens. Its variables and functions belong to this screen. |

XML does not allow `<` inside a value. Turn the comparison round (`5 > n`) or write `&lt;`. In a `<script>`, use `<![CDATA[ ... ]]>` as the shipped screens do.

Values in braces are worked out again in every frame, 60 times a second, and on a small console that adds up. If a repeated element needs a longer calculation, do it once in a function of the `<script>` and let the attributes read the result. `chicken-coop.xml` does this with its eggs: `visible(e)` puts `left`, `top` and `size` into the egg. Numbers and colors without braces cost next to nothing.

The game's own variables and functions can be used directly, for example `LuaVar.Item_Money`. A new variable stays in the screen. To replace a global of the game, write `_G.Dialogs = {}`.

## Elements

| Element | Purpose |
|---|---|
| `box` | Children lie on top of each other, each at its own position |
| `column`, `row`, `grid` | Children one below the other, side by side, or in `columns="3"`. `gap` sets the distance (`gap="10 6"`: rows, columns). |
| `scroll` | A column that can be scrolled. One per screen. `start="end"` begins at the bottom. |
| `item` | Can have the focus and be chosen with mouse, keyboard or gamepad. Inside it, `focused` is true while it has the focus. |
| `zone` | An area that reacts to the mouse only, for example the two halves of a `<choice>` |
| `text` | `font`, `size`, `color`, `shadow="true"`. `wrap="true"` breaks lines, also inside a word that is wider than the line, and understands the scripts' `<font=...>` markup. `reveal="12"` shows the first 12 characters. |
| `image` | `src="menus/Trunk.tbf#4"` is picture 4 of an original file, `src="logo.png"` a file in this folder, which can also be a `.dstex` texture (`kit-dstex` makes them from PNG files). `src="logo.svg#200"` is an SVG file, drawn 200 pixels high; `#{sharp(500)}` is right for a height of 500 units. Drop shadows (from Inkscape, for example) work on single shapes, not on groups; the log names a file with a filter that cannot be shown. The small pictures in `AdvancedSprites` have names: `src="AdvancedSprites/chickencoop.bin#Egg"`, or `#Egg.Break` for one of its animations. A colour tints the picture. Pictures are kept in memory up to 4 MB. Above that, those not shown for two seconds are read again when they are needed. |
| `actor` | A character, standing in the element with its shadow: `<actor type="Kit" clip="Stand" turn="0"/>`. `type` is a folder of `Actors`, `clip` one of its animations, `turn` the direction in turns (0: towards the player). See `trunk.xml`. |
| `fill` | A rectangle in one `color`, or `from` one `to` another (`direction="down"` or to the right) |
| `frame`, `triangle` | An outline with `thickness`; a triangle with `point="left"`, `right`, `up` or `down` |
| `graph` | Bars side by side, for the profiler: `<graph levels="{...}" color="gold" to="red"/>`. Each letter of `levels` is one bar, from a space (nothing) to `~` (as high as the element). `color` is for low bars, `to` for high ones. |
| `group` | Has no effect of its own. Gives several elements one `if` or `each`. |
| `on` | A direct child of `<screen>`: `<on key="log" if="..." do="..."/>`. Keys: `menu`, `back`, `journal`, `inventory`, `map`, `log`, `solve`, `look`, `advance` (Enter, Space, E or the A button: goes on in a conversation). |
| `backdrop` | The place behind a menu: `model`, `camera`, `hide` (nodes whose names begin like this), and the camera's position `eye` and target `at`. `enter-eye` and `enter-at` say where it comes from. `blur="14"` makes the place blurred, 0 or nothing sharp; it changes smoothly from one screen to the next. Without this element, the last place stays. |

## Position and size

A screen is `H` units high and `W` units wide. At the normal interface size `H` is 1080, and `W` is 1920 at 16:9. `50%` is half of the parent.

| Attribute | Meaning |
|---|---|
| `x`, `y`, `right`, `bottom` | Distance from the parent's edges. Both `x` and `right` stretch the element. In a column, `y` is extra space above the element; in a row, `x` is extra space before it. |
| `width`, `height`, `min-width`, `max-width`, `min-height`, `max-height` | Size. `width="fit"` makes a box as wide as its contents. |
| `align`, `valign` | `left`, `center`, `right`; `top`, `middle`, `bottom` |
| `padding` | Inner margin: `"10"`, `"10 20"` or `"top right bottom left"` |
| `grow` | Share of the space that is left in a row or column |
| `pivot`, `keep` | `pivot="0.5 0"` places the element by the middle of its top edge. `keep="60 20 112 20"` holds it that far inside its parent. |

If nothing is given, an element is as wide as its parent and as high as its contents. Texts and rows are as wide as their contents. `fill`, `frame`, `zone` and `scroll` are as high as their parent. In a column, row or grid, a `fill` or `frame` without a height is a background and takes no room.

An `image` with `scale="inside"` is as large as its place allows and keeps its proportions. With only a `height`, `width="fit"` does the same.

The question screen reads each question's `_Background` field to show the original illustration for Mystery 6's paper route (`PaperRoute1` to `PaperRoute4`), baseball (`Baseball`), coloured books (`Musicals`) and skates (`Skates`) puzzles. The picture and answer panel are centered vertically together, so short prompts keep the illustration aligned with the answers.

Every element can have a `skin` and an `opacity` from 0 to 1. A colour is a name from the theme or `#rrggbb` or `#rrggbbaa`. `gold/0.5` is half transparent and `gold*0.6` is darker.

### Interface size

With the option "Interface size" everything is drawn larger, so fewer units fit into the window:

| Interface size | `H` | `W` at 16:9 |
|---|---|---|
| 100 % | 1080 | 1920 |
| 115 % | 939 | 1670 |
| 130 % | 831 | 1477 |
| 150 % | 720 | 1280 |

- **A screen takes part if it says how low it can be:** `<screen min-height="720">`. It never gets fewer units than that. Without `min-height`, a screen always has 1080 units and looks the same at every size.
- **`W` is never made smaller than 1280.** In a 4:3 window, 150 % therefore gives 1280 x 960 units, the same as 112.5 %.
- **Use `W` and `H` for places and sizes**, not 1920 and 1080. `squeeze(100, 40)` is 100 at 1080 units and 40 at 720. `low()` is true below 900, for things that have to be left out there.
- **Put lists into a `<scroll>`.** `<side-menu>`, `<sheet>`, `<story>` and `<report>` adapt by themselves.

To test a screen, start the game with `--size 1280x720 --ui-scale 150` and use the test step `fits:NAME`.

## Behaviour

| Attribute | On | Meaning |
|---|---|---|
| `on-click` | `item`, `zone` | Chosen by mouse, Enter or the A button |
| `on-left`, `on-right` | `item` | Left and right while it has the focus. Otherwise these keys move the focus, or change the page. |
| `on-drag` | `zone` | Mouse button held down. `u` is the position from 0 to 1. |
| `disabled`, `autofocus`, `id` | `item` | Cannot be chosen; has the focus at first; name for `ui.focus` |
| `on-open`, `on-back` | `screen` | When it opens; for Esc and `ui.back()` |
| `ready-in="BackYard"` | `screen` | The places, with spaces between them, where Kit can open this screen. While one of them loads, the screen is built once without being shown, so that its pictures and letters are there and nothing stops when it opens. Its `<script>` runs for this too, but `on-open` does not. So whatever changes the game belongs into `on-open`, as in `chicken-coop.xml`. |
| `ready-music="0"` | `screen` | Together with `ready-in`: the number of the song that begins when this screen opens. It is loaded with the place as well. |
| `on-tick` | `screen` | Runs 30 times a second, before keys and clicks are handled. For small games, see `chicken-coop.xml`. |
| `on-type` | `screen` | A letter was typed. It is in `char`, Backspace is `"\b"`. Runs once for each letter. Letters then no longer move the focus. |
| `typing` | `screen` | Condition for `on-type`: whether the screen takes text at the moment. A console opens its keyboard with it. Without this attribute, a screen with `on-type` always takes text. |
| `tabs="4"` | `screen` | The screen has pages. `tab` is the current one, from 1. The Tab key changes it. |

## Functions and data

| Name | Meaning |
|---|---|
| `ui.finish(next)` | Ends the movie. `next` becomes `LuaVar.StateNext`. |
| `ui.open(name)`, `ui.close()` | Opens a screen above the current one, which pauses the area; closes it again |
| `ui.leave(next)` | Closes the screen if it was opened with `ui.open`, otherwise the same as `ui.finish` |
| `ui.back()` | The same as Esc |
| `ui.call("InventoryShow()")` | Closes the menus and runs a function of the game, if Kit is free to act |
| `ui.visit(area, entry, mystery)` | Goes to any place. `mystery` is a number from 1 to 6, or the id of a package. Saving is off until `ui.saving(true)`, which the main menu calls. |
| `ui.focus(id)`, `ui.toast(text)`, `ui.quit()` | Moves the focus; shows a short message; ends the program |
| `ui.keyboard()`, `ui.keyboard(true)` | Whether the system has a keyboard on the screen, as consoles do; opens it again after the player has closed it |
| `ui.icon("buttons/xbox/s.svg")` | A letter that is shown as this SVG file in any text, as high as the line. It gets a thin light edge, so that it can be seen on a dark ground. |
| `ui.picture("THQ.png")` | Whether this picture is there and can be shown, its width and its height. For pictures that need not be there, or of any shape. |
| `ui.resolutions(kind)` | The sizes to choose from, such as `"1280 x 720"`, for a window (0), borderless (1) or exclusive full screen (2), and which of them is set, from 0 |
| `ui.capture(f)`, `ui.log()` | Runs `f` and returns the notes it would have shown; returns all past conversations |
| `ui.layered()`, `ui.areas`, `movie` | Whether the running area is behind the screen; names of all areas; name of the current movie |
| `ui.forget_place()` | A new case does not start where the last one stopped |
| `ui.mods()`, `ui.mods_folder()` | The packages, each with `id`, `name`, `version`, `author`, `license`, `about`, `on`, `used`, `fine`, `why` and `note`; the folder in which they are |
| `ui.use_mods("one two")` | Switches these packages on, in this order, and all others off. The game begins again. |
| `ui.places`, `ui.outfits` | The places of packages, by name in small letters: title, picture, `free` (in the list of Free Play) and `secret` (a new place of a mystery: in no list); their outfits: actor, name and `flag`. See `widgets.xml` and `trunk.xml`. |
| `ui.cases` | The mysteries of packages, each with `id`, `title`, `picture`, `area`, `entry`, `player`, `author`, `about`, `proofs`, `slot` and `pages` (each with `picture` and `text`) |
| `ui.case_state(id)`, `ui.case_forget(id)` | `"new"`, `"begun"` or `"solved"`; deletes the save of this mystery |
| `ui.go_home()` | Goes on in the front yard, if the place in the notebook belongs to a package that is not there |
| `ui.save_path(slot)`, `ui.play_unsaved()` | The file of a save slot, or the folder if `slot` is left out; from now on, a save that fails no longer stops the game. `hud.unsaved` is true until all files can be written again. |
| `opt` | The options: `controls` (`MODERN_BUTTONS`, `MODERN_CLICKS` or `CLASSIC`), `mouse_speed` (1 to 10), `text_speed`, `highlight`, `hints`, `fullscreen` (`WINDOW`, `BORDERLESS` or `EXCLUSIVE`), `window_w`, `window_h`, `screen_w`, `screen_h` (0: as the desktop), `antialias` (0 off, 1 FXAA, 2 MSAA), `vsync`, `ui_scale` (size of the interface in percent, from 100), `smooth_tex`, `fps`, `music`, `sound` (0 to 7), `smooth_sound`. Setting one takes effect at once and is remembered. |
| `pad` | `false` while the keyboard or the mouse is used, otherwise the kind of controller: `"xbox"`, `"playstation"` or `"nintendo"` |
| `controller` | The kind of the connected controller, also while the keyboard is used. It is the name of a folder in `buttons/`. |
| `system` | What this system has: `window` (sizes and kinds of full screen to choose from, and anti-aliasing), `mouse` (with a keyboard; without, the prompts always show controller buttons) and `corners` (the corners of a touch pad count as L2, R2, L3 and R3). On a PC the first two are `true`, on a PS Vita only the last. |
| `pointer` | The mouse: `x`, `y` in the units of the screen, `down` while the button is held, `pressed` in the tick in which it went down |
| `stick` | The direction that is held with the left stick, the D-pad or the keys: `x` to the right and `y` downwards, from -1 to 1, and `run`. `look` is the right stick, or the mouse while its right button is held: sideways, for `on-tick`. |
| `W`, `H`, `PIXELS`, `time`, `focus` | Size of the screen in units, see [Interface size](#interface-size); how many pixels a unit has; seconds since the screen opened; number of the focused item, from 1 |
| `hud`, `dialog`, `toasts`, `title` | State of the running area, see `hud.xml`. `hud.visiting` is true in Free Play and after a start with `--area`: nothing is saved. `hud.anywhere` is true after `--area` and the command `area`: Free Play lists every place then. |
| `ui.achievements` | The achievements in their order, each with `id`, `name`, `text`, `grade`, `icon` and, once it is earned, `date`. Also by `id`: `ui.achievements["nancy-knew"].date`. |
| `achieved` | Only in `achieved.xml`: the one that the notice is about, and `seconds`, how long it stays |
| `console` | The console in the game: `lines`, `line`, `open`, `up`, see `console.xml` |
| `profile` | The numbers of the profiler, only in `profiler.xml`. Times in ms: `frame`, `p99`, `longest`, `work` (processor), `gpu_work` (-1: not known), `read_ms`. Lists of `{ name, value }`: `cpu`, `gpu`, `memory` (in MB). For `<graph>`: `frames`, `busy`, and `high`, the ms of a full bar. Also `fps`, `slow`, `load` and `sound` (1 is one core, -1: not known), `draws`, `triangles`, `textures`, `allocations`, `reads`, `read` and `written` (bytes), `place`, `story`, `file`. |

**Sounds.** `SoundPlay(Sounds.money)` and `MusicPlay(Music.Menu)` work in every file, like all commands of the scripts. A click, Enter or A in a menu makes the sound of `<tap>` in `sounds.xml` by itself.

Requests such as `ui.finish` are carried out after the handler has ended.

`widgets.xml` adds:

| Name | Meaning |
|---|---|
| `button("solve")` | What to press for an action on the device in use, for example "T" or the picture of the left stick |
| `CONTROLS` | All actions with their key, the picture of the controller button and a description. The prompts and the Controls page of the options use this list. It only names the buttons; `src/main.c` connects them. |
| `yes(flag)`, `clamp(v, low, high)` | Whether a flag of the scripts is set; a number kept between two others |
| `sharp(units)` | How many pixels high to draw an SVG file that is shown this many units high, in steps from 128 to 2048. More pixels than needed only cost time and memory, a drop shadow above all. |
| `squeeze(roomy, tight)`, `low()` | For the interface size: a number between `roomy` (`H` is 1080) and `tight` (`H` is 720); whether `H` is less than 900 |
| `back_to_area()`, `place_title(name)`, `place_picture(name)`, `PLACES` | Ends a screen that was opened from an area; name of a place; its picture on the map, and the number of it if it is one of the original; the list of both. The spots on the pictures are in `map.xml`. |
| `CASES`, `case_name(n)`, `case_picture(n)`, `ending_picture(n)` | The six cases, their names and paintings. `n` can also be the id of a package. |
| `user_case(id)` | The mystery of this package from `ui.cases`, or `nil`. Without `id`: the one that is played at the moment. |
| `open_user_case(case)` | Begins a mystery of `ui.cases`, goes on with it, or shows its ending if it is solved |
| `free_play()`, `free_places()`, `all_solved()` | Whether Free Play is open; the places in its list; whether a notebook has all six mysteries solved |
| `fit_width(picture, width, height)` | How wide this picture may be to fit into this space without being stretched |
| `score("CoinsFound")` | A counter of the scripts, here `LuaVar.Number_CoinsFound` |
| `split_speech(text)` | Speaker and words of a line from the dialog files |
| `storybook(pages, after)`, `story_page(picture, line)` | Paintings with lines to be read one after the other, for `<story>`; `after` runs at the end |
| `failed_slot()` | The save slot that made trouble last, see `failure.xml`: 1 to 3 is a notebook, 0 the file with the volumes and the list of the notebooks |
| `money()`, `SAVINGS`, `savings_picture(id)` | Kit's money in cents; the things in the piggy bank and their paintings |
| `cheat_reply(text)`, `CHEATS`, `CHEAT_REPLY` | An Easter egg for the console and `question.xml`: the reply if `text` is a cheat code of another game, otherwise `nil`. It never changes anything in the game. |
| `typed(seconds)`, `letters(text)` | For `reveal`: letters typed after some time at the speed set in the options; letters of a text |

## Templates

```xml
<template name="menu-item" params="text note off"> ...one element... </template>
```

`{text}`, `{note}` and `{off}` are the values that the user of the template gives, or `false` if one is left out. `<slot/>` marks where the user's child elements go. All other attributes, such as `width` or `on-click`, are applied to the template's element.

`<medal of="{a}"/>` is the medal of one of `ui.achievements`, grey until it is earned.

Larger templates that several screens share: `<side-menu>` (menus on the left), `<sheet>` (a long text on paper), `<speech>` (what somebody says), `<story>` (paintings with lines, for the endings and the piggy bank), `<report>` with `<stamp>` (the sheets after a solved case) and `<photo>` (a painting as a print).

`<choice label="..." key="vsync" names="Off|On"/>` changes an option. With `of="{table}"` it changes a field of another table, as the page Picture does until "Apply" is chosen.

Prompts at the lower right are `<hints>` with one `<hint action="back" text="Skip"/>` for each. `action` is a name from `CONTROLS`, so the prompt always shows the right key or button. `<menu-hints/>` is the usual set for menus.
