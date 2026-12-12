#!/usr/bin/env bash
# Builds and runs the core wrapper tests on the PC (needs third_party/, see scripts/fetch-core.sh).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
mkdir -p build/host
gcc -O2 -std=gnu99 -Wall -Wextra -Wno-unused-parameter -DEMU_TEST -I third_party/walnut-cgb \
    -o build/host/emu_test host/emu_test.c app/jni/emu.c
./build/host/emu_test
