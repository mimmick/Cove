#!/bin/bash
# Plays matches on this computer without a window and shows how long each part takes.
#   tools/profile.sh [seconds]              then: valgrind --tool=callgrind build/profile/game 12
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/profile; mkdir -p $O
FLAGS="-O2 -flto -DNDEBUG -DVERSION_NAME=p -DRS_DONT_LOG -DRS_MAX_SPEED -ffunction-sections -fdata-sections -fno-math-errno -ffp-contract=off -std=c++20 -w"
{ find third_party/RocketSim -name '*.cpp'; ls src/*.cpp | grep -v main_android; echo ../lan/lan.cpp; echo tools/profile.cpp; } |
    while read -r f; do echo "clang++ $FLAGS -c $f -o $O/$(echo "$f" | tr / _).o"; done | xargs -P "$(nproc)" -d '\n' -I{} sh -c '{} || exit 255'
clang++ $FLAGS -fuse-ld=lld $O/*.o $O/.._lan_lan.cpp.o -o $O/game -Wl,--gc-sections
$O/game "${1:-40}"
