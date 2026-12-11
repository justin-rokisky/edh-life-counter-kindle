#!/bin/sh
# Launcher for the EDH life counter.
#
# Two things matter here and neither is optional:
#
#  1. We re-exec under setsid. KUAL runs its actions inside the framework's own
#     process group, so stopping the framework from a child would kill this
#     script along with it.
#  2. Restoring the UI happens in a trap, not at the end of the script. If the
#     binary segfaults, the Kindle still comes back.

DIR="$(cd "$(dirname "$0")/.." && pwd)"

# Logging is on only while the `debug` marker file exists (debug builds ship
# with it; toggle it from the KUAL menu or by deleting it over USB). Release
# builds have no marker and the binary has logging compiled out.
if [ -f "$DIR/debug" ]; then
    LOG="$DIR/log.txt"
    # Keep the userstore tidy: one previous log, ~512 KB each.
    if [ -z "$EDH_DETACHED" ] && [ -f "$LOG" ]; then
        size=$(wc -c <"$LOG" 2>/dev/null | tr -d ' ')
        [ "${size:-0}" -gt 524288 ] && mv -f "$LOG" "$DIR/log.old.txt"
    fi
    EDH_LOG_FILE="$LOG" export EDH_LOG_FILE
else
    LOG=/dev/null
fi

if [ -z "$EDH_DETACHED" ]; then
    EDH_DETACHED=1 export EDH_DETACHED
    setsid "$0" "$@" >>"$LOG" 2>&1 &
    exit 0
fi

# Firmware generations differ in how the UI is managed. Detect, don't assume.
if [ -x /etc/init.d/framework ]; then
    STOP_UI="/etc/init.d/framework stop"
    START_UI="/etc/init.d/framework start"
else
    STOP_UI="stop lab126_gui"
    START_UI="start lab126_gui"
fi

restore() {
    lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
    $START_UI 2>/dev/null
}
trap restore EXIT INT TERM HUP

echo "--- $(date) starting ---"

# The userstore is FAT, so a file copied over USB may arrive without its
# execute bit. Set it here rather than making the user open a shell to do it.
chmod +x "$DIR/bin/edhlife" 2>/dev/null

# Everything the hardware probe would have told you, recorded on every run:
# the app prints its framebuffer and touch findings to stderr, which lands in
# this log. Replug and open it to read them; no SSH needed.
echo "--- device ---"
uname -a 2>/dev/null
cat /etc/prettyversion.txt 2>/dev/null
[ -x /usr/sbin/eips ] && fbset 2>/dev/null | head -5
ls -l /dev/input/ 2>/dev/null
cat /proc/bus/input/devices 2>/dev/null | grep -E "^N:|^H:"
echo "args: $*"

# Without this the device suspends mid-game and stops responding to touch.
lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null

$STOP_UI 2>/dev/null
sleep 2  # let the UI release the framebuffer before we draw over it

EDH_STATE="$DIR/state.txt" export EDH_STATE
"$DIR/bin/edhlife" "$@"

echo "--- exited with $? ---"
