#!/usr/bin/env bash
# Shared helpers. Sourced, not executed.

XTOOLS="${XTOOLS:-$HOME/x-tools}"

say() { echo "==> $*"; }
die() { echo "ERROR: $*" >&2; exit 1; }

# Work out the toolchain prefix from what is actually on disk, rather than
# assuming a name. Echoes e.g. "arm-kindle-linux-gnueabi".
detect_prefix() {
    if [ -f "$HOME/.edh-toolchain-prefix" ]; then
        cat "$HOME/.edh-toolchain-prefix"
        return 0
    fi
    if [ -d "$XTOOLS" ]; then
        local p
        p=$(ls -1 "$XTOOLS" 2>/dev/null | head -1)
        if [ -n "$p" ]; then
            echo "$p"
            return 0
        fi
    fi
    return 1
}

# Put the toolchain on PATH and export CROSS_TC / CROSS_PREFIX.
setup_toolchain_env() {
    local prefix
    prefix=$(detect_prefix) || die "No toolchain found in $XTOOLS. Run scripts/build-toolchain.sh first."

    export CROSS_TC="$prefix"
    export CROSS_PREFIX="${prefix}-"
    export PATH="$XTOOLS/$prefix/bin:$PATH"

    command -v "${prefix}-g++" >/dev/null 2>&1 \
        || die "${prefix}-g++ is not on PATH after adding $XTOOLS/$prefix/bin"

    say "Toolchain: $prefix"
}
