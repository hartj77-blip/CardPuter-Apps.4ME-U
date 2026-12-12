#!/usr/bin/env bash
# Reticulum for real (README.md, "How it is built and tested"): in CI's Debian
# trixie arm64 container, after the install test, with the package built
# there. Installs the app with the real zeroos-apps and apt, then runs the
# installed daemon (Debian's python3 and python3-cryptography, the Reticulum
# and LXMF the package ships) as the home-screen user: two daemons hear each
# other and swap messages (test_daemon.py), and messages coming in are kept,
# described or dropped as they should be (test_receive.py). The installed Cap LoRa-1262 driver
# is tried against the pretend radio (test_cap1262.py), and Debian's spidev
# and gpiod must load. Then removes the app again.
#
#   apps/reticulum/tests/reticulum-live.sh <apps-dir>   (as root, in a throwaway container)
#     <apps-dir>  zeroos-apps.index and the packages (tools/build.sh), as for
#                 base/image/tests/apps-install-test.sh, which must have run first
set -uo pipefail
APPS=$(realpath "${1:?usage: reticulum-live.sh <apps-dir>}")
[ "$(id -u)" = 0 ] || { echo "needs root, in a throwaway system" >&2; exit 1; }
[ -f /.dockerenv ] || [ "${ZEROOS_TEST_SYSTEM_IS_THROWAWAY:-}" = 1 ] ||
    { echo "refusing: not in a container (set ZEROOS_TEST_SYSTEM_IS_THROWAWAY=1 to override)" >&2; exit 1; }
export DEBIAN_FRONTEND=noninteractive
HERE=$(cd "$(dirname "$0")" && pwd)
L=/usr/lib/zeroos/reticulum
fails=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fails=$((fails + 1)); }

id pi >/dev/null 2>&1 || useradd -m -s /bin/bash pi

mkdir -p /etc/zeroos
echo "file://$APPS" > /etc/zeroos/apps.sources
export ZEROOS_APPS_ALLOW_FILE=1
zeroos-apps refresh > /tmp/rns-refresh.log 2>&1 && ok "catalog read" ||
    { bad "zeroos-apps refresh"; sed 's/^/     /' /tmp/rns-refresh.log; }
if zeroos-apps install reticulum > /tmp/rns-install.log 2>&1 && [ -f $L/zeroos_rnsd.py ]; then
    ok "installs"
else
    bad "won't install"; tail -20 /tmp/rns-install.log | sed 's/^/     /'
    exit 1
fi

if python3 -c 'import spidev, gpiod, serial, cryptography' 2>/tmp/rns-import.log; then
    ok "Debian's spidev, gpiod, pyserial and cryptography load"
else
    bad "a dependency won't load"; sed 's/^/     /' /tmp/rns-import.log
fi
# The cap helper does nothing while the cap is off.
$L/cap-power /home/pi/.local/share/zeroos/reticulum/cap-on && ok "cap-power: nothing while the cap is off" ||
    bad "cap-power failed with the cap off"

# The tests as pi, from a copy pi can read.
T=$(mktemp -d)
cp "$HERE/test_daemon.py" "$HERE/test_receive.py" "$HERE/test_cap1262.py" "$T/"
chown -R pi: "$T"
if runuser -u pi -- env HOME=/home/pi ZEROOS_RNS_CAP1262=$L/cap1262.py python3 -I "$T/test_cap1262.py" > /tmp/rns-cap.log 2>&1; then
    ok "the installed Cap LoRa-1262 driver"
else
    bad "the Cap LoRa-1262 driver"; tail -30 /tmp/rns-cap.log | sed 's/^/     /'
fi
if runuser -u pi -- env HOME=/home/pi ZEROOS_RNS_DAEMON=$L/zeroos_rnsd.py python3 -I "$T/test_receive.py" > /tmp/rns-receive.log 2>&1; then
    ok "the installed daemon keeps, describes and drops incoming messages"
else
    bad "incoming messages"; tail -40 /tmp/rns-receive.log | sed 's/^/     /'
fi
if runuser -u pi -- env HOME=/home/pi ZEROOS_RNS_DAEMON=$L/zeroos_rnsd.py python3 -I "$T/test_daemon.py" > /tmp/rns-daemon.log 2>&1; then
    ok "two installed daemons talk (Reticulum $(cd $L/vendor && python3 -c 'import RNS; print(RNS.__version__)' 2>/dev/null))"
else
    bad "the installed daemon"; tail -40 /tmp/rns-daemon.log | sed 's/^/     /'
fi
rm -rf "$T"

if zeroos-apps remove reticulum > /tmp/rns-remove.log 2>&1 && [ ! -e $L/zeroos_rnsd.py ]; then
    ok "removes"
else
    bad "won't remove"; tail -15 /tmp/rns-remove.log | sed 's/^/     /'
fi
[ "$fails" -eq 0 ] && echo "ok   Reticulum for real" || { echo "$fails failed"; exit 1; }
