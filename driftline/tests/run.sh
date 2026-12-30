#!/bin/bash
# Builds and runs the tests on Linux. Needs clang, EGL and GLES 2 (Mesa is fine).
#   tests/run.sh          everything
#   tests/run.sh drive    only one of: drive, doors, walls, enter, ramps, race, pack, game, net
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/test; mkdir -p $O /tmp/shots
F="-std=c++20 -O2 -DNDEBUG -DRS_DONT_LOG -DRS_MAX_SPEED -fno-access-control -w"
export F O
compile() {
    o=$O/$(echo "$1" | tr /. __).o
    if [ -f "$o" ] && [ "$o" -nt "$1" ]; then case $1 in ../boost*) exit 0;; esac; h='*.h'; case $1 in *walls*|*enter*) h='*';; esac  # they include a source file
        [ -z "$(find src ../lan -name "$h" -newer "$o")" ] && exit 0; fi
    clang++ $F -c "$1" -o "$o"
}
export -f compile
J=../lan/third_party/libjuice
for f in $J/src/*.c; do [ -f "$O/juice_$(basename "$f").o" ] || echo "$f"; done | xargs -r -P "$(nproc)" -I{} sh -c "clang -O2 -w -DJUICE_STATIC -DUSE_NETTLE=0 -I$J/include/juice -I$J/include -c {} -o $O/juice_\$(basename {}).o"
{ find ../boostline/third_party/RocketSim -name '*.cpp'; ls src/*.cpp tests/*.cpp ../lan/*.cpp | grep -v main_android; } | xargs -P "$(nproc)" -I{} bash -c 'compile {}'
RS=$(ls $O/*RocketSim*.o)
what=${1:-all}
SIM="$RS $O/src_physics_cpp.o $O/src_track_cpp.o"
# One process a track, side by side
each() { seq 0 15 | xargs -P "$(nproc)" -I{} bash -c "$O/$1 {} ${2:-} > $O/$1.{}.log 2>&1" || true; cat $O/$1.*.log; }
case $what in all|drive) clang++ $SIM $O/tests_test_drive_cpp.o -o $O/drive; each drive;; esac
case $what in all|doors) clang++ $O/src_{track,world}_cpp.o $O/tests_test_doors_cpp.o -o $O/doors; each doors; ! grep -q FAIL $O/doors.*.log;; esac
case $what in all|walls) clang++ $RS $O/src_track_cpp.o $O/tests_test_walls_cpp.o -o $O/walls; each walls; ! grep -q FAIL $O/walls.*.log;; esac
case $what in all|enter) clang++ $RS $O/src_track_cpp.o $O/tests_test_enter_cpp.o -o $O/enter; each enter; ! grep -q FAIL $O/enter.*.log;; esac
case $what in all|ramps) clang++ $SIM $O/src_race_cpp.o $O/src_bot_cpp.o $O/tests_test_ramps_cpp.o -o $O/ramps; each ramps; ! grep -q FAIL $O/ramps.*.log;; esac
case $what in all|race) clang++ $SIM $O/src_race_cpp.o $O/src_bot_cpp.o $O/tests_test_race_cpp.o -o $O/race; each race "${2:-}"; ! grep -q FAIL $O/race.*.log;; esac
case $what in pack) clang++ $SIM $O/src_race_cpp.o $O/src_bot_cpp.o $O/tests_test_pack_cpp.o -o $O/pack; each pack "${2:-}";; esac  # to compare, not to pass
case $what in all|game) clang++ $RS $O/src_*.o $O/___lan_{lan,far,web}_cpp.o $O/juice_*.o $O/tests_headless_cpp.o -lEGL -lGLESv2 -lpthread -o $O/game; EGL_PLATFORM=surfaceless $O/game ${2:-} | tee $O/log; ! grep -q FAIL $O/log;; esac
case $what in all|net) clang++ $RS $O/src_*.o $O/___lan_{lan,far,web}_cpp.o $O/juice_*.o $O/tests_test_net_cpp.o -lEGL -lGLESv2 -lpthread -o $O/net; EGL_PLATFORM=surfaceless timeout 600 $O/net ${2:-};; esac
