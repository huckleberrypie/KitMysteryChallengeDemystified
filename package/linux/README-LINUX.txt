KIT MYSTERY CHALLENGE: DEMYSTIFIED
Linux version

This version is built on a Windows PC and has seen little testing on Linux so
far. Reports are welcome, including "it does not start".


WHAT YOU NEED

- 64-bit Linux on an Intel or AMD processor, with glibc 2.31 or newer
  (Ubuntu 20.04, Debian 11, Fedora 32, or anything later)
- A graphics driver with OpenGL 3.3
- Your own copy of the game "Kit Mystery Challenge" as a .nds file. No files of
  the game are in this package.

Nothing has to be installed, and you do not need root.


START

In a terminal, in the folder of this file:

  ./kit-extract /path/to/game.nds --gamedata-pak
  ./kit-mystery

The first line is needed only once. It ends with "1 file written".


MENU AND ICONS

  ./add-to-menu.sh

puts the game into the menu of your desktop, with its icon. File managers that
allow it, such as those of GNOME and Cinnamon, then also show the icons of the
three programs. Run it again if you move this folder. To undo it:

  ./add-to-menu.sh --remove


MODS

Packages that change the game are not included. If you have some, make a folder
called mods beside kit-mystery, put them there, and switch them on in the main menu
under Mods.


IF IT DOES NOT START

- "Permission denied": run  chmod +x kit-* add-to-menu.sh
- "GLIBC_2.31 not found", or something similar: this Linux is too old for it.
- With Wayland, try it through X11, and tell us whether that helps:
      SDL_VIDEO_DRIVER=x11 ./kit-mystery


IF YOU WANT TO HELP TESTING

Start the game like this:

  ./kit-mystery --check
  ./kit-mystery 2> log.txt

The first line loads every file of the game without opening a window. Wherever it
counts problems, the number should be 0. The second line starts the game and
writes messages to log.txt. The file is new at each start, so make a copy of it
when something has gone wrong.

The first two or three of these are the most important. Skip what you do not have.

1. Start: three logos, the title, the main menu. Does the picture look right?
   Is there music?
2. Start a new game and play the beginning of the first mystery: walk (W A S D),
   run (Shift), click on people and things, go through a few doors. Is anything
   missing, black or flickering? Is it smooth?
3. Quit, start again and go on. The game saves each time Kit enters a place.
4. Options, Picture: borderless full screen, exclusive full screen, another
   resolution. Press F11, and switch to another window and back (Alt+Tab).
   If the screen stays black after a change, wait 15 seconds.
5. Options, Controls, "Modern + Button Interactions Only": the mouse now turns
   the view without a button, and E uses things. Is the pointer back in menus?
6. A controller: plug it in while the game is running. Do the pictures of the
   buttons fit your controller?
7. ./add-to-menu.sh: is the game in the menu, and does its window have the icon?

Please send:

- The name of the package you downloaded
- Name and version of your Linux, and the desktop (GNOME, KDE ...)
- Wayland or X11:  echo $XDG_SESSION_TYPE
- Graphics card
- log.txt, and what "./kit-mystery --check" printed if there were problems
- What you did just before a problem, with a screenshot if it can be seen

log.txt has the name of your graphics card and controller in it, and the folder
in which the game is. That can include your user name.


REMOVE IT

Run  ./add-to-menu.sh --remove  if you added the game to the menu, then delete this
folder. Saved games and options are in ~/.local/share/KitNative/Kit, or in
recompdata/saves in this folder if you play through RecompLauncher.


LICENCE

The port is free software under the GNU GPL v3, see LICENSE. The work of others
in it is listed in THIRD-PARTY-LICENSES.txt and THIRD-PARTY-LICENSES-linux.txt.
All keys, options and the source code:
https://github.com/huckleberrypie/KitMysteryChallengeDemystified
