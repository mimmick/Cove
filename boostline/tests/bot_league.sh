#!/usr/bin/env bash
# Compile the frozen revision and current bots into one real-physics, renderer-free executable.
# Usage: tests/bot_league.sh [size seconds first_seed pairs profile_a profile_b level_a level_b [mix]]
# -1 is the original; 0..31 are candidate profiles; add 32 for general learned weights, 64 for mixed-team learned weights; 255 is reserved for the current production selection.
# 96..191, 200..711 (except 255): tactical masks; 800..839: contact/portfolio experiments.
set -euo pipefail
cd "$(dirname "$0")/.."
O=${O:-build/botlab}
BASE=${BASE:-6a9135142199d86eb30c26d9095a66a87b1368e4}
CXX=${CXX:-g++}
mkdir -p "$O/legacy"
for f in bot.cpp bot.h bot_moves.h foresight.cpp foresight.h foresight_net.h strike.h; do
    git show "$BASE:boostline/src/$f" > "$O/legacy/$f" 2>/dev/null || rm -f "$O/legacy/$f"
done
F=(-std=c++20 -O3 -DNDEBUG -DRS_DONT_LOG -DRS_MAX_SPEED -DBOOSTLINE_TEST -fno-access-control -w)
export CXX O
export FLAGS="${F[*]}"
find third_party/RocketSim -name '*.cpp' -print0 |
  xargs -0 -P "${JOBS:-$(nproc)}" -I{} bash -c '
    o=$O/$(echo "$1" | tr / _).o
    if [[ ! -f "$o" || "$1" -nt "$o" ]]; then "$CXX" $FLAGS -c "$1" -o "$o"; fi
  ' _ {}
LEGACY=(${LEGACY_FLAGS:-})
for pair in Bot:LegacyBot BallPath:LegacyBallPath Move:LegacyMove Role:LegacyRole Flight:LegacyFlight Ruse:LegacyRuse FIRST:LEGACY_FIRST SECOND:LEGACY_SECOND THIRD:LEGACY_THIRD F_HIT:LEGACY_F_HIT F_BOOMER:LEGACY_F_BOOMER F_PINCH:LEGACY_F_PINCH F_WHEELS:LEGACY_F_WHEELS F_SAVE:LEGACY_F_SAVE R_NONE:LEGACY_R_NONE R_MISS:LEGACY_R_MISS R_BUMP:LEGACY_R_BUMP BOT_SKILLS:LEGACY_BOT_SKILLS predictBall:legacyPredictBall timeCars:legacyTimeCars sharePlans:legacySharePlans foresight:legacyForesight strike:legacyStrike; do
    LEGACY+=("-D${pair/:/=}")
done
for f in bot foresight; do
    "$CXX" "${F[@]}" "${LEGACY[@]}" -Isrc -c "$O/legacy/$f.cpp" -o "$O/legacy_$f.o"
done
for f in physics arena_mesh bot foresight; do
    "$CXX" "${F[@]}" -c "src/$f.cpp" -o "$O/$f.o"
done
"$CXX" "${F[@]}" -I"$O" -Isrc -c tests/bot_league.cpp -o "$O/league.o"
"$CXX" "$O"/third_party*.o "$O"/{physics,arena_mesh,bot,foresight,legacy_bot,legacy_foresight,league}.o -o "$O/league"
if (( $# )); then exec "$O/league" "$@"; fi
