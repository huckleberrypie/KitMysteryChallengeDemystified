# Making mysteries

A package can bring a mystery of its own: people to question, evidence to find, somebody to accuse, and an ending. This page shows how, with the sample **The Lilac Letter** as the example. You need a text editor. Models are not needed, because a mystery can use the places and people of the game.

Read the [modding guide](modding-guide.md) first. What scripts can do in a place is in [lua-scripting.md](lua-scripting.md).

Contents: [What the player sees](#what-the-player-sees) · [The sample](#the-sample) · [Plan it on paper](#plan-it-on-paper) · [Step by step](#step-by-step) · [case and page](#case-and-page) · [The folder case](#the-folder-case) · [Places](#places) · [Saving](#saving) · [Test it](#test-it) · [Mistakes that are easy to make](#mistakes-that-are-easy-to-make)

## What the player sees

While a package with a mystery is switched on, the list of notebooks has one more entry: **User Mysteries**. Behind it are the mysteries of all packages, each with its title, picture, author and progress.

- They are open from the start. They do not count towards the six of the game, and not towards Free Play.
- Each has a save of its own, apart from the three notebooks. Kit begins it with the money, clothes and things of a new notebook.
- A finished one is marked "Case closed". Its ending can be seen again, or the player can begin again from the first page.

One package brings one mystery. For a second one, make a second package.

| ![Title page](images/mod-lilac.png) | ![Sheet at the end](images/mod-lilac-sheet.png) |
|---|---|

## The sample

`lilac`, one of [the samples](../README.md#mods), has three places, four people and six pieces of evidence. Switch it on under **Mods**, and copy its folder for your own mystery.

| File | Contents |
|---|---|
| `mod.xml` | Title, first place, pages of the ending, variables to save |
| `case/Attic.lua`, `Livingroom.lua`, `FrontYard.lua` | What happens in the three places |
| `case/dialogs.lua` | All texts |
| `case/inventory.lua` | The evidence |
| `case/cluebook.lua` | The clue book |
| `case/questions.lua` | A question with an answer to type |
| `ui/*.png` | Three pictures. The drawings are in `source/`. |

## Plan it on paper

Begin with the end: who did it, and which three things prove it? Then decide where Kit learns each of them. This is the plan of the sample:

| Evidence | Kind | From | Proof |
|---|---|---|---|
| The lilac letter | Physical | Under Kit's pillow | |
| A stick on the stairs | Testimony | Stirling, attic | yes |
| He knew about the ink | Fact | A slip of the tongue, living room | yes |
| Blotting paper | Physical | A question at the desk, living room | yes |
| Lilac for the dog | Testimony | Mrs. Howard, front yard | yes |
| Ruthie at the pictures | Testimony | Ruthie, front yard | |

Four pieces lead to the same person, and the player has to present three. So one of them can be missed. The other two are true as well, but prove nothing.

Three places, four people and six pieces are a good size for a first mystery. The cases of the game have people and events in 12 to 20 places.

## Step by step

Replace `lilac` with the id of your package everywhere, also in the names of variables.

### 1. Describe it

```xml
<mod id="lilac" name="The Lilac Letter" version="1.0" api="1" author="..." license="GPL-3.0-or-later">
  <description>Somebody has put a letter under Kit's pillow.</description>
  <case title="The Lilac Letter" picture="letter.png" area="Attic" entry="Spawn_KitNextDay" player="Kit" proofs="3">
    <page picture="armchair.png" text="End_1"/>
    <page text="End_2"/>
  </case>
  <save flags="Flag_lilac_Began" items="Item_lilac_Letter Item_lilac_Stick"/>
</mod>
```

`<save>` needs every variable that has to outlive a door. Each piece of evidence is one of `items`.

### 2. Put people into a place

`case/Attic.lua` says what your mystery does in the attic. The name of the file is the name of the place.

```lua
function Area.OnLoad()                      -- each time that Kit comes in
    ActorAdd3D("Stirling", "TestSpawn01")
end
```

The places of the game are empty in a mystery of your own. Only the furniture answers. `TestSpawn01` is a spot in the model of the attic, see [Places](#places).

### 3. Let them talk, and give evidence

```lua
function Area.Stirling_OnTap()
    FaceActor3D("Player", "Stirling")
    FaceActor3D("Stirling", "Player")
    if ConfrontationIsStarting() == 1 then          -- Solve Mode is on: Kit accuses him
        Dialog(Dialogs.Stirling_NotMe)
    elseif LuaVar.Item_lilac_Letter == 0 then       -- she does not have the letter yet
        Dialog(Dialogs.Stirling_Early)
    elseif LuaVar.Item_lilac_Stick == 0 then
        Dialog(Dialogs.Stirling_Stick_1)
        ItemGive("Item_lilac_Stick")
        GotEvidence()                               -- the sound, and one more on the sheet at the end
    else
        Dialog(Dialogs.Stirling_Later)
    end
end
```

Every person needs an answer for four moments: too early, now, afterwards, and when accused. The texts are in `case/dialogs.lua`:

```lua
Dialogs = {
    Stirling_Early = "<font=ArialBold>Stirling:</font> Morning, Kit. You talk in your sleep, did you know?",
    Stirling_Stick_1 = "<font=ArialBold>Stirling:</font> I heard something last night. Step, step, <font=ArialRed>tap</font>.",
}
```

This file is read in every place, together with the texts of the game for that place. What has the same name in both is taken from yours.

### 4. List the evidence

`case/inventory.lua`, with the names of the variables, but without `Item_`:

```lua
InventoryItemNames = { "lilac_Letter", "lilac_Stick" }

InventoryItems = {
    lilac_Letter_Type = "Physical",                 -- the page: Testimony, Fact or Physical
    lilac_Letter_Label = Dialogs.Letter_Label,      -- short: about 30 characters
    lilac_Letter_Description = Dialogs.Letter_Text,

    lilac_Stick_Type = "Testimony",
    lilac_Stick_Label = Dialogs.Stick_Label,
    lilac_Stick_Description = Dialogs.Stick_Text,
    lilac_Stick_Proof = true,                       -- counts as proof
}
```

An item without `_Type` is listed under "Kit's Stuff" and cannot be presented.

### 5. Write the clue book

`case/cluebook.lua` runs each time that the player opens the clue book. Each `DialogInstant` is one line.

```lua
if LuaVar.Item_lilac_Letter == 0 then
    DialogInstant(Dialogs.Note_Letter)
else
    DialogInstant(Dialogs.Note_Who)
    if LuaVar.Item_lilac_Stick == 0 then DialogInstant(Dialogs.Note_Stirling) end
end
```

It is the only help that a player gets who does not know how to go on. So it should name the next step at every moment.

### 6. Ask a question

This step can be left out. `case/questions.lua`:

```lua
Questions.lilac_Mirror_Type = "Keyboard"            -- an answer to type; capitals do not matter
Questions.lilac_Mirror_Text = Dialogs.Mirror
Questions.lilac_Mirror_CorrectCount = 1             -- how many answers are right
Questions.lilac_Mirror_Correct_1 = "newspaper"
```

For a list to choose from, set `_Type` to `"MultipleChoice"`, `_OptionCount` to the number of answers, `_Option_1`, `_Option_2` and so on to the answers, and `_Correct_1` to the text of the right one.

A script asks it with `QuestionShow("lilac_Mirror")`. Then the place is loaded again, and the answer arrives in `Area.PostLoad`:

```lua
function Area.PostLoad()
    if QuestionIsEnding() == 1 and QuestionGet() == "lilac_Mirror" then
        if QuestionIsCanceled() == 1 then return end
        if QuestionIsAnswerCorrect() == 1 then Dialog(Dialogs.Kit_Blotter_2) else Dialog(Dialogs.Kit_Blotter_Wrong) end
    end
end
```

### 7. Accuse somebody

The player switches on Solve Mode and taps a person. Whoever can be guilty opens the evidence screen:

```lua
function Area.UncleHendrick_OnTap()
    if ConfrontationIsStarting() == 1 then
        Dialog(Dialogs.Hendrick_Prove)
        SolveModeShow("Uncle Hendrick")
        return
    end
    Dialog(Dialogs.Hendrick_Later)
end
```

This place is loaded again as well, with Kit where she stood:

```lua
function Area.PostLoad()
    if ConfrontationIsEnding() ~= 1 then return end
    if ConfrontationIsCanceled() == 1 then return end               -- "Never mind"
    if EvidenceIsCorrect() == 1 then
        Dialog(Dialogs.Hendrick_Right_1)
        MysteryEndingShow()                                         -- the mystery is solved
    else
        LuaVar.Number_FailedConfronts = LuaVar.Number_FailedConfronts + 1
        Dialog(Dialogs.Hendrick_Wrong)
    end
end
```

| Function | Meaning |
|---|---|
| `ConfrontationIsStarting() == 1` | Solve Mode is on |
| `SolveModeShow("Name")` | Opens the evidence screen for this person |
| `ConfrontationIsEnding() == 1` | In `PostLoad`: Kit comes from the evidence screen |
| `ConfrontationIsCanceled() == 1` | The player has presented nothing |
| `ConfrontationGetName()` | The name given to `SolveModeShow`, if several people can be accused |
| `EvidenceIsCorrect() == 1` | All chosen pieces have `_Proof = true` |
| `LuaVar.Number_FailedConfronts` | "Wrong Guesses" on the sheet at the end |
| `MysteryEndingShow()` | The pages of the ending, then the sheet |

### 8. Draw the ending

Each `<page>` shows a picture and a text. `text` is the name of a line in `case/dialogs.lua`, or the line itself. A page without `picture` keeps the one before.

Pictures are PNG files in `ui/`, shaped 4:3, and 640 × 480 pixels are enough. Without any, the title page shows a magnifying glass. Without any `<page>`, the sheet follows at once.

## case and page

| Attribute of `<case>` | Rule |
|---|---|
| `title` | Required, 36 characters at most |
| `area` | Required: the place where it begins |
| `entry` | The spot where Kit begins. Without it, the first one of the place. |
| `player` | What Kit wears at first: `Kit` (default), `KitSchool`, `KitOveralls` ... |
| `picture` | For the list and the title page |
| `proofs` | How many pieces of evidence have to be presented, 1 to 9. The default is 3. |

| Attribute of `<page>` | Rule |
|---|---|
| `text` | Required |
| `picture` | Optional |

## The folder case

Only `.lua` files, without further folders. None of them is required.

| File | When it runs |
|---|---|
| `PLACE.lua` | When Kit enters this place |
| `dialogs.lua` | Whenever the game reads texts, after them |
| `inventory.lua` | Whenever the list of evidence is needed |
| `cluebook.lua` | When the clue book is opened, instead of the one of the game |
| `questions.lua` | When a question is asked, after those of the game |

In a place, the scripts run in this order:

1. The script of the place, for example the general comments on the furniture of the attic
2. `case/PLACE.lua` of the mystery. A function with the same name replaces the one of the place.
3. Add-ons of all packages, see [Several packages](modding-guide.md#several-packages)

So an add-on of another package can put something into your mystery, if the player has both switched on. An add-on that adds people or events should stay out of such mysteries. [One line](lua-scripting.md#change-a-place-of-the-game) is enough for that.

`LuaVar.Number_Mystery` is the id of your package while your mystery is played, and a number from 1 to 6 in those of the game.

## Places

**Find names.** Start the game with `--devtilde`, go to the place and press the key left of 1:

| Command | Shows |
|---|---|
| `things` | What can be tapped: use `Area.NAME_OnTap`. Names with a `?` need `Area["?NAME_OnTap"]`. |
| `spots` | Where people can stand, and where Kit can begin. `spots Spawn` shows only names with this word. |
| `areas` | All places |

Ten places have free spots called `TestSpawn01` to `TestSpawn03`, among them the attic, the living room, the front yard and the classroom. The other names tell what the game uses them for, and all of them can be used: in a mystery of your own, nobody from the game is there.

**Close the ways out.** All doors are open, and behind them are more places without people. If the story does not need them, say so:

```lua
for _, way in ipairs({ "HoboJungle02", "ToRogerStreet" }) do            -- the names of traps, without Trap_
    Traps[way .. "_OnUse"] = function() Dialog(Dialogs.Kit_StayHere) end
end
```

**Hidden coins** work as in the game. They stay out of sight until Kit finds them.

**Places of your own** can be in the same package, with `<area>`, see [making-areas.md](making-areas.md). They belong to the mystery then, and are not in the list of Free Play.

## Saving

- The game saves whenever Kit enters a place, into a file of the mystery's own: `mystery_lilac.txt`, beside the notebooks.
- What Kit finds is safe as soon as she goes through the next door. The evidence screen and questions load the place again, so they save, too.
- `local` variables at the top of `case/PLACE.lua` begin anew each time that the place is loaded, also after a question. What has to last belongs into `LuaVar` and `<save>`.
- If the package is switched off, its save stays and waits.

## Test it

| What | How |
|---|---|
| Start in the mystery, without saving | `kit-mystery --mod PATH --mystery lilac` |
| Start in one of its places | The same with `--area FrontYard` |
| Have a piece of evidence | `give lilac_Stick` in the [console](../README.md#console) |
| See changes at once | Start with `--devtilde` as well, then **F5** |
| Look for mistakes | `kit-mystery --check --mod PATH` |
| Play it automatically | `kit-mystery --mod PATH --play FILE` |

For a mystery, `--check` also looks for these mistakes:

- a file in `case/` that never runs, because there is no such place
- functions for things that do not exist, also if the script of the game has the same mistake
- people and spots in commands such as `ActorAdd3D` that do not exist
- lines that a script uses, but `case/dialogs.lua` does not have
- evidence without a label, a description or a line in `<save>`
- fewer proofs than the player has to present
- no `MysteryEndingShow()` in any script

It cannot see whether the story makes sense. For that, write down the way through the mystery as a list of steps, and let the game play it after every change. The sample has two: [lilac.txt](../tests/play/lilac.txt) goes straight to the ending, and [lilac-wrong-proof.txt](../tests/play/lilac-wrong-proof.txt) does everything wrong first. The words are explained in [tests/play/README.md](../tests/play/README.md). Put your file into that folder, because it needs `doors.txt` beside it.

## Mistakes that are easy to make

- **A dead end.** A player can visit everything in any order. If somebody only talks after something else has happened, the clue book has to say so.
- **Evidence twice.** Ask for `LuaVar.Item_... == 0` before `ItemGive`, or a second conversation gives it again.
- **Evidence without a question before.** If Mrs. Howard speaks of the lilac before Kit has the letter, the story is told backwards. The sample checks the letter first, everywhere.
- **Too few wrong tracks.** If every piece is a proof, there is nothing to think about.
- **An accusation without an answer.** In Solve Mode, a tap must never lead to the usual small talk.
- **Names of the game's own files.** The scripts of the game mention things that are not in the model any more, such as `BedPillow01` in the attic. Take names from `things`, not from the scripts.
