#!/bin/bash
# Draws Boostline's launcher icon and TV banner from here, with Boostline's own models. Leaves Boostline's folder alone.
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/test; mkdir -p /tmp/artb $O/bl
F="-std=c++20 -O2 -DNDEBUG -DRS_DONT_LOG -DRS_MAX_SPEED -fno-access-control -w"
for f in physics arena_mesh render; do [ $O/bl/$f.o -nt ../boostline/src/$f.cpp ] || clang++ $F -c ../boostline/src/$f.cpp -o $O/bl/$f.o & done; wait
clang++ $F -c tools/art_boostline.cpp -o $O/bl/art.o
clang++ $O/*RocketSim*.o $O/bl/*.o -lEGL -lGLESv2 -lpthread -o $O/artb
EGL_PLATFORM=surfaceless $O/artb /tmp/artb
