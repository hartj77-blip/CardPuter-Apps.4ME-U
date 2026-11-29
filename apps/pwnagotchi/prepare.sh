#!/usr/bin/env bash
# Vendor Pwnagotchi (jayofelony/pwnagotchi, GPL-3.0) into $WORK/pwnagotchi and
# make it run headless on ZeroOS:
#   - the config overlay (files/zeroos-pwnagotchi.toml): web face on :8080 with
#     auth off, e-paper display off, account/internet plugins off;
#   - a launch script that points Pwnagotchi at the vendored tree.
#
# NOTE: this vendors the Pwnagotchi Python only. bettercap and pwngrid (both Go
# binaries) are what actually drive the radio and the grid, and they are not in
# Debian at pwnagotchi-compatible versions; packaging them is the remaining
# work (see README "What's left"). Until then the service starts but bettercap
# is absent, so this has NOT been run end to end on hardware.
#
# Bump COMMIT deliberately and re-check on a device with a monitor-mode adapter.
set -euo pipefail

REPO="https://github.com/jayofelony/pwnagotchi"
COMMIT="master"   # TODO: pin to a tested commit once run on hardware
DEST="$WORK/pwnagotchi"

[ -f "$DEST/launch" ] && exit 0
rm -rf "$DEST" "$DEST.tmp"

git clone --filter=blob:none "$REPO" "$DEST.tmp"
git -C "$DEST.tmp" checkout -q "$COMMIT"
rm -rf "$DEST.tmp/.git" "$DEST.tmp/.github"

src_files="${F:-$(cd "$(dirname "$0")" && pwd)/files}"

# The ZeroOS config overlay goes where Pwnagotchi reads user config.
install -D -m 0644 "$src_files/zeroos-pwnagotchi.toml" "$DEST.tmp/zeroos-pwnagotchi.toml"

# The entry point is pwnagotchi.cli:pwnagotchi_cli and there is no __main__, so
# add one to run it with `python3 -m pwnagotchi`.
[ -f "$DEST.tmp/pwnagotchi/cli.py" ] \
    || { echo "error: pwnagotchi/cli.py not found in the vendored tree (changed upstream?)" >&2; exit 1; }
cat > "$DEST.tmp/pwnagotchi/__main__.py" <<'MAIN'
from pwnagotchi.cli import pwnagotchi_cli

if __name__ == "__main__":
    pwnagotchi_cli()
MAIN

# A launch wrapper: seed the user config from the ZeroOS overlay on first run
# (the iface line is added by pwnagotchi-iface-config; later edits are kept),
# then run Pwnagotchi from the vendored tree, reading its own defaults.toml.
cat > "$DEST.tmp/launch" <<'LAUNCH'
#!/bin/sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
CONF=/etc/pwnagotchi/config.toml
mkdir -p /etc/pwnagotchi/log
[ -f "$CONF" ] || cp "$HERE/zeroos-pwnagotchi.toml" "$CONF"
export PYTHONPATH="$HERE${PYTHONPATH:+:$PYTHONPATH}"
exec python3 -m pwnagotchi -C "$HERE/pwnagotchi/defaults.toml" -U "$CONF"
LAUNCH
chmod 0755 "$DEST.tmp/launch"

[ -f "$DEST.tmp/pwnagotchi/defaults.toml" ] \
    || { echo "error: pwnagotchi/defaults.toml not found in the vendored tree" >&2; exit 1; }

mv "$DEST.tmp" "$DEST"
