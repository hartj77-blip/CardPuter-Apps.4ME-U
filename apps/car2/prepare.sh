#!/usr/bin/env bash
# Car v2's outside parts (README.md), into $WORK/voice and $WORK/ipod, each
# kept if it is already there.
#
# Directions as text, into $WORK/voice: Vosk's speech recognizer
# (github.com/alphacep/vosk-api, its library built for arm64) and its small
# US English model (alphacephei.com/vosk/models), both as released, checked
# against the checksums below.
#
# iPod mode's two, into $WORK/ipod:
#   - the kernel driver that makes the USB port look like an iPod
#     (github.com/oandrew/ipod-gadget), for the one kernel ZeroOS runs;
#   - the program that speaks the iPod's protocol to the car: ipod/client/,
#     ours, built on the protocol library github.com/oandrew/ipod (with
#     three files of its example program, cmd/ipod: the iPod's identity and
#     its log format). Its tests run first.
# The two projects are fetched at one commit each, named below.
#
# Needs: git, curl, dpkg-deb, make, gcc-14 and go. On a PC (not
# arm64) also gcc-14-aarch64-linux-gnu, qemu-user-static and
# libc6-arm64-cross: the kernel's build helpers are arm64 programs.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$WORK/ipod

# The kernel of the ZeroOS image. The image holds that package (M5's board
# drivers are built for it too), so a device stays on it; on any other
# kernel the Car app says iPod mode isn't built for it.
KERNEL_BASE=6.18.39+rpt
KERNEL=$KERNEL_BASE-rpi-v8
KERNEL_DEB=6.18.39-1+rpt1
POOL=http://archive.raspberrypi.com/debian/pool/main/l/linux
GADGET_URL=https://github.com/oandrew/ipod-gadget
GADGET_COMMIT=ece6b7b0b29dacb7be0cf9f6436fc390892969e8
CLIENT_URL=https://github.com/oandrew/ipod
CLIENT_COMMIT=3762132cc9ad94c5301dddb9365a923350e0020f

# --- Directions as text. The release files, by checksum.
VOSK_VERSION=0.3.45
VOSK_URL=https://github.com/alphacep/vosk-api/releases/download/v$VOSK_VERSION/vosk-linux-aarch64-$VOSK_VERSION.zip
VOSK_SHA256=45e95d37755deb07568e79497d7feba8c03aee5a9e071df29961aa023fd94541
VOSK_LICENSE_URL=https://raw.githubusercontent.com/alphacep/vosk-api/v$VOSK_VERSION/COPYING
VOSK_LICENSE_SHA256=bb618af833c817ab01c1564bd3ec75ba4b4f9cf30910a4a2168e30a674ee8cc6
MODEL=vosk-model-small-en-us-0.15
MODEL_URL=https://alphacephei.com/vosk/models/$MODEL.zip
MODEL_SHA256=30f26242c4eb449f948e42cb302dd7a686cb29a3423a8367f99ff41780942498
VOICE=$WORK/voice
if [ "$(cat "$VOICE/stamp" 2>/dev/null)" != "$VOSK_SHA256 $MODEL_SHA256" ] || [ ! -f "$VOICE/libvosk.so" ]; then
    for tool in curl python3 file; do
        command -v "$tool" >/dev/null || { echo "error: Car v2's prepare.sh needs $tool" >&2; exit 1; }
    done
    rm -rf "$VOICE"
    mkdir -p "$VOICE/dl"
    get() {   # URL SHA256 FILE
        curl -fsSL --retry 3 -o "$3" "$1"
        echo "$2  $3" | sha256sum -c --quiet - || { echo "error: $1 isn't the file named here" >&2; exit 1; }
    }
    get "$VOSK_URL" "$VOSK_SHA256" "$VOICE/dl/vosk.zip"
    get "$VOSK_LICENSE_URL" "$VOSK_LICENSE_SHA256" "$VOICE/LICENSE.vosk"
    get "$MODEL_URL" "$MODEL_SHA256" "$VOICE/dl/model.zip"
    python3 -m zipfile -e "$VOICE/dl/vosk.zip" "$VOICE/dl/"
    mv "$VOICE/dl/vosk-linux-aarch64-$VOSK_VERSION/libvosk.so" "$VOICE/libvosk.so"
    python3 -m zipfile -e "$VOICE/dl/model.zip" "$VOICE/dl/"
    mv "$VOICE/dl/$MODEL" "$VOICE/model"
    case $(file -b "$VOICE/libvosk.so") in *aarch64*) ;; *) echo "error: libvosk.so isn't for arm64" >&2; exit 1 ;; esac
    rm -rf "$VOICE/dl"
    echo "$VOSK_SHA256 $MODEL_SHA256" > "$VOICE/stamp"
