#!/bin/bash
# Builds and runs the tests on Linux. Needs clang, EGL and GLES 2 (Mesa is fine).
set -euo pipefail
cd "$(dirname "$0")/.."
O=build/test; mkdir -p $O
F="-std=c++20 -O2 -DNDEBUG -DRS_DONT_LOG -DRS_MAX_SPEED -DBOOSTLINE_TEST -fno-access-control -w"
export F O
J=../lan/third_party/libjuice
for f in $J/src/*.c; do [ -f "$O/juice_$(basename "$f").o" ] || echo "$f"; done | xargs -r -P "$(nproc)" -I{} sh -c "clang -O2 -w -DJUICE_STATIC -DUSE_NETTLE=0 -I$J/include/juice -I$J/include -c {} -o $O/juice_\$(basename {}).o"
{ find third_party/RocketSim -name '*.cpp'; ls src/*.cpp tests/*.cpp ../lan/*.cpp | grep -vE "main_android|bot_league.cpp"; } |
    xargs -P "$(nproc)" -I{} sh -c 'o=$O/$(echo {} | tr / _).o; case {} in src*|tests*|../lan*) h=$(find src tests ../lan -name "*.h" -newer $o 2>&1);; *) h=;; esac; [ $o -nt {} ] && [ -z "$h" ] || clang++ $F -c {} -o $o'
clang++ $O/third_party*.o $O/src_{physics,arena_mesh}.cpp.o $O/tests_test_physics.cpp.o -o $O/physics
clang++ $O/third_party*.o $O/src_{physics,arena_mesh,bot,foresight}.cpp.o $O/tests_test_mechanics.cpp.o -o $O/mechanics
clang++ $O/third_party*.o $O/src_*.o $O/.._lan_*.cpp.o $O/juice_*.o $O/tests_headless.cpp.o -lEGL -lGLESv2 -lpthread -o $O/game
clang++ $O/third_party*.o $O/src_*.o $O/.._lan_*.cpp.o $O/juice_*.o $O/tests_test_net.cpp.o -lEGL -lGLESv2 -lpthread -o $O/net
$O/physics
$O/mechanics
timeout 600 $O/net  # copies that lose each other would wait forever
EGL_PLATFORM=surfaceless $O/game | tee $O/log
! grep -q FAIL $O/log
