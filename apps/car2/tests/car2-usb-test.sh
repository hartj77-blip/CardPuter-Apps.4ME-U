#!/usr/bin/env bash
# Checks zeroos-car2-usb's modes (files/zeroos-car2-usb) with systemctl,
# modprobe, insmod and the kernel's gadget folder standing in as stubs: that
# it takes the mode Car v2 named, sets up the right thing, says so, and
# takes it away again; and that it takes the port from the first Car app.
#   apps/car2/tests/car2-usb-test.sh
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/udc/fe980000.usb" "$T/run" "$T/var" "$T/ipod"
# systemctl: notes what it was asked; the first Car app's mode is on while
# $T/old-on exists.
cat > "$T/bin/systemctl" <<STUB
#!/bin/sh
echo "systemctl \$*" >> "$T/calls"
case "\$*" in
  "-q is-active zeroos-usb-stick.service") [ -e "$T/old-on" ] && exit 0; exit 3 ;;
  *is-active*) exit 3 ;;
esac
exit 0
STUB
for tool in modprobe insmod rmmod runuser; do
    printf '#!/bin/sh\necho "%s $*" >> "%s/calls"\n' "$tool" "$T" > "$T/bin/$tool"
done
printf '#!/bin/sh\nexit 0\n' > "$T/bin/pw-record"
cp "$T/bin/pw-record" "$T/bin/aplay"
chmod +x "$T/bin/"*
export PATH="$T/bin:$PATH"
export ZEROOS_CAR_STATE="$T/run/state" ZEROOS_CAR_MODE_STATE="$T/run/mode" ZEROOS_CAR_MODE_FILE="$T/asked"
export ZEROOS_CAR_DIR="$T/var" ZEROOS_CAR_GADGET="$T/gadget" ZEROOS_CAR_UDC_DIR="$T/udc" ZEROOS_MUSIC="$T/Music"
export ZEROOS_CAR_IPOD_DIR="$T/ipod" ZEROOS_CAR_KERNEL=1.2.3-test ZEROOS_CAR_IPOD_CONF="$T/ipod.conf"
S="$HERE/../files/zeroos-car2-usb"
fails=0
is() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi; }
called() { if grep -qxF "$2" "$T/calls" 2>/dev/null; then echo "ok   $1"; else echo "FAIL $1: no '$2' in: $(tr '\n' ';' < "$T/calls" 2>/dev/null)"; fails=$((fails + 1)); fi; }
state() { cat "$T/run/state" 2>/dev/null || echo none; }
fresh() { rm -rf "$T/calls" "$T/gadget" "$T/run/"* "$T/old-on"; }

# USB stick mode: a stick made from ~/Music, offered read-only.
mkdir -p "$T/Music/Album"
head -c 4096 /dev/urandom > "$T/Music/Album/01 Song.mp3"
fresh; echo files > "$T/asked"
"$S" start
is "files: ready" "$(state)" ready
is "files: the mode is told" "$(cat "$T/run/mode")" files
is "files: the car is offered the image" "$(cat "$T/gadget/functions/mass_storage.0/lun.0/file")" "$T/var/music.img"
is "files: read-only" "$(cat "$T/gadget/functions/mass_storage.0/lun.0/ro")" 1
is "files: on the device port" "$(cat "$T/gadget/UDC")" fe980000.usb
is "files: the song is on the stick" "$(MTOOLS_SKIP_CHECK=1 mdir -b -i "$T/var/music.img@@1048576" ::/Album 2>/dev/null | tr 'a-z' 'A-Z')" "::/ALBUM/01 SONG.MP3"
"$S" stop
is "files: stopped, nothing is said" "$(state)$(cat "$T/run/mode" 2>/dev/null)" none
is "files: the port is given back" "$(cat "$T/gadget/UDC" 2>/dev/null)" ""

# "live" (USB live sound, only in the first Car app) is the stick here.
fresh; echo live > "$T/asked"
"$S" start
is "live is no mode here: the stick" "$(cat "$T/run/mode")" files

# The first Car app's mode is on: it is stopped first, the port being one.
fresh; : > "$T/old-on"
"$S" start
called "the first Car app's mode is stopped" "systemctl stop zeroos-usb-stick.service"
fresh
"$S" start
if grep -q "stop zeroos-usb-stick" "$T/calls"; then is "...only when it is on" yes no; else is "...only when it is on" no no; fi
"$S" stop

# iPod mode: no driver for this kernel.
fresh; echo ipod > "$T/asked"
if "$S" start 2>/dev/null; then is "ipod: no driver fails" yes no; else is "ipod: no driver fails" no no; fi
is "ipod: and says so" "$(state)" "error: iPod mode isn't built for this kernel (1.2.3-test)"
is "ipod: the mode is told" "$(cat "$T/run/mode")" ipod

# Anything else in the file is USB stick mode; with no music that fails, as it always did.
rm -rf "$T/Music" "$T/var/"*
fresh; printf 'ipod; reboot\n' > "$T/asked"
"$S" start 2>/dev/null || true
is "an odd word is the stick" "$(cat "$T/run/mode")" files
fresh; rm -f "$T/asked"
"$S" start 2>/dev/null || true
is "no word is the stick" "$(cat "$T/run/mode")" files
is "the stick with no music says so" "$(state)" "error: no Music folder"

# No device port (the switch is on Host).
fresh; echo ipod > "$T/asked"; rmdir "$T/udc/fe980000.usb"
"$S" start 2>/dev/null || true
is "no device port" "$(state)" "error: no USB device port: set the switch on the left to Slave"

[ "$fails" = 0 ] || exit 1
echo "car2-usb-test: all passed"
