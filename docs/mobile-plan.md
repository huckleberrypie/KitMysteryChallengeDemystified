# Android and iOS: plan

Nothing of this is built. This is a plan of 2026-12-27, made from the code of version 0.3.0 and from the documents under [Sources](#sources).
It belongs to the [native client](../README.md) and extends the [roadmap](native-roadmap.md).

## Summary

- **Virtual controls, no tapping in the world.** While Kit walks, the thumbs stay on the controls. In menus and on paper, where nobody walks, the player taps directly.
- **Android first.** It can be built on Windows, players can choose their ROM on the phone, and [RecompLauncher](https://github.com/elripalda/RecompLauncher) can install and update the app.
- **iOS after that, by sideloading.** It is possible, but it needs a Mac and somebody who tests it. Apple's rules for apps from outside of its store can change at any time.
- **The feel decides.** The touch controls come first, on the PC. If they are not fun, the rest is not worth the work.

## Controls

A game that asks for a stick and for taps on small things in the same moment makes the player lift a thumb all the time. The game can already be played with a controller from beginning to end, so the virtual controls only have to do what a controller does.

### While Kit walks

| Control | Where | What it does |
|---|---|---|
| Stick | Appears where the left thumb touches the left part of the screen | Kit walks in that direction, as seen on the screen. Pushed to its edge, she runs, so there is no button for running. |
| Look around | Any free spot of the right part, by swiping | Turns the camera. Nothing is drawn there, so nothing covers the picture. |
| Use | Lower right, only while something is in reach | Shows the name that the game already shows on the thing, such as "Charlie" |
| Closer look | Above it | Tapped once to switch on, once more to leave. On a controller it is held, but then a thumb would be missing for aiming. |
| Clue book, evidence, solve mode | Small, at the upper edge | Clue book and evidence only when the scripts allow them, as now. Solve mode is switched on here before the player walks up to a suspect, and off again. |
| Pause | Upper corner | The gesture or button for "back" on Android does the same |

- **A finger belongs to the control on which it began** until it is lifted, also if it slides over another one. Two thumbs never disturb each other.
- **Kit's eyes** need no button of their own, because the closer look shows them, too. Past conversations are in the pause menu already.
- **In scenes** the controls are hidden. A tap anywhere goes on in a conversation.
- **Twelve things** in the game can only be reached with the closer look. It is therefore not optional.

### Everywhere else

| Place | How |
|---|---|
| Menus, notebooks, clue book, evidence, questions, piggy bank, trunk, map | The virtual controls are gone. Tapping works as a click does now, like the front of the PS Vita. |
| Chicken coop | Eggs are dragged with the finger, as with the mouse |
| Typed answers | The keyboard of the phone. The game already opens it on systems without a real one. |
| A real controller is connected | The virtual controls disappear, and prompts show its buttons. They come back with the next touch. |

### What a phone needs besides

- The interface starts larger, at 150 % like on the Vita. Buttons are at least as large as a fingertip, about 9 mm, whatever the resolution is.
- Nothing important lies under a camera hole or rounded corner. SDL tells which part of the screen is safe. The screens were tested in shapes up to 32:9, so long phones are covered.
- Options: size and opacity of the controls, and swapped sides for left-handed players. "Mouse speed" becomes the speed of looking around.
- Texts that name a button need a wording for touch. They are in `ui/texts.xml` and already ask for the kind of device.

### How it is built

The PS Vita shows the way. There, the corners of the rear touch pad become buttons of the controller before the game sees them, and the shared code knows nothing about it.

- Fingers become the sticks and buttons of a virtual controller. SDL has functions for that, and the tests of the port already use them.
- What is drawn is a screen in XML, `ui/screens/touch.xml`, with places, sizes and pictures. It can be changed while the game runs, like the others.
- A new flag, `system.touch`, tells the interface that there is a touch screen, in the way of `system.mouse` and `system.corners`.
- Everything that only concerns Android or iOS goes into folders of its own, like `vita/`.

A switch, `--touch`, shows the controls on a PC. With a mouse as the only finger, places, sizes and each single control can be judged, but not two thumbs at once. The automated player can send events of several fingers. How it really feels needs a device.

## Android

### Graphics

The game draws with OpenGL 3.3, and phones have OpenGL ES. All calls are in `src/gfx.c`, and nearly all of them exist in OpenGL ES 3.0 as they are. What differs:

| What | Change |
|---|---|
| The shaders begin with `#version 330 core` | `#version 300 es` and a line about precision. The bodies can stay. |
| `glDrawRangeElementsBaseVertex` | Part of OpenGL ES only since 3.2. Otherwise an extension, or the start of the points is set before each call. |
| The profiler asks the graphics chip for times | Only with an extension. Without it, that column stays empty. |
| MSAA is switched on and off with `GL_MULTISAMPLE` | Does not exist. MSAA is chosen when the window is made, or FXAA is used. |
| The shader for people has 120 vectors for bones | Fits. OpenGL ES 3.0 promises at least 256. |

Speed should not be a problem: a PS Vita needs 5 of 16.7 ms for a frame, and phones with 64 bits are faster. On screens with 90 or 120 Hz, a limit of 60 pictures per second saves the battery.

### The game files

- On the first start, the game asks for the `.nds` file with the file picker of Android. SDL has a function for it and can read what the player has chosen.
- The game then takes `FileSystem.pak` out of the ROM and keeps it in its own folder. The code for that is in `kit-extract`, a program of its own, and has to become a part that the game can use. **This would help on the PC, too:** the game could ask for the ROM itself, without dragging a file onto another program.
- The files in `ui/` are inside the APK. The game lists that folder, which is not possible there, so they are copied out once after each update.

### Mods

Since Android 11, players hardly get into the folder of an app any more. A button "Add a mod" in the Mods menu can ask for a `.zip` file with the same file picker and copy it to the others. The game already reads packages as zip files.

### Interruptions

This needs the most testing, because no other system does it like this. A call or another app can push the game away at any moment, and Android may end it later without asking.

| Event | What has to happen |
|---|---|
| The game goes into the background | Pause, silence, and nothing is drawn any more |
| It comes back | The pause menu is open. If the graphics chip has forgotten its textures, they are loaded again. |
| It was ended in between | The notebook is as it was when Kit entered the last place, as on every system. Whether that is enough shows in the test. |

### Building

- The SDL package of the port covers Windows, Linux, macOS and the web, but not Android. SDL's own Android project is needed, with Android's SDK and NDK and a small program in Java around the game, which SDL brings along.
- Zig compiles the game as a library for `aarch64-linux-android`, so that `build.zig` stays the only list of source files. This is the first thing to try. If it does not work, the compiler of the NDK can do it.
- Only 64-bit ARM, Android 8 or newer. Older devices with 32 bits are left out.

### Where players get it

| Way | What it needs |
|---|---|
| **APK on GitHub** | `kit-mystery-VERSION-android-arm64.apk`, not in a zip file. Works for everybody who allows it. |
| **RecompLauncher** | The same file. It installs and updates the app and offers the player's ROM in the file picker. Its details come from the `recomplauncher.json` in the PC package, which exists since 0.3.0. Android is switched on when the game is submitted, or later. |
| **F-Droid** | Later, when the app is stable, see below |
| **Google Play** | Not planned |

**The key.** Every APK is signed, and an update must have the same key as the copy on the phone. The name of the app must stay the same, too, and its internal version number has to rise with each release. If the key gets lost, all players have to uninstall the game first, and their notebooks go with it. So it needs a backup in a safe place, and it never goes into the repository.

**Notebooks.** They stay in the folder of the app. RecompLauncher can back them up if the app contains a small Java file from its authors that answers only the launcher.

**Google's new rules.** Apps are to come from developers whom Google has verified. As of the pages read on 2026-12-27:

- Since 2026-09-30 this applies to certain app stores in Brazil, Indonesia, Singapore and Thailand. Apps from elsewhere are not affected yet. In 2027 it is to be extended to all apps on certified devices, worldwide.
- Without verification, players have to go through a longer way once, with a restart and a day of waiting. After that they can install such apps.
- There is a free account for hobbyists, without an identity card, for up to 50 devices. That is enough for testers, but not for a public release.
- The pages still announce the longer way and the free account for August 2026. Whether both work now has to be checked before the release.

**F-Droid.** It suits a program under the GPL, but three things have to be cleared up:

- It builds everything from source with free tools, and prefers those of Debian. Whether it accepts Zig, which has no version 1.0 yet, has to be asked. The compiled shaders for the Vita in `vita/shaders` have to be left out there.
- Its rules do not say what happens with a game that needs files of the player's own copy. It may get a label for that.
- It normally signs with its own key. A copy from F-Droid could then not be updated from GitHub, or the other way round. With a build that gives exactly the same file each time, F-Droid can hand out ours.

## iOS

The game, the touch controls and the shaders are the same as on Android. What differs:

| | |
|---|---|
| **Building** | Only with Apple's tools on a Mac. Neither the port nor its SDL package has ever been built there. macOS would be a good first step, because it answers most of the questions about building. |
| **Graphics** | OpenGL ES 3.0 is still there, but Apple has called it outdated since iOS 12 and could remove it. A translation layer to Metal, such as ANGLE, would be the way out. |
| **The ROM** | SDL has no file picker for iOS. Instead, the folder of the app can be shown in Apple's Files app. The player copies the `.nds` file into it, and the game finds it at the next start. Mods work in the same way. |
| **Scripts** | Lua is interpreted, so the rule against programs that create code does not matter |
| **App Store** | Not planned. Its terms have been in conflict with the GPL before. VLC solved that with a second licence, which here would also need the consent of the author of `webfoot-ds-pak`. |
| **Sideloading** | An unsigned `.ipa` on GitHub, which players sign with their own Apple account through AltStore, SideStore or similar programs. With a free account, it runs for 7 days and then has to be renewed, which these programs can do. Usually, three such apps can be active at once. |

This is a grey area only as far as Apple's goodwill goes. Players sign the app for their own device, and the way has existed for years, but Apple makes it neither easy nor certain. The page for downloads should say so plainly.

## Steps

S is a small, contained job. M touches several systems.

| Step | Size | Useful without phones? |
|---|---|---|
| 1. Touch controls with `--touch`, on the PC. **Then decide whether to go on.** | M | On PCs with a touch screen |
| 2. The ROM is read by the game itself, with a file picker | S | Yes, an easier first start everywhere |
| 3. Shaders and calls for OpenGL ES 3.0 | S | |
| 4. Android project, first start on a phone | M | |
| 5. Interruptions, sound, screen edges, controllers | M | |
| 6. "Add a mod" with the file picker | S | Yes |
| 7. Release: key, name, RecompLauncher with its Java file | S | |
| 8. F-Droid | M | |
| 9. iOS, with somebody who has a Mac | M | macOS on the way |

## How to test it

- **On the PC:** the automated player finishes mysteries 2 to 6 with fingers instead of a controller, with two of them down at once. The 12 things for the closer look are among the steps.
- **On a phone:** one mystery by hand, on a small and on a large screen. Calls, other apps, turning the phone, the screen switched off, headphones pulled out, in the middle of a scene, a menu and the chicken coop.
- **Updates:** a new version over an old one keeps notebooks, mods and the game files.

## Risks

- **It may not feel good.** Virtual sticks never feel like real ones. This is why the first step is cheap and comes first.
- **Rules from outside.** Google's and Apple's plans can make installing harder. The APK and the `.ipa` stay on GitHub in any case.
- **More systems to look after.** Each release would need one or two more files and a test on a real device.
- **Rights.** As on every system, the app contains nothing of the game, and it never offers to download it.

## Decisions for you

1. **Tapping in the world.** Decided on 2026-12-27: not while Kit walks. Virtual controls only.
2. **Menus.** Recommended: tapping directly, without virtual buttons.
3. **Name of the app inside Android.** It can never be changed later. Recommended: `io.github.huckleberrypie.kitmystery`.
4. **Who keeps the key?** Recommended: you alone, with two backups.
5. **iOS.** Recommended: only when somebody with a Mac and an iPhone can test it.

## Sources

Read on 2026-12-27:

- RecompLauncher: [guide for Android](https://github.com/elripalda/RecompLauncher/blob/main/docs/ANDROID.md), [guide for developers](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md)
- Google: [developer verification](https://developer.android.com/developer-verification), [questions and answers](https://developer.android.com/developer-verification/guides/faq)
- F-Droid: [what it accepts](https://f-droid.org/docs/Inclusion_Policy/), [labels](https://f-droid.org/docs/Anti-Features/), [builds that can be repeated](https://f-droid.org/docs/Reproducible_Builds/)

Only from summaries of a search, so check them before relying on them:

- Apple: [OpenGL ES](https://developer.apple.com/library/archive/documentation/3DDrawing/Conceptual/OpenGLES_ProgrammingGuide/Introduction/Introduction.html), [sideloading with AltStore](https://faq.altstore.io/altstore-world/your-altstore) and [its limits](https://www.whistleout.com/CellPhones/Guides/how-to-sideload-apps-on-ios-with-altstore-sideloadly)
- App Store and GPL: [the case of VLC](https://www.linuxtoday.com/it-management/more-about-the-app-store-gpl-enforcement/)
