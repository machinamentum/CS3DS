#!/bin/sh
# Build CS3DS (CSPSP for Nintendo 3DS).
#
# Requirements: devkitPro with devkitARM + libctru + citro3d (3ds-dev group).
# zlib is taken from $DEVKITPRO/portlibs/3ds (package 3ds-zlib) if present,
# otherwise it is built locally into ./deps/portlibs.
#
# Output: jge/Projects/cspsp/cspsp.3dsx
set -e

: "${DEVKITPRO:=/opt/devkitpro}"
: "${DEVKITARM:=$DEVKITPRO/devkitARM}"
export DEVKITPRO DEVKITARM
export PATH="$DEVKITPRO/tools/bin:$DEVKITARM/bin:$PATH"

ROOT="$(cd "$(dirname "$0")" && pwd)"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
EXTRA=""

if [ ! -f "$DEVKITPRO/portlibs/3ds/include/zlib.h" ]; then
    EXTRA="$ROOT/deps/portlibs"
    if [ ! -f "$EXTRA/lib/libz.a" ]; then
        echo "== building zlib for 3DS (no 3ds-zlib package found)"
        mkdir -p "$ROOT/deps"
        [ -d "$ROOT/deps/zlib-src" ] || git clone -q --depth 1 -b v1.3.1 https://github.com/madler/zlib.git "$ROOT/deps/zlib-src"
        (
            cd "$ROOT/deps/zlib-src"
            CHOST=arm-none-eabi \
            CFLAGS="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -O2 -ffunction-sections" \
                ./configure --static --prefix="$EXTRA" >/dev/null
            make -j"$JOBS" libz.a >/dev/null
            make install >/dev/null
        )
    fi
fi

echo "== building libJGE"
make -C "$ROOT/jge/JGE" -f Makefile.3ds PORTLIBS_EXTRA="$EXTRA" -j"$JOBS"

echo "== building cspsp"
make -C "$ROOT/jge/Projects/cspsp" -f Makefile.3ds PORTLIBS_EXTRA="$EXTRA" -j"$JOBS"

echo
echo "Done: $ROOT/jge/Projects/cspsp/cspsp.3dsx"
