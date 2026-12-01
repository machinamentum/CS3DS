#!/bin/sh
# Build CSPSP for Nintendo Wii U.
#
# Requirements: devkitPro with devkitPPC + wut (wiiu-dev group) and ppc-zlib.
#
# Output: jge/Projects/cspsp/cspsp_wiiu.rpx  (Tiramisu / HBL)
#         jge/Projects/cspsp/cspsp_wiiu.wuhb (Aroma)
# Game data goes in sd:/wiiu/apps/cspsp/ (same files as sdmc:/3ds/cspsp/).
#
# Video: SDL2 (GX2) on TV + GamePad. Audio: NULL backend for now.
# Requires the wiiu-sdl2 package.
set -e

: "${DEVKITPRO:=/opt/devkitpro}"
: "${DEVKITPPC:=$DEVKITPRO/devkitPPC}"
export DEVKITPRO DEVKITPPC
export PATH="$DEVKITPRO/tools/bin:$DEVKITPPC/bin:$PATH"

ROOT="$(cd "$(dirname "$0")" && pwd)"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"

echo "== building libJGE (Wii U)"
make -C "$ROOT/jge/JGE" -f Makefile.wiiu -j"$JOBS"

echo "== building cspsp (Wii U)"
make -C "$ROOT/jge/Projects/cspsp" -f Makefile.wiiu -j"$JOBS"

echo
echo "Done: $ROOT/jge/Projects/cspsp/cspsp_wiiu.rpx"
echo "      $ROOT/jge/Projects/cspsp/cspsp_wiiu.wuhb"
