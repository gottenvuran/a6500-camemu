#!/usr/bin/env bash
# Builds camemu.apk: Java under src/, the emulator wrapper and the camera side under jni/.
# The core itself (Walnut-CGB) lives in third_party/ (scripts/fetch-core.sh) and is included by jni/emu.c.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(dirname "$HERE")"
export CFLAGS_EXTRA="-std=gnu99 -O2 -I$ROOT/third_party/walnut-cgb"
export LDLIBS_EXTRA="-lm -landroid"
"$ROOT/build-apk.sh" "$HERE" camemu "$HERE/camemu.apk"
