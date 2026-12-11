#!/usr/bin/env bash
# Run the host-side tests, then cross-compile and package the app.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
. "$HERE/common.sh"

setup_toolchain_env

FBINK_DIR="${FBINK_DIR:-$(cat "$HOME/.edh-fbink-dir" 2>/dev/null || echo "$HOME/FBInk")}"
[ -f "$FBINK_DIR/Release/libfbink.a" ] \
    || die "No libfbink.a in $FBINK_DIR/Release. Run scripts/build-fbink.sh first."

cd "$REPO"

# Native tests first: they need no cross compiler, and a failure here means
# the problem is the code or the host build, not the toolchain.
say "Running host-side tests"
make test

say "Cross-compiling and packaging"
make package FBINK_DIR="$FBINK_DIR" CROSS_PREFIX="$CROSS_PREFIX"

say "Done. Artefacts:"
ls -la out/edhlife out/edhlife-kual.zip
