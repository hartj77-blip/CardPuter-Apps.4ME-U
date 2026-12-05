#!/usr/bin/env bash
# Fetch upstream esptool 4.7.0 (Espressif, GPL-2.0-or-later) from PyPI into
# $WORK/esptool, checked against its SHA-256.
#
# Why not Debian's esptool: Debian builds it without the flasher stubs for the
# Xtensa chips (ESP32, ESP32-S2, ESP32-S3; its README.Debian), so erasing,
# reading back and fast writes don't work on exactly the boards people flash
# from a Cardputer Zero. Upstream ships those stubs. 4.7.0 is the version
# Debian trixie has, so Debian's python3-serial and python3-intelhex suit it.
# Only the esptool package is kept: espefuse and espsecure aren't used.
# Kept if already fetched.
set -euo pipefail

VERSION="4.7.0"
URL="https://files.pythonhosted.org/packages/1b/8b/f0d1e75879dee053874a4f955ed1e9ad97275485f51cb4bc2cb4e9b24479/esptool-$VERSION.tar.gz"
SHA256="01454e69e1ef3601215db83ff2cb1fc79ece67d24b0e5d43d451b410447c4893"
DEST="$WORK/esptool"

[ -f "$DEST/esptool/targets/stub_flasher/stub_flasher_32s3.json" ] && exit 0
rm -rf "$DEST" "$WORK/esptool.tmp"
mkdir -p "$WORK/esptool.tmp"
curl -fsSL --retry 3 -o "$WORK/esptool.tmp/esptool.tar.gz" "$URL"
echo "$SHA256  $WORK/esptool.tmp/esptool.tar.gz" | sha256sum -c --quiet - \
    || { echo "error: esptool-$VERSION.tar.gz isn't the file named here" >&2; exit 1; }
tar -xzf "$WORK/esptool.tmp/esptool.tar.gz" -C "$WORK/esptool.tmp"
src="$WORK/esptool.tmp/esptool-$VERSION"
mkdir -p "$DEST"
cp -a "$src/esptool" "$DEST/esptool"
cp "$src/LICENSE" "$DEST/LICENSE"
find "$DEST" -name '__pycache__' -prune -exec rm -rf {} +
# Every chip's stub is there, the one for the Cardputer's ESP32-S3 above all.
for chip in 32 32s2 32s3 32c3 32c6; do
    [ -f "$DEST/esptool/targets/stub_flasher/stub_flasher_$chip.json" ] \
        || { echo "error: esptool $VERSION has no stub for $chip" >&2; exit 1; }
done
rm -rf "$WORK/esptool.tmp"
echo "esptool $VERSION -> $DEST"
