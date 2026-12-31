#!/usr/bin/env bash
# Checks zeroos-car2-wifi (Wi-Fi off while a phone's music plays, connected
# or not) with nmcli, busctl and bluetoothctl standing in as stubs.
#   apps/car2/tests/car2-wifi-test.sh
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/state"
cat > "$T/bin/nmcli" <<STUB
#!/bin/sh
case "\$*" in
  "-t radio wifi") cat "$T/radio" ;;
  "radio wifi on") echo enabled > "$T/radio"; echo on >> "$T/calls" ;;
  "radio wifi off") echo disabled > "$T/radio"; echo off >> "$T/calls" ;;
  "-t -f TYPE,STATE device") echo "wifi:\$(cat "$T/wifi")"; echo "loopback:connected (externally)" ;;
esac
STUB
cat > "$T/bin/busctl" <<STUB
#!/bin/sh
echo busctl >> "$T/asked"
case "\$*" in
  *tree*) [ -s "$T/status" ] && printf '/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF\n/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF/player0\n' ;;
  *get-property*) echo "s \"\$(cat "$T/status")\"" ;;
esac
STUB
cat > "$T/bin/bluetoothctl" <<'STUB'
#!/bin/sh
[ "$1" = devices ] && { echo "Device AA:BB:CC:DD:EE:FF Someone's"; exit; }
printf 'Device AA:BB:CC:DD:EE:FF\n\tIcon: phone\n'
STUB
# systemctl: the first Car app's watcher runs while $T/other exists; the
# units named in $T/enabled are enabled.
cat > "$T/bin/systemctl" <<STUB
#!/bin/sh
case "\$*" in
  *is-enabled*) grep -qx "\$3" "$T/enabled" ;;
  *) [ -e "$T/other" ] ;;
