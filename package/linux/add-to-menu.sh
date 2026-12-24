#!/bin/sh
# Adds the game to the menu of your desktop, and shows the icons of the three
# programs in file managers that allow it, such as those of GNOME and Cinnamon.
# Nothing is copied and no root is needed. Run it again if you move this folder.
#
#   ./add-to-menu.sh            add
#   ./add-to-menu.sh --remove   take it out again

here=$(cd "$(dirname "$0")" && pwd) || exit 1
menu="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
entry="$menu/kit-mystery.desktop" # named like the program: that is how Wayland finds the icon of a window
programs="kit-mystery kit-extract kit-dstex"

if [ "$1" = "--remove" ]; then
    rm -f "$entry"
    for program in $programs; do
        gio set -t unset "$here/$program" metadata::custom-icon 2>/dev/null
    done
    echo "The game is not in the menu any more."
    exit 0
fi

case $here in
*[\"\`\$\\%]*)
    echo "A menu entry cannot have this path: $here"
    echo "Move the folder to a place without \" \` \$ \\ % in its path, and try again."
    exit 1
    ;;
esac

mkdir -p "$menu" || exit 1
cat > "$entry" <<END || exit 1
[Desktop Entry]
Type=Application
Name=Kit Mystery Challenge: Demystified
Comment=Fan-made port of the adventure game
Exec="$here/kit-mystery"
Icon=$here/ui/kit-mystery.png
Terminal=false
Categories=Game;AdventureGame;
StartupWMClass=kit-mystery
END

for program in $programs; do
    icon=$(LC_ALL=C gio info "$here/ui/$program.png" 2>/dev/null | sed -n 's/^uri: //p')
    [ -n "$icon" ] && gio set "$here/$program" metadata::custom-icon "$icon" 2>/dev/null
done

echo "The game is in the menu now, under Games."
