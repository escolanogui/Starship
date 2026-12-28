#!/bin/bash
# Download what the project builds on: PufferLib (training and policy code) and raylib (window, input, text).
set -e
cd "$(dirname "$0")"; P=third_party/PufferLib; C=64e45702080a4fd60873ba0fbd0de6f08a16520b; R=raylib-5.5_linux_amd64
[ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] || { echo "Only Linux on x86-64 is supported (WSL2 works)."; exit 1; }
for t in git curl tar clang; do command -v $t >/dev/null || { echo "Please install: $t"; exit 1; }; done
if [ ! -d $P/src ]; then      # only this version, not the long history
    mkdir -p $P; git -C $P init -q; git -C $P fetch -q --depth 1 https://github.com/PufferAI/PufferLib.git $C; git -C $P checkout -q FETCH_HEAD
fi
if [ ! -f $P/$R/lib/libraylib.a ]; then curl -fL https://github.com/raysan5/raylib/releases/download/5.5/$R.tar.gz | tar xz -C $P; fi
echo "Ready. Next: ./build.sh && ./run.sh --policy policies/starship_sync_1b.bin"