esac
STUB
chmod +x "$T/bin/"*
echo zeroos-car2-wifi.service > "$T/enabled"
# Bluetooth switched on, as /sys shows it.
mkdir -p "$T/rfkill/rfkill0" "$T/rfkill/rfkill1"
echo wlan > "$T/rfkill/rfkill0/type"; echo 0 > "$T/rfkill/rfkill0/soft"
echo bluetooth > "$T/rfkill/rfkill1/type"; echo 0 > "$T/rfkill/rfkill1/soft"
# One Bluetooth connection open, as /sys shows it.
mkdir -p "$T/bt/hci0" "$T/bt/hci0:11"
export PATH="$T/bin:$PATH" ZEROOS_CAR_WIFI_STATE="$T/state" ZEROOS_CAR_WIFI_GRACE=3 ZEROOS_CAR_WIFI_RFKILL="$T/rfkill" ZEROOS_CAR_WIFI_BT="$T/bt"
W="$HERE/../files/zeroos-car2-wifi"
fails=0
check() { if [ "$(cat "$T/radio")" = "$2" ]; then echo "ok   $1"; else echo "FAIL $1 (Wi-Fi $(cat "$T/radio"), wanted $2)"; fails=$((fails + 1)); fi; }
set_() { echo "$1" > "$T/radio"; echo "$2" > "$T/wifi"; echo "$3" > "$T/status"; : > "$T/calls"; rm -f "$T/state"/*; }
once() { "$W" once >/dev/null; }

set_ enabled disconnected playing; once
check "playing, Wi-Fi not connected: off" disabled
echo paused > "$T/status"; once; once
check "paused for a moment: still off" disabled
once
check "paused long enough: on again" enabled

# Connected Wi-Fi makes the music skip too: off as well, and back afterwards.
set_ enabled connected playing; once
check "playing, Wi-Fi connected: off" disabled
echo stopped > "$T/status"; once; once; once
check "...and on again when the music stops" enabled

set_ enabled connecting playing; once
check "playing, Wi-Fi connecting: off" disabled

set_ enabled disconnected paused; once
check "nothing playing: left on" enabled

set_ enabled disconnected playing; once
echo enabled > "$T/radio"; once; once
check "turned on by hand while playing: stays on" enabled
echo stopped > "$T/status"; once; once; once
check "music stopped after that: still on" enabled
[ ! -e "$T/state/wifi-keep" ] && echo "ok   keep forgotten when the music stops" || { echo "FAIL keep kept"; fails=$((fails + 1)); }

set_ disabled disconnected playing; once
check "Wi-Fi already off: not touched" disabled
[ ! -s "$T/calls" ] && echo "ok   ...and never turned on" || { echo "FAIL touched Wi-Fi that was off"; fails=$((fails + 1)); }

set_ enabled disconnected playing; once
: > "$T/status"; "$W" restore >/dev/null
check "restore (service stop, restart): on again" enabled

set_ enabled disconnected playing; echo "Icon: audio-card" > /dev/null
cat > "$T/bin/bluetoothctl" <<'STUB'
#!/bin/sh
[ "$1" = devices ] && { echo "Device AA:BB:CC:DD:EE:FF Someone's"; exit; }
printf 'Device AA:BB:CC:DD:EE:FF\n\tIcon: audio-card\n\tUUID: Audio Sink (0000110b-0000)\n'
STUB
once
check "a car's own player playing: not a phone, left on" enabled

# Bluetooth off: nothing is playing, and BlueZ isn't asked (a question over
# D-Bus would start bluetoothd again, which ZeroOS stops while Bluetooth is off).
cat > "$T/bin/bluetoothctl" <<'STUB'
#!/bin/sh
[ "$1" = devices ] && { echo "Device AA:BB:CC:DD:EE:FF Someone's"; exit; }
printf 'Device AA:BB:CC:DD:EE:FF\n\tIcon: phone\n'
STUB
set_ enabled disconnected playing; once
check "playing: off" disabled
echo 1 > "$T/rfkill/rfkill1/soft"; : > "$T/asked"
once; once; once
check "Bluetooth switched off: the phone is gone, Wi-Fi on again" enabled
[ ! -s "$T/asked" ] && echo "ok   Bluetooth off: BlueZ isn't asked" || { echo "FAIL asked BlueZ with Bluetooth off"; fails=$((fails + 1)); }
set_ enabled disconnected playing; : > "$T/asked"; once
check "Bluetooth off, a stale player: left on" enabled
[ ! -s "$T/asked" ] && echo "ok   ...and still not asked" || { echo "FAIL asked BlueZ with Bluetooth off"; fails=$((fails + 1)); }
echo 0 > "$T/rfkill/rfkill1/soft"; once
check "Bluetooth back on, playing: off" disabled

# The first Car app's watcher running: this one stands aside, and gives
# back what it did itself.
set_ enabled disconnected playing; once
check "playing: off" disabled
: > "$T/other"; once
check "the first Car app's watcher starts: what this did is undone" enabled
set_ enabled disconnected playing; once
check "...and while it runs, Wi-Fi is left to it" enabled
rm -f "$T/other"

# --- When it runs at all: only while a phone is connected.
ok() { if "${@:2}"; then echo "ok   $1"; else echo "FAIL $1"; fails=$((fails + 1)); fi; }
not() { ! "$@"; }
ok "something connected: starts" "$W" wanted
rm -r "$T/bt/hci0:11"
ok "nothing connected: doesn't start" not "$W" wanted
set_ enabled disconnected playing; : > "$T/asked"; once
[ ! -s "$T/asked" ] && echo "ok   nothing connected: BlueZ isn't asked" || { echo "FAIL asked BlueZ with nothing connected"; fails=$((fails + 1)); }
mkdir "$T/bt/hci0:12"
echo > "$T/enabled"
ok "switched off (systemctl disable): doesn't start" not "$W" wanted
printf 'zeroos-car-wifi.service\nzeroos-car2-wifi.service\n' > "$T/enabled"
ok "the first Car app's watcher enabled too: this one doesn't start" not "$W" wanted
echo zeroos-car2-wifi.service > "$T/enabled"
# Runs it, fast (a check every 0.1 s, ending after 5 without a phone).
start() { ZEROOS_CAR_WIFI_INTERVAL=0.1 ZEROOS_CAR_WIFI_IDLE=5 "$W" run >/dev/null 2>&1 & pid=$!; }
running() { kill -0 "$pid" 2>/dev/null; }
ended() { for _ in $(seq 50); do running || return 0; sleep 0.1; done; return 1; }

set_ enabled disconnected paused; start; sleep 2
ok "a phone connected, paused: keeps running" running
: > "$T/status"; sleep 1.5
ok "a phone connected, with no player: keeps running" running
rm -r "$T/bt/hci0:12"
ok "the phone gone: ends by itself" ended
wait "$pid" && echo "ok   ...with success (no restart)" || { echo "FAIL ended with an error"; fails=$((fails + 1)); }

mkdir "$T/bt/hci0:13"
set_ enabled disconnected playing; start; sleep 1
check "running, playing: off" disabled
rm -r "$T/bt/hci0:13"
ok "the phone gone while playing: ends" ended
check "...with Wi-Fi on again first" enabled

cat > "$T/bin/bluetoothctl" <<'STUB'
#!/bin/sh
[ "$1" = devices ] && { echo "Device AA:BB:CC:DD:EE:FF Keyboard"; exit; }
printf 'Device AA:BB:CC:DD:EE:FF\n\tIcon: input-keyboard\n'
STUB
mkdir "$T/bt/hci0:14"; : > "$T/status"; start
ok "only a keyboard connected: ends by itself" ended

mkdir "$T/bt/hci0:15"; : > "$T/other"; start
ok "the first Car app's watcher found running: ends" ended
rm -f "$T/other"

[ "$fails" = 0 ] && echo "car2-wifi-test: all passed" || exit 1
