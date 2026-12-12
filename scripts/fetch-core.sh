#!/usr/bin/env bash
# Downloads Walnut-CGB v1.2.4 (MIT), checks its sha256 and unpacks the files we use into third_party/walnut-cgb/.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
URL="https://github.com/Mr-PauI/Walnut-CGB/archive/refs/tags/v1.2.4.tar.gz"
SHA="688fdc1a676725b987a106683d4dd28b429e51d050b0fe4f7dac5d2482b592fa"
OUT="$ROOT/third_party/walnut-cgb"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
curl -fsSL -o "$TMP/core.tar.gz" "$URL"
echo "$SHA  $TMP/core.tar.gz" | sha256sum -c --quiet - && echo "sha256 ok"
mkdir -p "$TMP/x" && tar -xzf "$TMP/core.tar.gz" -C "$TMP/x"
S="$TMP/x/Walnut-CGB-1.2.4"
rm -rf "$OUT"; mkdir -p "$OUT/minigb_apu" "$OUT/test" "$OUT/examples"
cp "$S/walnut_cgb.h" "$S/LICENSE" "$OUT/"
cp "$S/examples/sdl2/minigb_apu/minigb_apu.c" "$S/examples/sdl2/minigb_apu/minigb_apu.h" "$OUT/minigb_apu/"
cp "$S/examples/sdl2/minigb_apu/LICENSE" "$OUT/minigb_apu/LICENSE" 2>/dev/null || true
mkdir -p "$OUT/extras" && cp "$S/extras/sgb.h" "$OUT/extras/"
cp "$S/test/cpu_instrs.h" "$S/test/instr_timing.h" "$S/test/dmg-acid2.gb.h" "$OUT/test/"
cp "$S/examples/sdl2/walnut_sdl.c" "$OUT/examples/" 2>/dev/null || cp "$S"/examples/sdl2/*.c "$OUT/examples/"
echo "unpacked into $OUT"
