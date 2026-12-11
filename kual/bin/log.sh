#!/bin/sh
# Debug-build helper, run from the KUAL menu: turn the diagnostic log on or off,
# or clear it. Logging is on while ../debug exists.
DIR="$(cd "$(dirname "$0")/.." && pwd)"

say() {
    # Show a line on screen when eips is around; harmless when it isn't.
    [ -x /usr/sbin/eips ] && eips 1 38 "$1                              " >/dev/null 2>&1
    echo "$1"
}

case "$1" in
    on)    touch "$DIR/debug" && say "EDH log: ON  -> extensions/edhlife/log.txt" ;;
    off)   rm -f "$DIR/debug" && say "EDH log: OFF" ;;
    clear) rm -f "$DIR/log.txt" "$DIR/log.old.txt" && say "EDH log: cleared" ;;
    *)     echo "usage: $0 on|off|clear" >&2; exit 2 ;;
esac
