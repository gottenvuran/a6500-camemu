#!/usr/bin/env bash
# The camera's Cortex-A5 has no NEON: one NEON instruction oopses the kernel, which reboots the camera.
# Fails if the built library holds NEON instructions, d16-d31, or hardware divide.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OD="$ROOT/tools/android-sdk/ndk/23.2.8568313/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-objdump"
D="$(mktemp)"; trap 'rm -f "$D"' EXIT
"$OD" -d --no-show-raw-insn "$ROOT/app/build/apk/lib/armeabi-v7a/libcamemu.so" > "$D"
q=$(grep -cE '\bq[0-9]+\b' "$D" || true)
hi=$(grep -cE '\bd(1[6-9]|2[0-9]|3[01])\b' "$D" || true)
div=$(grep -cE '\b(sdiv|udiv)\b' "$D" || true)
neon=$(grep -cE '\bv[a-z0-9]+\.(i8|i16|i32|i64|s8|s16|u8|u16|p8)\b|\bvld[1-4]|\bvst[1-4]' "$D" || true)
echo "q registers: $q, d16-d31: $hi, sdiv/udiv: $div, NEON data types/loads: $neon"
[ "$q$hi$div$neon" = "0000" ]
