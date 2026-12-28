#!/bin/bash
# Measures every number behind the README graphs into docs/data/*.csv. Uses all cores for a few minutes.
#   tools/measure.sh [FOLDER WITH TRAINING CHECKPOINTS]     without it, only the final policy and the autopilot
set -e
cd "$(dirname "$0")/.."; S=build/stats; P=policies/starship_sync_1b.bin; H=policy,vehicle,dr,wind,fail,flights,rate,crashed,tower,overload,lost
{ echo $H; for t in 0 1; do $S --policy $P --task $t --n 2000; $S --task $t --n 2000; $S --policy $P --task $t --n 1500 --fail 1; $S --task $t --n 1500 --fail 1; done; } > docs/data/summary.csv
{ echo $H; for t in 0 1; do for w in 0 5 10 15 20 25 30; do $S --policy $P --task $t --wind $w; done; done; } > docs/data/wind.csv
if [ -n "$1" ]; then
    { echo $H; i=0; for f in "$1"/*.bin; do i=$((i + 1)); if [ $i -le 24 ] && [ $((i % 2)) = 1 ] || [ $((i % 12)) = 0 ] || [ $i = "$(ls "$1"/*.bin | wc -l)" ]; then for t in 0 1; do $S --policy "$f" --task $t --n 500; done; fi; done; } | sed 's#^[^,]*/0*\([0-9]*\)\.bin#\1#' > docs/data/learning.csv
fi
