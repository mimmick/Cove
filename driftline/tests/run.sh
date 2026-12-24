#!/bin/bash
# Builds and runs the tests on Linux. Needs clang, EGL and GLES 2 (Mesa is fine).
#   tests/run.sh          everything
#   tests/run.sh drive    only one of: drive, game
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/test; mkdir -p $O /tmp/shots
F="-std=c++20 -O2 -DNDEBUG -DRS_DONT_LOG -DRS_MAX_SPEED -fno-access-control -w"
export F O
compile() {
    o=$O/$(echo "$1" | tr /. __).o
    if [ -f "$o" ] && [ "$o" -nt "$1" ]; then case $1 in ../*) exit 0;; esac; [ -z "$(find src -name '*.h' -newer "$o")" ] && exit 0; fi
    clang++ $F -c "$1" -o "$o"
}
export -f compile
{ find ../boostline/third_party/RocketSim -name '*.cpp'; ls src/*.cpp tests/*.cpp | grep -v main_android; } | xargs -P "$(nproc)" -I{} bash -c 'compile {}'
RS=$(ls $O/*RocketSim*.o)
what=${1:-all}
[ $what = game ] || { clang++ $RS $O/src_{physics,track}_cpp.o $O/tests_test_drive_cpp.o -o $O/drive; $O/drive | tee $O/drive.log; }
[ $what = drive ] || { clang++ $RS $O/src_*.o $O/tests_headless_cpp.o -lEGL -lGLESv2 -o $O/game; EGL_PLATFORM=surfaceless $O/game | tee $O/log; ! grep -q FAIL $O/log; }
