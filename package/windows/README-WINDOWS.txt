KIT MYSTERY CHALLENGE: DEMYSTIFIED
Windows version


WHAT YOU NEED

- Windows 10 or 11, 64-bit
- A graphics driver with OpenGL 3.3
- Your own copy of the game "Kit Mystery Challenge" as a .nds file. No files of
  the game are in this package.

Nothing has to be installed.


START

1. Unpack the whole zip file into a folder of its own, for example in Documents.
   The game does not run from inside the zip file.
2. Drag your .nds file onto kit-extract.exe and drop it there. A window asks what
   to do. Type 2 and press Enter.
3. Start kit-mystery.exe.

Steps 1 and 2 are needed only once. To do step 2 by hand, open a terminal in this
folder:

  .\kit-extract.exe PATH\TO\GAME.nds --gamedata-pak


IF WINDOWS WARNS YOU

The programs are not signed, so Windows may say that it protected your PC. If you
downloaded this package from the address below, choose "More info" and "Run anyway".

If nothing happens when you start a program for the first time, wait a few minutes.
Some antivirus programs hold new programs back until they have checked them.


THE OTHER FILES

- kit-dstex.exe turns textures of the game into PNG pictures and back, for people
  who make mods.
- Packages that change the game are not included. If you have some, make a folder
  called mods beside kit-mystery.exe, put them there, and switch them on in the
  main menu under Mods.
- Saved games and options are in %APPDATA%\KitNative\Kit
  If you play through RecompLauncher, they are in recompdata\saves in this folder.
- recomplauncher.json is for RecompLauncher and similar programs. They read it to
  set up the game. You do not need it otherwise.

To remove the game, delete this folder and the one with the saved games.


SOMETHING IS WRONG?

Please report it on the page below. Say what you did just before, which version of
Windows and which graphics card you have, and add a screenshot if it can be seen.
These two lines in a terminal help, too:

  .\kit-mystery.exe --check
  .\kit-mystery.exe --dev

The first one loads every file of the game. Wherever it counts problems, the number
should be 0. The second one starts the game with a window that shows its messages.


LICENCE

The port is free software under the GNU GPL v3, see LICENSE. The work of others
in it is listed in THIRD-PARTY-LICENSES.txt.
All keys, options and the source code:
https://github.com/huckleberrypie/KitMysteryChallengeDemystified
