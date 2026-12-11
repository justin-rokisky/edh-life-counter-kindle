#!/usr/bin/env bash
# Prove the build is actually usable on the device. Exits non-zero on any
# failure, and says which check failed and why it matters.
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
cd "$REPO"

fails=0
pass() { echo "  PASS  $*"; }
fail() { echo "  FAIL  $*"; fails=$((fails + 1)); }

echo "=== 1. Host-side tests ==="
if make test >/tmp/edh-test.log 2>&1; then
    pass "rotation, hit testing, hold/undo, save format"
else
    fail "make test failed; see /tmp/edh-test.log"
    tail -20 /tmp/edh-test.log
fi

echo "=== 2. Binary architecture ==="
if [ ! -f out/edhlife ]; then
    fail "out/edhlife does not exist"
else
    desc=$(file -b out/edhlife)
    echo "  file: $desc"
    if echo "$desc" | grep -q "ELF 32-bit LSB" && echo "$desc" | grep -q "ARM"; then
        pass "32-bit ARM ELF"
    else
        fail "not a 32-bit ARM ELF — the cross prefix did not take"
    fi
    if echo "$desc" | grep -qi "EABI5"; then
        pass "EABI5"
    else
        echo "  NOTE  no EABI5 in description; check manually"
    fi
    # A hard-float binary will not run on this device's armel userland.
    if echo "$desc" | grep -qi "hard-float"; then
        fail "hard-float ABI — will not run on the Touch"
    else
        pass "not hard-float"
    fi
fi

echo "=== 3. Runtime dependencies ==="
if [ -f out/edhlife ]; then
    prefix=$(cat "$HOME/.edh-toolchain-prefix" 2>/dev/null || true)
    readelf_bin="readelf"
    [ -n "$prefix" ] && command -v "${prefix}-readelf" >/dev/null 2>&1 && readelf_bin="${prefix}-readelf"

    needed=$("$readelf_bin" -d out/edhlife 2>/dev/null | grep NEEDED || true)
    if [ -z "$needed" ]; then
        pass "no dynamic dependencies (fully static)"
    else
        echo "$needed" | sed 's/^/        /'
        # libstdc++ and libgcc must be static; libc/libm/libpthread are fine,
        # they exist on the device.
        if echo "$needed" | grep -qE "libstdc\+\+|libgcc_s"; then
            fail "links libstdc++ or libgcc dynamically — the device's are too old"
        else
            pass "libstdc++ and libgcc are static"
        fi
    fi
fi

echo "=== 4. Package contents ==="
if [ ! -f out/edhlife-kual.zip ]; then
    fail "out/edhlife-kual.zip does not exist"
else
    listing=$(unzip -Z1 out/edhlife-kual.zip 2>/dev/null)
    echo "$listing" | sed 's/^/        /'
    for want in edhlife/bin/edhlife edhlife/bin/launch.sh edhlife/config.xml edhlife/menu.json; do
        if echo "$listing" | grep -qx "$want"; then
            pass "contains $want"
        else
            fail "missing $want"
        fi
    done
fi

echo
if [ "$fails" -eq 0 ]; then
    echo "ALL CHECKS PASSED — out/edhlife-kual.zip is ready to copy to the Kindle."
    exit 0
fi
echo "$fails check(s) failed."
exit 1
