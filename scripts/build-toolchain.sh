#!/usr/bin/env bash
# Build the cross toolchain for the Kindle Touch.
#
# Takes 30-60 minutes: it compiles binutils, GCC and glibc from source.
# Long silences are expected.
set -euo pipefail

TOOLS_DIR="${TOOLS_DIR:-$HOME/toolchain-src}"
XTOOLS="${XTOOLS:-$HOME/x-tools}"

die() { echo "ERROR: $*" >&2; exit 1; }
say() { echo "==> $*"; }

[ "$(id -u)" -eq 0 ] && die "crosstool-ng refuses to run as root. Use the 'builder' user."

# A GCC build needs real room; failing here is cheaper than failing in an hour.
avail_kb=$(df -Pk "$HOME" | awk 'NR==2 {print $4}')
if [ "$avail_kb" -lt 10000000 ]; then
    echo "WARNING: only $((avail_kb / 1024 / 1024)) GB free in $HOME; ~10 GB recommended." >&2
fi

if [ -d "$XTOOLS" ] && [ -n "$(ls -A "$XTOOLS" 2>/dev/null)" ]; then
    say "Toolchain already present in $XTOOLS; skipping build."
    ls -1 "$XTOOLS"
    exit 0
fi

mkdir -p "$TOOLS_DIR"
cd "$TOOLS_DIR"

if [ ! -d koxtoolchain ]; then
    say "Cloning koxtoolchain"
    git clone --recursive --depth=1 https://github.com/koreader/koxtoolchain
fi
cd koxtoolchain

# --- Resolve the target name -------------------------------------------------
#
# Published guidance disagrees on whether the Kindle Touch's target is called
# `kindle` or `kindle5`. Rather than guess, inspect gen-tc.sh: the target meant
# for the oldest glibc sets `glibcxx_cv_utimensat=no`, to stop libstdc++
# pulling in a symbol that glibc 2.12 does not have. That is exactly the
# Touch's situation, so that is the target we want.
TARGET="${KOX_TARGET:-}"

if [ -z "$TARGET" ]; then
    for cand in kindle kindle5; do
        if grep -Eq "^[[:space:]]*${cand}[[:space:]]*\)" gen-tc.sh 2>/dev/null; then
            # Look at that case block only, up to its terminating ;;
            block=$(awk -v t="$cand" '
                $0 ~ "^[[:space:]]*"t"[[:space:]]*\\)" {inblock=1}
                inblock {print}
                inblock && /;;/ {exit}
            ' gen-tc.sh)
            if echo "$block" | grep -q "glibcxx_cv_utimensat"; then
                TARGET="$cand"
                say "Chose target '$cand' (its case block sets glibcxx_cv_utimensat, i.e. tuned for the oldest glibc)"
                break
            fi
        fi
    done
fi

if [ -z "$TARGET" ]; then
    for cand in kindle kindle5; do
        if grep -Eq "^[[:space:]]*${cand}[[:space:]]*\)" gen-tc.sh 2>/dev/null; then
            TARGET="$cand"
            say "No glibc marker found; falling back to first available target '$cand'"
            break
        fi
    done
fi

[ -z "$TARGET" ] && die "Could not find a 'kindle' or 'kindle5' target in gen-tc.sh. Run ./gen-tc.sh with no args to see what it offers, and report what you find."

say "Building toolchain for target: $TARGET"
say "This takes 30-60 minutes. Silence is normal. Do not interrupt."
./gen-tc.sh "$TARGET"

[ -d "$XTOOLS" ] || die "gen-tc.sh finished but $XTOOLS does not exist."

PREFIX_DIR=$(ls -1 "$XTOOLS" | head -1)
[ -z "$PREFIX_DIR" ] && die "$XTOOLS is empty after the build."

say "Toolchain built: $PREFIX_DIR"
echo "$PREFIX_DIR" > "$HOME/.edh-toolchain-prefix"
say "Prefix recorded in ~/.edh-toolchain-prefix"
