#!/bin/bash
# Draws the launcher icon and the TV banner. Run tests/run.sh once before, for the object files.
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/test; mkdir -p /tmp/art
clang++ -std=c++20 -O2 -DRS_DONT_LOG -DRS_MAX_SPEED -w -c tools/art.cpp -o $O/art.o
clang++ $O/*RocketSim*.o $O/src_{physics,track,race,bot,cars,world,render}_cpp.o $O/art.o -lEGL -lGLESv2 -lpthread -o $O/art
EGL_PLATFORM=surfaceless $O/art /tmp/art "$@"
