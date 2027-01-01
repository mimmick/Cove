#!/bin/bash
# Works out again which triangles of the vehicles can be seen. Run it after every change to src/vehicles.h
set -euo pipefail
cd "$(dirname "$0")/.."
[ -f src/vehicles_show.h ] || printf '#pragma once\nstruct Shows { int triangles; uint32_t bits[34]; };\nconstexpr Shows SHOWS[3][16] = {};\n' > src/vehicles_show.h
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
clang++ -std=c++20 -O2 -w tools/shows.cpp -o "$T/shows"
"$T/shows" > "$T/out.h"
mv "$T/out.h" src/vehicles_show.h
