#!/bin/bash
set -eu
cd -- "$(dirname -- "$(readlink -f -- "$0")")"
target="$HOME/.local/opt/Cove-SteamOS"
mkdir -p "$target" "$HOME/.local/share/applications"
if [[ "$PWD" != "$target" ]]; then cp -a . "$target/"; fi
for name in Cove "Cove Player"; do
 option=""
 if [[ "$name" == "Cove Player" ]]; then option=--player; fi
 cat > "$HOME/.local/share/applications/$name.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=$name
Exec="$target/run.sh" $option
Icon=$target/resources/app/player.webp
Categories=Game;AudioVideo;
Terminal=false
EOF
done
echo "Installed Cove and Cove Player in your Applications menu."
