# Automated player

Each `.txt` file here is a walkthrough of one mystery or a part of it. The game plays it by itself, using only what a controller can do. Kit walks to people, things and doors, and menus are worked with the D-pad and A. If a step cannot be done, the run stops and says which step it was and why. A run also fails if there is a warning in the log, for example because a script moves somebody who stands still.

## Run it

| Command | What it does |
|---|---|
| `zig build play` | Plays all walkthroughs side by side, without a window. Takes about 40 seconds on a PC with 12 threads. Prints nothing if every ending is reached. Without the [sample packages](../../README.md#mods), it leaves out the three that need them. |
| `zig-out\bin\kit-mystery.exe --play tests\play\mystery4.txt` | Plays one in the window at normal speed, so that you can watch. Mouse, keyboard and controller are ignored meanwhile. Close the window to stop. |
| the same with `--hidden --fast` | Plays one without a window, in a few seconds |

These options go with `--play`:

| Option | Meaning |
|---|---|
| `--controls classic` | Other controls: `buttons`, `clicks` (default) or `classic` |
| `--seed 5` | Other luck, for scenes that depend on chance. Without it, each run has the same luck. |
| `--quiet` | No log. If something goes wrong, the last 40 lines of it. |
| `--saves DIR` | Write the notebooks into this folder. Without it they stay in memory, so your own notebooks are never touched. |

Several `--play` options in one command are played one after the other in the same notebook.

A failure looks like this:

```
FAIL: mystery4.txt:18: tap ^Item_Invitation
      There is no ^Item_Invitation in School_Stage that Kit can use. There are: Extra_HoopUp, Extra_HoopDown, Extra_Backdrop
      Kit is in School_Stage at 34.45 25.00 0.00, the player has control
      last words: Jacob: Nope, sorry.  I didn't see anyone with either of Ruthie's dresses.
```

The step that fails is often not the one with the mistake. Here Kit had not talked to James before.

## The walkthroughs

| File | Contents |
|---|---|
| `mystery2.txt` to `mystery6.txt` | The way through the story. Each closes its notebook once in the middle, opens it again and goes on. |
| `mystery2-wrong-people.txt`, `mystery4-wrong-people.txt` | Kit accuses the wrong person and shows wrong evidence first. The one for mystery 2 also searches other hiding places. |
| `mystery2-orange-dress.txt` | Aunt Millie sews the orange dress in mystery 2 and can still be asked about the necklace. The feed sacks are given with `do`, because 14 feedings in several mysteries are a long way. |
| `mystery3-other-way.txt` | The clues in another order, with wrong accusations |
| `mystery5-wrong-tent.txt` | Kit looks into the wrong tent and has to wait for her second chance. Then wrong accusations. |
| `mystery6-wrong-answers.txt` | Every riddle gets a wrong answer first |
| `lilac.txt`, `lilac-wrong-proof.txt` | The sample mystery `lilac`, straight to the ending, and with every mistake first. They need `--mod zig-out\bin\mods\lilac` and the [sample packages](../../README.md#mods). |
| `closer-look.txt` | Mystery 2 up to the door outside, then the twelve things that A gets only with the closer look (LT) |
| `map.txt` | Opens the map with its button and from the pause menu: in the attic, and on both floors of the hallway |
| `achievements.txt` | Not a walkthrough either: sets what the achievements ask for with `do`, one after the other, and looks that each comes then and not before |
| `doors.txt` | Not a walkthrough: where each door leads. `go` finds its way with it. |

`zig build play` also plays `mystery2.txt` to `mystery6.txt` and `lilac.txt` with Classic Controls, and `closer-look.txt` with all three kinds of controls. A new walkthrough has to be added to the list `plays` in `build.zig`.

A walkthrough for a mystery of your own works in the same way, with `--mod PATH` in front of `--play`. It needs `doors.txt` in its folder.

## What it does not show

- odd wording, camera angles, sound, or scenes that are too slow or too fast
- play with the mouse
- errands and other things beside the story
- mystery 1, for which there is no walkthrough yet

## The words

One step per line. Lines that start with `#` are comments.

| Word | Meaning |
|---|---|
| `start N` | From any menu into mystery N. What has to be solved before it counts as solved: mystery 1 for 2 to 5, all others for 6. With the id of a package instead of N, through the list of User Mysteries. |
| `go AREA`, `go AREA by TRAP` | Walk there, through as many doors as it takes |
| `tap NAME`, `tap NAME in NODE` | Walk to a person or thing, face it and press A. With `in`, only from within this node, usually a trap. |
| `look NAME`, `look NAME in NODE` | Walk to where Kit can see it, up to 9 units away. Hold LT, aim with the right stick and press A. |
| `stand in NODE` | Walk into this node |
| `answer TEXT` | Answer a question, from the list or typed |
| `solve` | Switch solve mode on, or off again. While it is on, `tap` accuses. |
| `prove A \| B \| C` | Choose three pieces of evidence, as they are called on the screen, and present them |
| `choose TEXT` | Choose this item on any other screen |
| `back` | Press B |
| `press BUTTON` | Press another button of the controller, for example `press rightstick`. The names are those of SDL. |
| `ends N` | The ending of mystery N (or the id of a package) has to come, then its score page, and the mystery has to be marked as solved |
| `leave` | Out of the mystery through the pause menu. `start N` then reads the notebook again. |
| `expect CODE` | Fail unless this Lua condition is true. `V` stands for `LuaVar`. |
| `until CODE` … `end` | Repeat the steps in between until it is true, at most 60 times |
| `if CODE` … `end` | Do the steps in between only if it is true |
| `wait N` | Wait N ticks, 30 per second |
| `shot FILE.png`, `note TEXT` | Save a picture; write a line into the log |
| `do CODE` | Run Lua. No player can do that, so use it for experiments, or to begin with something that takes very long in the game. |

Put `leave` directly after a `go`. Like the original, the game writes the notebook when Kit enters a place, so anything she did there since is lost.

Names of people, things and nodes are those of the scripts. A failed `tap` lists what there is in the place.
