#!/bin/bash
# ./build.sh            viewer -> build/viewer
# ./build.sh models     rebuild the GLBs with Blender
# ./build.sh stats      catch rates without graphics -> build/stats
# ./build.sh check      physics and autopilot checks
# ./build.sh puffer     link the env into PufferLib and build its CPU player (add nvcc trainer with: puffer --cuda)
set -e
cd "$(dirname "$0")"; P=third_party/PufferLib; RL=$P/raylib-5.5_linux_amd64; mkdir -p build
case "${1:-viewer}" in
viewer) clang -O2 -g -mavx2 -mfma -fopenmp -Wall -Wno-unused-function -Ienv -I$P/src -I$RL/include tools/viewer.c $RL/lib/libraylib.a -o build/viewer -lGL -lm -lpthread -ldl -lrt -lX11 ;;
stats) clang -O3 -mavx2 -mfma -fopenmp -Wall -Wno-unused-function -Ienv -I$P/src -I$RL/include tools/stats.c -o build/stats -lm ;;
models) blender -b --factory-startup -P tools/blender/build_models.py 2>&1 | grep -E "MODEL|Error" ;;
check) tools/check.sh ;;
puffer) ln -sfn ../../../env $P/ocean/starship; ln -sfn ../../../resources/starship $P/resources/starship; ln -sfn ../../../config/starship.ini $P/config/starship.ini
    cd $P && if [ "$2" = "--cuda" ]; then ./build.sh starship; else ./build.sh starship --cpu; fi ;;
esac
