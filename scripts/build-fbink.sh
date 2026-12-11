#!/usr/bin/env bash
# Build FBInk as a static library against the cross toolchain.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
. "$HERE/common.sh"

FBINK_DIR="${FBINK_DIR:-$HOME/FBInk}"

setup_toolchain_env

if [ ! -d "$FBINK_DIR" ]; then
    say "Cloning FBInk into $FBINK_DIR"
    git clone --recursive https://github.com/NiLuJe/FBInk "$FBINK_DIR"
fi

cd "$FBINK_DIR"

if [ -f Release/libfbink.a ]; then
    say "libfbink.a already built; skipping. Delete $FBINK_DIR/Release to force a rebuild."
    exit 0
fi

# KINDLE=1   device family
# MINIMAL=1  drop features we don't use
# DRAW=1     rectangle fills
# INPUT=1    touch device discovery
# staticlib  we link libfbink.a, not a shared object. (Not `static`: that
#            also builds the fbink CLI tool, which refuses to build under
#            MINIMAL without bitmap fonts, and which we never ship.)
#
# Deliberately NOT passing LEGACY=1: that means a firmware 2.x build, not an
# old display driver, and is wrong for a FW 5.x Touch.
say "Building FBInk (CROSS_TC=$CROSS_TC)"
make CROSS_TC="$CROSS_TC" KINDLE=1 MINIMAL=1 DRAW=1 INPUT=1 staticlib

[ -f Release/libfbink.a ] || die "Build finished but Release/libfbink.a is missing."

say "Built $FBINK_DIR/Release/libfbink.a"
file Release/libfbink.a || true
echo "$FBINK_DIR" > "$HOME/.edh-fbink-dir"
