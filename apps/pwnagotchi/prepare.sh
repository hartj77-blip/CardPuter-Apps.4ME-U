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
# COMMIT is upstream's default branch (noai, 2.9.5.8). Its old master branch is
# stale (no pwnagotchi/cli.py). Bump COMMIT deliberately and re-check on a
# device with a monitor-mode adapter.
set -euo pipefail

REPO="https://github.com/jayofelony/pwnagotchi"
COMMIT="43fc990d2baa2b24e62fd1c43ef35877ab6ff11b"   # noai, 2.9.5.8
DEST="$WORK/pwnagotchi"

[ -f "$DEST/launch" ] && exit 0
rm -rf "$DEST" "$DEST.tmp"

git clone --filter=blob:none "$REPO" "$DEST.tmp"
git -C "$DEST.tmp" checkout -q "$COMMIT"
rm -rf "$DEST.tmp/.git" "$DEST.tmp/.github"
# Upstream's Raspberry Pi image build (pi-gen, stages, kernel configs) isn't
# needed here: only the pwnagotchi package, its licence and README ship.
rm -rf "$DEST.tmp"/pi-gen-* "$DEST.tmp"/stage3* "$DEST.tmp"/config-* "$DEST.tmp/scripts" \
       "$DEST.tmp/Makefile" "$DEST.tmp/pwndroid_privacy_policy"

src_files="${F:-$(cd "$(dirname "$0")" && pwd)/files}"

# The ZeroOS config overlay goes where Pwnagotchi reads user config.
install -D -m 0644 "$src_files/zeroos-pwnagotchi.toml" "$DEST.tmp/zeroos-pwnagotchi.toml"

# Make it run on Debian trixie's Python (3.13) with Debian's packages, not pip:
#   - Debian's python3-pycryptodome is the Cryptodome namespace, not Crypto;
#   - distutils is gone from Python 3.12 on: copy_tree -> shutil.copytree.
grep -q "^from Crypto\.Signature import PKCS1_PSS" "$DEST.tmp/pwnagotchi/identity.py" \
    || { echo "error: pwnagotchi/identity.py no longer imports Crypto as expected (changed upstream?)" >&2; exit 1; }
sed -i -E 's/^(from|import) Crypto\./\1 Cryptodome./' "$DEST.tmp/pwnagotchi/identity.py"
grep -q "^from distutils.dir_util import copy_tree" "$DEST.tmp/pwnagotchi/fs/__init__.py" \
    || { echo "error: pwnagotchi/fs no longer imports distutils as expected (changed upstream?)" >&2; exit 1; }
sed -i -e 's/^from distutils.dir_util import copy_tree$/import shutil/' \
       -e 's/copy_tree(source, dest, preserve_symlinks=True)/shutil.copytree(source, dest, symlinks=True, dirs_exist_ok=True)/' \
    "$DEST.tmp/pwnagotchi/fs/__init__.py"
if grep -rqE "^\s*(from|import) (distutils|Crypto)\b" "$DEST.tmp/pwnagotchi"; then
    echo "error: distutils or Crypto still imported in the vendored tree:" >&2
    grep -rnE "^\s*(from|import) (distutils|Crypto)\b" "$DEST.tmp/pwnagotchi" >&2
    exit 1
fi

# On a Pwnagotchi image the unit's name is the hostname: at start, set_name()
# rewrites /etc/hostname and /etc/hosts and reboots if main.name differs. On
# ZeroOS the name is only the name on the face: never rename or reboot the
# device. (A later def of set_name replaces upstream's.)
grep -q "^def set_name(" "$DEST.tmp/pwnagotchi/__init__.py" \
    || { echo "error: pwnagotchi.set_name not found (changed upstream?)" >&2; exit 1; }
cat >> "$DEST.tmp/pwnagotchi/__init__.py" <<'NAME'


# ZeroOS: the name is shown on the face only; never touch the hostname or reboot.
def set_name(new_name):
    global _name
    new_name = new_name.strip()
    if re.match(r'^[a-zA-Z0-9\-]{2,25}$', new_name):
        _name = new_name
    else:
        logging.warning("name '%s' is invalid: min length is 2, max length 25, only a-zA-Z0-9- allowed", new_name)
NAME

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
# (pwnagotchi-iface-config does this too, then adds the iface line; later
# edits are kept), make the unit's identity key pair if there is none, then run
# Pwnagotchi from the vendored tree, reading its own defaults.toml.
# Pwnagotchi makes the keys with `pwngrid -generate -keys` and stops if pwngrid
# isn't installed; openssl makes the same RSA pair (PEM, 4096 bits), so it
# starts without pwngrid and pwngrid can use the keys once it is packaged.
cat > "$DEST.tmp/launch" <<'LAUNCH'
#!/bin/sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
CONF=/etc/pwnagotchi/config.toml
mkdir -p /etc/pwnagotchi/log
[ -f "$CONF" ] || cp "$HERE/zeroos-pwnagotchi.toml" "$CONF"
if [ ! -s /etc/pwnagotchi/id_rsa ] || [ ! -s /etc/pwnagotchi/id_rsa.pub ]; then
    echo "pwnagotchi: making this unit's key pair (first run, takes a moment) ..."
    rm -f /etc/pwnagotchi/id_rsa /etc/pwnagotchi/id_rsa.pub
    (umask 077 && openssl genrsa -traditional -out /etc/pwnagotchi/id_rsa.tmp 4096 2>/dev/null)
    openssl rsa -in /etc/pwnagotchi/id_rsa.tmp -pubout -out /etc/pwnagotchi/id_rsa.pub 2>/dev/null
    mv /etc/pwnagotchi/id_rsa.tmp /etc/pwnagotchi/id_rsa
fi
export PYTHONPATH="$HERE${PYTHONPATH:+:$PYTHONPATH}"
exec python3 -m pwnagotchi -C "$HERE/pwnagotchi/defaults.toml" -U "$CONF"
LAUNCH
chmod 0755 "$DEST.tmp/launch"

[ -f "$DEST.tmp/pwnagotchi/defaults.toml" ] \
    || { echo "error: pwnagotchi/defaults.toml not found in the vendored tree" >&2; exit 1; }

mv "$DEST.tmp" "$DEST"
