#!/usr/bin/env bash
# Checks zeroos-car2-voice (Directions as text) with the recognizer and
# pw-record standing in as stubs: that it doesn't run while switched off,
# records the sound output only while something plays (or Bluetooth is on)
# and stops a while after, follows iPod mode to its copy of the sound, and
# ends (and clears the last direction) when switched off.
#   apps/car2/tests/car2-voice-test.sh
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
pids=""
trap 'kill $pids 2>/dev/null || true; rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/lib" "$T/model" "$T/run" "$T/asound/card0/pcm0p/sub0" "$T/asound/card0/pcm0c/sub0" "$T/rfkill/rfkill0"
# The sound device (its playing side and its recording side) and the Bluetooth switch.
echo closed > "$T/asound/card0/pcm0p/sub0/status"
echo "state: RUNNING" > "$T/asound/card0/pcm0c/sub0/status"
echo bluetooth > "$T/rfkill/rfkill0/type"; echo 1 > "$T/rfkill/rfkill0/soft"
# The recognizer: says what it was given, then waits as the real one does.
cat > "$T/bin/listen" <<STUB
#!/bin/bash
echo "listen \$*" >> "$T/calls"
echo "In 500 feet, turn left" > "$T/run/direction"
exec sleep 600
STUB
cat > "$T/bin/pw-record" <<STUB
#!/bin/sh
echo "pw-record \$*" >> "$T/calls"
exec sleep 600
STUB
chmod +x "$T/bin/"*
: > "$T/lib/libvosk.so"
export PATH="$T/bin:$PATH" ZEROOS_CAR2_VOICE_RUN="$T/run" ZEROOS_CAR2_VOICE_SETTING="$T/setting" \
    ZEROOS_CAR_MODE_STATE="$T/mode" ZEROOS_CAR_STATE="$T/state" ZEROOS_CAR2_VOICE_LIB="$T/lib/libvosk.so" \
    ZEROOS_CAR2_VOICE_MODEL="$T/model" ZEROOS_CAR2_VOICE_BIN="$T/bin/listen" \
    ZEROOS_CAR2_VOICE_ASOUND="$T/asound" ZEROOS_CAR2_VOICE_RFKILL="$T/rfkill" ZEROOS_CAR2_VOICE_KEEP=5
V="$HERE/../files/zeroos-car2-voice"
fails=0
is() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi; }
# Waits up to 6 s for the calls file to have $1 lines.
calls_reach() { for _ in $(seq 60); do [ "$(cat "$T/calls" 2>/dev/null | wc -l)" -ge "$1" ] && return 0; sleep 0.1; done; return 1; }

# Which sound it would listen to.
is "no USB mode: the output" "$("$V" source)" output
echo files > "$T/mode"; echo ready > "$T/state"
is "USB stick mode: the output" "$("$V" source)" output
echo ipod > "$T/mode"
is "iPod mode: the copy of the car's sound" "$("$V" source)" ipod
echo "error: the iPod driver didn't load" > "$T/state"
is "iPod mode that failed: the output" "$("$V" source)" output
rm -f "$T/mode" "$T/state"

# Switched off: not wanted (the service's ExecCondition), and "run" ends at once.
if "$V" wanted; then is "switched off: not wanted" yes no; else is "switched off: not wanted" no no; fi
echo off > "$T/setting"
if "$V" wanted; then is "\"off\": not wanted" yes no; else is "\"off\": not wanted" no no; fi
if timeout 5 "$V" run 2> "$T/log"; then is "switched off: run ends" yes yes; else is "switched off: run ends" no yes; fi
is "...with nothing listening" "$(cat "$T/calls" 2>/dev/null)" ""

# The service, switched on.
echo on > "$T/setting"
if "$V" wanted; then is "switched on: wanted" yes yes; else is "switched on: wanted" no yes; fi
"$V" run 2> "$T/log" &
pids=$!
runner=$pids
sleep 3
is "switched on, nothing plays (a recording doesn't count): nothing listens" "$(cat "$T/calls" 2>/dev/null)" ""
echo "state: RUNNING" > "$T/asound/card0/pcm0p/sub0/status"
calls_reach 2 || true
is "something plays: records the output" "$(grep -c pw-record "$T/calls" 2>/dev/null)" 1
is "...passively, not keeping the output awake" "$(grep -c "pw-record.*node.passive=true" "$T/calls")" 1
is "...and listens at 16 kHz" "$(grep -c -- "--out $T/run/direction$" "$T/calls")" 1
echo closed > "$T/asound/card0/pcm0p/sub0/status"
for _ in $(seq 100); do grep -q "nothing played" "$T/log" && break; sleep 0.1; done
is "nothing played for a while: stops" "$(grep -c "nothing played" "$T/log")" 1
is "...and the recorder with it" "$(pgrep -f "$T/bin/listen" | wc -l)" 0
echo 0 > "$T/rfkill/rfkill0/soft"
calls_reach 4 || true
is "Bluetooth on (a Bluetooth car's sound isn't in /proc/asound): records again" "$(grep -c pw-record "$T/calls")" 2
echo 1 > "$T/rfkill/rfkill0/soft"
echo ipod > "$T/mode"; echo ready > "$T/state"
# iPod mode's sound starts: it opens the pipe, as zeroos-car2-usb does.
for _ in $(seq 50); do [ -p "$T/run/voice.fifo" ] && break; sleep 0.1; done
sleep 600 > "$T/run/voice.fifo" &
pids="$pids $!"
calls_reach 5 || true
is "iPod mode: listens to the copy, 44.1 kHz stereo" "$(grep -c -- "--rate 44100 --channels 2" "$T/calls")" 1
is "...through the pipe it is copied into" "$([ -p "$T/run/voice.fifo" ] && echo pipe)" pipe
echo off > "$T/setting"
sleep 3
is "switched off: the last direction is cleared" "$([ -e "$T/run/direction" ] && echo there || echo gone)" gone
is "...and the listener has stopped" "$(pgrep -f "sleep 600" -P "$(pgrep -f "$T/bin/listen" | tr '\n' ',' | sed 's/,$//')" 2>/dev/null | wc -l)" 0
grep -q "switched off" "$T/log" && echo "ok   ...and says so" || { echo "FAIL no 'switched off' in: $(cat "$T/log")"; fails=$((fails + 1)); }
is "...and the service ends" "$(kill -0 "$runner" 2>/dev/null && echo running || echo ended)" ended
kill $pids 2>/dev/null || true; wait 2>/dev/null || true; pids=""

# Not installed: says so and stops.
if ZEROOS_CAR2_VOICE_MODEL="$T/none" "$V" run 2> "$T/log2"; then is "no model: fails" yes no; else is "no model: fails" no no; fi
grep -q "isn't installed" "$T/log2" && echo "ok   ...and says why" || { echo "FAIL said: $(cat "$T/log2")"; fails=$((fails + 1)); }

[ "$fails" = 0 ] || exit 1
echo "car2-voice-test: all passed"
