#!/bin/sh
# Build CS3DS as an installable .cia.
#
# Requirements: everything build_3ds.sh needs, plus makerom and bannertool
# (looked up in ./tools, then in PATH).
#
# Inputs:  cia/cspsp.rsf, cia/banner.png (256x128), cia/audio.wav,
#          jge/Projects/cspsp/icon_3ds.png (48x48)
# Output:  cspsp.cia
#
# The game data is NOT inside the .cia: copy the game folder to
# sdmc:/3ds/cspsp/ exactly as for the .3dsx.
set -e

ROOT="$(cd "$(dirname "$0")" && pwd)"
PATH="$ROOT/tools:$PATH"
export PATH

for tool in makerom bannertool; do
    command -v "$tool" >/dev/null 2>&1 || { echo "error: $tool not found (put it in $ROOT/tools)"; exit 1; }
done

"$ROOT/build_3ds.sh"

OUT="$ROOT/cia/build"
mkdir -p "$OUT"

echo "== banner and icon"
bannertool makebanner -i "$ROOT/cia/banner.png" -a "$ROOT/cia/audio.wav" -o "$OUT/banner.bnr" >/dev/null
bannertool makesmdh -s "CSPSP" -l "CSPSP for Nintendo 3DS" -p "nataku92 / 3DS port" \
    -i "$ROOT/jge/Projects/cspsp/icon_3ds.png" -o "$OUT/icon.smdh" >/dev/null

echo "== cia"
makerom -f cia -o "$ROOT/cspsp.cia" -target t -exefslogo \
    -elf "$ROOT/jge/Projects/cspsp/cspsp.elf" \
    -rsf "$ROOT/cia/cspsp.rsf" \
    -icon "$OUT/icon.smdh" -banner "$OUT/banner.bnr"

echo
echo "Done: $ROOT/cspsp.cia"
