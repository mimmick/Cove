#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p Cove-Setup/data
cp Cove-Games/{Boostline,Driftline,Boostline.png,Driftline.png,libSDL3.so.0,NOTICES.txt} Cove-Setup/data/
install -m755 steamos-games/install.sh Cove-Setup/data/
install -m755 steamos-games/Install.desktop "Cove-Setup/Install Cove Games.desktop"
cp steamos-games/README.md Cove-Setup/
tar czf Cove-Games-SteamOS-0.3.6-Setup.tar.gz Cove-Setup
