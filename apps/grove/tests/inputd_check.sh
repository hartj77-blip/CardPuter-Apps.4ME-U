#!/usr/bin/env bash
# Test for zeroos-grove-inputd (apps/grove/README.md) with no hardware: start it
# with --dry-run on a socket in a temporary folder, change its settings like the
# Grove app does, and check its replies and that they are kept.
#   apps/grove/tests/inputd_check.sh <path to zeroos-grove-inputd>
set -euo pipefail
D=$1
T=$(mktemp -d)
trap 'kill "${PID:-0}" 2>/dev/null || true; rm -rf -- "${T:?}"' EXIT
start() {
    "$D" --dry-run --socket "$T/s" --state "$T/state" > "$T/out" 2> "$T/err" &
    PID=$!
    for _ in $(seq 50); do [ -S "$T/s" ] && break; sleep 0.1; done
    [ -S "$T/s" ] || { echo "FAIL no socket"; cat "$T/err"; exit 1; }
}
stop() {
    kill "$PID"
    wait "$PID" || true
    rm -f "$T/s"
}
ask() {
    python3 -I - "$T/s" "$@" <<'PY'
import socket, sys
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
f = s.makefile("rw")
for line in sys.argv[2:]:
    f.write(line + "\n"); f.flush()
    print(f.readline().rstrip("\n"))
PY
}
fails=0
expect() {   # expect <what> <pattern> <reply>
    if [[ $3 == $2 ]]; then echo "ok   $1"; else echo "FAIL $1: got '$3'"; fails=$((fails + 1)); fi
}

start
expect "starts with both off" \
    "ok scroll=off scroll_port=cap wheel=updown flip=off push=enter light=battery buttons=off red=esc blue=space scroll_unit=off buttons_unit=off keyboard=off" \
    "$(ask status)"
expect "turns the Scroll on" "ok scroll=on scroll_port=cap wheel=volume * scroll_unit=missing *" \
    "$(ask 'set scroll=on wheel=volume')"
expect "changes the buttons" "ok * buttons=on red=enter blue=tab *" "$(ask 'set buttons=on red=enter blue=tab')"
expect "refuses a wrong key" "error red must be *" "$(ask 'set red=shift')"
expect "refuses a wrong port" "error scroll_port must be *" "$(ask 'set scroll_port=usb')"
expect "refuses a wrong setting" "error unknown setting 'colour'" "$(ask 'set colour=red')"
expect "a bad line changes nothing" "ok scroll=on * wheel=volume * red=enter blue=tab *" "$(ask 'set flip=on wheel=sideways' status | tail -1)"
expect "refuses a wrong command" "error unknown command *" "$(ask frob)"
stop

start
expect "keeps its settings" "ok scroll=on scroll_port=cap wheel=volume flip=off push=enter light=battery buttons=on red=enter blue=tab *" \
    "$(ask status)"
stop

[ "$fails" -eq 0 ] || exit 1
echo "all inputd checks passed"
