#!/usr/bin/env bash
# Tests for Reticulum's daemon side, with no device:
#   test_cap1262.py  the Cap LoRa-1262 driver against a pretend SX1262: the
#                    RNode framing and LoRa numbers, the chip's registers, two
#                    interfaces talking through a shared pretend air
#   test_receive.py  messages coming in: forged ones dropped, unknown senders
#                    marked, pictures, files and reactions said in words, the
#                    propagation node "auto" picks
#   test_daemon.py   two zeroos-rnsd daemons joined by a TCP link, with the
#                    real Reticulum and LXMF the package ships: announces,
#                    messages both ways, the app's ops, a settings restart
# Reticulum and LXMF come from prepare.sh (the pinned wheels, unpacked as the
# package does), cryptography and pyserial from PyPI into a throwaway venv.
#   apps/reticulum/tests/reticulum-test.sh
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

mkdir -p "$T/work" "$T/vendor"
WORK=$T/work bash "$ROOT/prepare.sh"
for w in "$T"/work/*.whl; do python3 -m zipfile -e "$w" "$T/vendor/"; done

PY=python3
if ! python3 -c 'import cryptography, serial' 2>/dev/null; then
    python3 -m venv "$T/venv"
    "$T/venv/bin/pip" -q install --disable-pip-version-check cryptography pyserial
    PY=$T/venv/bin/python3
fi

# The cap's helper does nothing while the cap is off.
sh -n "$ROOT/files/zeroos-reticulum-cap-power"
"$ROOT/files/zeroos-reticulum-cap-power" "$T/no-cap-on" && echo "ok   cap-power: nothing while the cap is off"

cd "$ROOT/tests"
"$PY" -I test_cap1262.py
ZEROOS_RNS_VENDOR=$T/vendor "$PY" -I test_receive.py
ZEROOS_RNS_VENDOR=$T/vendor "$PY" -I test_daemon.py
echo "ok   reticulum daemon"
