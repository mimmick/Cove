#!/bin/bash
# Builds and runs the tests on Linux. Needs clang, EGL and GLES 2 (Mesa is fine).
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/test; mkdir -p $O
F="-std=c++20 -O2 -DNDEBUG -DRS_DONT_LOG -DRS_MAX_SPEED -DBOOSTLINE_TEST -fno-access-control -w"
export F O
{ find third_party/RocketSim -name '*.cpp'; ls src/*.cpp tests/*.cpp ../lan/*.cpp | grep -v main_android; } |
    xargs -P "$(nproc)" -I{} sh -c 'o=$O/$(echo {} | tr / _).o; [ $o -nt {} ] || clang++ $F -c {} -o $o'
clang++ $O/third_party*.o $O/src_{physics,arena_mesh}.cpp.o $O/tests_test_physics.cpp.o -o $O/physics
clang++ $O/third_party*.o $O/src_{physics,arena_mesh,bot}.cpp.o $O/tests_test_mechanics.cpp.o -o $O/mechanics
$O/net
clang++ $O/third_party*.o $O/src_*.o $O/.._lan_lan.cpp.o $O/tests_headless.cpp.o -lEGL -lGLESv2 -o $O/game
clang++ $O/third_party*.o $O/src_*.o $O/.._lan_lan.cpp.o $O/tests_test_net.cpp.o -lEGL -lGLESv2 -o $O/net
$O/physics
$O/mechanics
$O/net
EGL_PLATFORM=surfaceless $O/game | tee $O/log
! grep -q FAIL $O/log
