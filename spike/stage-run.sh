#!/bin/sh
# Stage a writable run directory for the spike host and run it.
# Usage: spike/stage-run.sh <extracted-game-dir> <run-dir> [frames]
# Env: TH075_FORKTEST=1 runs the fork determinism test at the first Fighting frame.
set -eu
game=$1 run=$2 frames=${3:-6000}
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$run/replay"
for f in th075.dat th075bgm.dat th075b.dat; do ln -sf "$game/$f" "$run/$f"; done
cp "$game/th075.exe" "$game/config.ini" "$run/"
cp "$game/全开档/score.dat" "$run/score.dat"
# config.ini byte 86 is the Options-menu difficulty: 3 = Lunatic.
printf '\003' | dd of="$run/config.ini" bs=1 seek=86 conv=notrunc 2>/dev/null
gcc -m32 -O1 -g -mstackrealign -fno-pie -no-pie -D_FILE_OFFSET_BITS=64 -o "$run/th075host" "$here/th075host.c"
cd "$run" && exec ./th075host "$run" "$frames"
