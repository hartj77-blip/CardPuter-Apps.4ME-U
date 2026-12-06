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
printf 'Device AA:BB:CC:DD:EE:FF\n\tIcon: phone\n'
STUB
# systemctl: the first Car app's watcher runs while $T/other exists.
cat > "$T/bin/systemctl" <<STUB
#!/bin/sh
echo systemctl >> "$T/asked_systemd"
[ -e "$T/other" ]
STUB
chmod +x "$T/bin/"*
# Bluetooth switched on, as /sys shows it.
mkdir -p "$T/rfkill/rfkill0" "$T/rfkill/rfkill1"
echo wlan > "$T/rfkill/rfkill0/type"; echo 0 > "$T/rfkill/rfkill0/soft"
echo bluetooth > "$T/rfkill/rfkill1/type"; echo 0 > "$T/rfkill/rfkill1/soft"
export PATH="$T/bin:$PATH" ZEROOS_CAR_WIFI_STATE="$T/state" ZEROOS_CAR_WIFI_GRACE=3 ZEROOS_CAR_WIFI_RFKILL="$T/rfkill"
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
printf 'Device AA:BB:CC:DD:EE:FF\n\tIcon: audio-card\n\tUUID: Audio Sink (0000110b-0000)\n'
STUB
once
check "a car's own player playing: not a phone, left on" enabled

# Bluetooth off: nothing is playing, and BlueZ isn't asked (a question over
# D-Bus would start bluetoothd again, which ZeroOS stops while Bluetooth is off).
cat > "$T/bin/bluetoothctl" <<'STUB'
#!/bin/sh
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

# Running, with the first Car app's watcher running: systemd is asked once a
# minute (here every 2 s), not every 5 s (here every 0.2 s).
: > "$T/other"; : > "$T/asked_systemd"
ZEROOS_CAR_WIFI_INTERVAL=0.2 ZEROOS_CAR_WIFI_ASIDE=2 "$W" run >/dev/null 2>&1 &
run_pid=$!
sleep 3
kill "$run_pid" 2>/dev/null; wait "$run_pid" 2>/dev/null || true
n=$(wc -l < "$T/asked_systemd")
if [ "$n" -le 3 ]; then echo "ok   standing aside, systemd is asked seldom ($n times in 3 s)"; else echo "FAIL standing aside: systemd asked $n times in 3 s"; fails=$((fails + 1)); fi
rm -f "$T/other"

[ "$fails" = 0 ] && echo "car2-wifi-test: all passed" || exit 1
