#!/bin/bash
set -eu
cd "$(dirname "$0")"
dir="$HOME/.local/opt/Cove-Games"
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$dir" "$apps"
for f in Boostline Driftline libSDL3.so.0 Boostline.png Driftline.png NOTICES.txt; do
    cp "$f" "$dir/$f.new"
    mv -f "$dir/$f.new" "$dir/$f"
done
for game in Boostline Driftline; do
    chmod +x "$dir/$game"
    cat > "$apps/$game.desktop" <<ENTRY
[Desktop Entry]
Type=Application
Name=$game
Exec="$dir/$game"
Icon=$dir/$game.png
Categories=Game;
Terminal=false
ENTRY
done
echo "Installed both games in $dir. Add each to Steam as a non-Steam game with Proton off."
