#!/bin/bash
# Build and run the headless checks: physics and autopilot, then observations and rewards.
# Args: [TASK SEED] traces one autopilot flight.
cd "$(dirname "$0")/.." && P=third_party/PufferLib && mkdir -p build
b() { clang -O2 -mavx2 -mfma -fopenmp -Wall -Wno-unused-function -Ienv -I$P/src -I$P/raylib-5.5_linux_amd64/include tools/$1.c -o build/$1 -lm; }
b physics_check & p=$!; b env_check & q=$!; wait $p && wait $q || exit 1
if [ $# -gt 1 ]; then build/physics_check "$@"; exit; fi
build/physics_check; r=$?; build/env_check && exit $r