fi

# --- iPod mode.
# Built again when this script, the driver's patch or the client changes (the commits are named here).
stamp=$(cat "$0" "$HERE"/ipod/driver.patch "$HERE"/ipod/client/*.go | sha256sum | cut -d' ' -f1)
if [ "$(cat "$OUT/stamp" 2>/dev/null)" = "$stamp" ] && [ -x "$OUT/ipod" ] && [ -f "$OUT/modules/$KERNEL/g_ipod_gadget.ko" ]; then
    exit 0
fi
for tool in git curl dpkg-deb make go; do
    command -v "$tool" >/dev/null || { echo "error: Car v2's prepare.sh needs $tool" >&2; exit 1; }
done
rm -rf "$OUT"
mkdir -p "$OUT/dl" "$OUT/sysroot" "$OUT/modules/$KERNEL"

# fetch URL COMMIT DIR: that one commit, whatever the branches say now.
fetch() {
    git init -q "$3"
    git -C "$3" fetch -q --depth 1 "$1" "$2"
    git -C "$3" -c advice.detachedHead=false checkout -q FETCH_HEAD
    [ "$(git -C "$3" rev-parse HEAD)" = "$2" ] || { echo "error: $1 isn't at $2" >&2; exit 1; }
}

# --- The kernel driver. The kernel's headers and build helpers come from
# Raspberry Pi's packages, unpacked here rather than installed.
while read -r sum deb; do
    curl -fsSL --retry 3 -o "$OUT/dl/$deb" "$POOL/$deb"
    echo "$sum  $OUT/dl/$deb" | sha256sum -c --quiet -
    dpkg-deb -x "$OUT/dl/$deb" "$OUT/sysroot"
done <<LIST
e5e5619d9d048dd43ec5db90a09aeb563596a7b1c4d2bbeeae3f69cec1301813 linux-headers-${KERNEL}_${KERNEL_DEB}_arm64.deb
5904d2c6a3e8fafe75ce3d53d86220b8057290d86cb95a96ad787a6900f4b344 linux-headers-${KERNEL_BASE}-common-rpi_${KERNEL_DEB}_all.deb
e3deb75129c67f0eafe5cec64eccc7ec4601890c25788487209fec1a3f605dad linux-kbuild-${KERNEL_BASE}_${KERNEL_DEB}_arm64.deb
LIST
KDIR=$OUT/sysroot/usr/src/linux-headers-$KERNEL
# Its Makefile names the shared headers by where the package would install them.
sed -i "s#/usr/src/#$OUT/sysroot/usr/src/#g" "$KDIR/Makefile"
cross=()
if [ "$(uname -m)" != aarch64 ]; then
    for tool in aarch64-linux-gnu-gcc-14 qemu-aarch64-static; do
        command -v "$tool" >/dev/null || { echo "error: building Car v2's iPod driver on a PC needs $tool" >&2; exit 1; }
    done
    # The helpers (fixdep, modpost...) are arm64 programs: each is run through qemu.
    find "$OUT/sysroot/usr/lib/linux-kbuild-$KERNEL_BASE" -type f | while read -r f; do
        [ "$(od -An -tx1 -N4 "$f" | tr -d ' ')$(od -An -tx1 -j18 -N2 "$f" | tr -d ' ')" = 7f454c46b700 ] || continue
        mv "$f" "$f.arm64"
        printf '#!/bin/sh\nexec qemu-aarch64-static -L /usr/aarch64-linux-gnu -0 "$0" "$0.arm64" "$@"\n' > "$f"
        chmod 0755 "$f"
    done
    cross=(ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-)
fi
fetch "$GADGET_URL" "$GADGET_COMMIT" "$OUT/gadget-src"
# Our one change to it (ipod/driver.patch): a sound packet the car didn't
# collect is sent again. Without it the sound stops for good after four.
git -C "$OUT/gadget-src" apply "$HERE/ipod/driver.patch"
make -s -C "$KDIR" M="$OUT/gadget-src/gadget" "${cross[@]}" modules >&2
for m in g_ipod_audio g_ipod_hid g_ipod_gadget; do
    ko=$OUT/gadget-src/gadget/$m.ko
    # Built for another kernel it would not load.
    grep -aq "vermagic=$KERNEL " "$ko" || { echo "error: $m.ko isn't for $KERNEL" >&2; exit 1; }
    install -m 0644 "$ko" "$OUT/modules/$KERNEL/$m.ko"
done
install -m 0644 "$OUT/gadget-src/LICENSE" "$OUT/LICENSE.ipod-gadget"

# --- The client: Go, built for arm64 from any machine.
fetch "$CLIENT_URL" "$CLIENT_COMMIT" "$OUT/client-src"
CLIENT=$OUT/client-src/cmd/zeroos-car2-ipod
mkdir -p "$CLIENT"
cp "$OUT"/client-src/cmd/ipod/{general.go,formatter.go,log.go} "$HERE"/ipod/client/*.go "$CLIENT/"
# The name the iPod gives the car.
grep -q 'return "ipod-gadget"' "$CLIENT/general.go" || { echo "error: cmd/ipod/general.go changed" >&2; exit 1; }
sed -i 's/return "ipod-gadget"/return "Cardputer"/' "$CLIENT/general.go"
export GOTOOLCHAIN=local GOFLAGS=-modcacherw GOMODCACHE="$OUT/go/mod" GOCACHE="$OUT/go/cache"
(cd "$OUT/client-src" &&
    go vet ./cmd/zeroos-car2-ipod &&
    go test ./cmd/zeroos-car2-ipod &&
    GOOS=linux GOARCH=arm64 CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o "$OUT/ipod" ./cmd/zeroos-car2-ipod) >&2
install -m 0644 "$OUT/client-src/LICENSE" "$OUT/LICENSE.ipod"
# The licences of the Go code linked into it: each module's, and Go's own.
mkdir -p "$OUT/licenses"
(cd "$OUT/client-src" && GOOS=linux GOARCH=arm64 \
    go list -deps -f '{{with .Module}}{{.Path}} {{.Dir}}{{end}}' ./cmd/zeroos-car2-ipod | sort -u) |
    while read -r module dir; do
        [ "$module" = github.com/oandrew/ipod ] && continue
        for f in "$dir"/LICENSE* "$dir"/COPYING*; do
            if [ -f "$f" ]; then install -m 0644 "$f" "$OUT/licenses/$(echo "$module" | tr / _).$(basename "$f")"; fi
        done
    done
# Go's is in its folder, or where Debian's package puts it.
for f in "$(go env GOROOT)/LICENSE" /usr/share/doc/golang-*-go/copyright /usr/share/doc/golang-go/copyright; do
    if [ -f "$f" ]; then install -m 0644 "$f" "$OUT/licenses/go.LICENSE"; break; fi
done
[ -f "$OUT/licenses/go.LICENSE" ] || { echo "error: Go's licence wasn't found" >&2; exit 1; }
rm -rf "$OUT/go" "$OUT/dl" "$OUT/sysroot"
echo "$stamp" > "$OUT/stamp"
