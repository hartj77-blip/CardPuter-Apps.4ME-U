#!/usr/bin/env bash
# Pi-hole for real (README.md, "How it is built and tested"): in CI's Debian
# trixie arm64 container, after the install test, with the package built
# there. Installs the app with the real zeroos-apps and apt, runs the helper's
# setup, starts Pi-hole's own FTL as the pihole user (as its systemd unit
# would: the container has no systemd), downloads the real blocklist, and
# checks that:
#   - FTL answers DNS only on eth0 and loopback, not on every address;
#   - a name on the blocklist comes back as 0.0.0.0, and not while paused;
#   - the helper, run as the home-screen user, reads the numbers and pauses;
#   - the web admin answers, with the password the app shows;
#   - `pihole -up` points to the Apps app.
# Then removes the app again.
#
#   apps/pihole/tests/pihole-live.sh <apps-dir>   (as root, in a throwaway container)
#     <apps-dir>  zeroos-apps.index and the packages (tools/build.sh), as for
#                 base/image/tests/apps-install-test.sh, which must have run first
#                 (it installs the stand-in zeroos package)
set -uo pipefail
APPS=$(realpath "${1:?usage: pihole-live.sh <apps-dir>}")
[ "$(id -u)" = 0 ] || { echo "needs root, in a throwaway system" >&2; exit 1; }
[ -f /.dockerenv ] || [ "${ZEROOS_TEST_SYSTEM_IS_THROWAWAY:-}" = 1 ] ||
    { echo "refusing: not in a container (set ZEROOS_TEST_SYSTEM_IS_THROWAWAY=1 to override)" >&2; exit 1; }
export DEBIAN_FRONTEND=noninteractive
fails=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fails=$((fails + 1)); }
H=/usr/lib/zeroos/pihole
FTL_PID=""
finish() {
    [ -n "$FTL_PID" ] && kill "$FTL_PID" 2>/dev/null
    if [ "$fails" -gt 0 ]; then
        echo "--- FTL's log"
        tail -40 /var/log/pihole/FTL.log 2>/dev/null | sed 's/^/     /'
        tail -20 /tmp/ftl.out 2>/dev/null | sed 's/^/     /'
    fi
}
trap finish EXIT

# The home-screen user, as on the device.
id pi >/dev/null 2>&1 || useradd -m -s /bin/bash pi

# The store reads the packages folder as its one source, as in the install test.
mkdir -p /etc/zeroos
echo "file://$APPS" > /etc/zeroos/apps.sources
export ZEROOS_APPS_ALLOW_FILE=1
zeroos-apps refresh > /tmp/pihole-refresh.log 2>&1 && ok "catalog read" ||
    { bad "zeroos-apps refresh"; sed 's/^/     /' /tmp/pihole-refresh.log; }

if zeroos-apps install pihole > /tmp/pihole-install.log 2>&1; then
    ok "installs"
else
    bad "won't install"; tail -25 /tmp/pihole-install.log | sed 's/^/     /'; exit 1
fi

"$H" setup
id pihole >/dev/null 2>&1 && ok "setup: the pihole user" || bad "setup: no pihole user"
[ -f /etc/pihole/pihole.toml ] && ok "setup: Pi-hole's settings" || bad "setup: no pihole.toml"
pw=$(cat /var/lib/zeroos/pihole/password 2>/dev/null)
[ -n "$pw" ] && ok "setup: a web admin password" || bad "setup: no password"
[ "$(stat -c %U /var/lib/zeroos/pihole/password)" = pi ] && ok "setup: the password is pi's to read" || bad "password owner"
[ "$(pihole-FTL --config dns.listeningMode)" = NONE ] && ok "setup: listening mode NONE" ||
    bad "setup: listening mode $(pihole-FTL --config dns.listeningMode)"
grep -q "GITHUB_FTL_VERSION=v" /etc/pihole/versions && ok "setup: versions" || bad "setup: versions"

# On over Ethernet, as the action would do, but FTL started by hand.
echo ethernet > /var/lib/zeroos/pihole.mode
"$H" setup
pihole-FTL --config misc.dnsmasq_lines | grep -q 'interface=eth0' && ok "ethernet: dnsmasq lines" ||
    bad "ethernet: dnsmasq lines: $(pihole-FTL --config misc.dnsmasq_lines)"
/opt/pihole/pihole-FTL-prestart.sh
setpriv --reuid=pihole --regid=pihole --init-groups \
    --inh-caps=+net_bind_service,+net_raw --ambient-caps=+net_bind_service,+net_raw \
    /usr/bin/pihole-FTL -f > /tmp/ftl.out 2>&1 &
FTL_PID=$!
up=0
for _ in $(seq 60); do
    if dig +time=1 +tries=1 @127.0.0.1 pi.hole 2>/dev/null | grep -q "status: NOERROR"; then up=1; break; fi
    sleep 1
done
[ "$up" = 1 ] && ok "FTL answers DNS" || { bad "FTL doesn't answer"; exit 1; }

# Where it listens: eth0's address and loopback, never the wildcard.
ss -lnu > /tmp/ss.txt
eth=$(ip -4 -o addr show dev eth0 | awk '{print $4}' | cut -d/ -f1 | head -1)
grep -qE "(^|[[:space:]])0\.0\.0\.0:53[[:space:]]" /tmp/ss.txt && bad "listens on every address" || ok "not on every address"
grep -qF "$eth:53 " /tmp/ss.txt && ok "listens on eth0 ($eth)" || { bad "not on eth0 ($eth)"; sed 's/^/     /' /tmp/ss.txt; }
grep -qF "127.0.0.1:53 " /tmp/ss.txt && ok "listens on loopback" || bad "not on loopback"

# FTL's CLI password for the app, read as pihole.
for _ in $(seq 20); do [ -f /etc/pihole/cli_pw ] && break; sleep 0.5; done
"$H" clipw
[ "$(stat -c %U:%a /run/zeroos/pihole-cli-pw 2>/dev/null)" = "pi:400" ] && ok "clipw: pi's, read-only" ||
    bad "clipw: $(stat -c %U:%a /run/zeroos/pihole-cli-pw 2>&1)"

# The real blocklist.
"$H" gravity
grep -q "state=done" /run/zeroos/pihole-gravity.state && ok "gravity: the blocklist downloaded" ||
    { bad "gravity: $(cat /run/zeroos/pihole-gravity.state)"; }
blocked=$(pihole-FTL sqlite3 /etc/pihole/gravity.db "SELECT domain FROM gravity WHERE domain LIKE '%.%' LIMIT 1 OFFSET 500" 2>/dev/null)
[ -n "$blocked" ] && ok "gravity: names in the database (e.g. $blocked)" || bad "gravity: empty database"
sleep 2
ans=$(dig +short @127.0.0.1 "$blocked" A)
[ "$ans" = 0.0.0.0 ] && ok "blocked: $blocked is 0.0.0.0" || bad "blocked: $blocked is '$ans'"

# The helper as pi: the numbers, pausing. No systemd here to ask, so the
# state file says FTL is on, as the action writes it.
echo "mode=ethernet
state=on" > /run/zeroos/pihole.state
st=$(runuser -u pi -- "$H" status)
echo "$st" | grep -q "^api=ok$" && ok "status as pi: signed in" || { bad "status as pi"; echo "$st" | sed 's/^/     /'; }
echo "$st" | grep -q "^blocking=enabled$" && ok "status: blocking" || bad "status: blocking"
q=$(echo "$st" | sed -n 's/^queries=//p')
[ "${q:-0}" -gt 0 ] && ok "status: $q queries counted" || bad "status: no queries"
d=$(echo "$st" | sed -n 's/^domains=//p')
[ "${d:-0}" -gt 1000 ] && ok "status: $d names blocked" || bad "status: domains=$d"
echo "$st" | grep -q "^address=$eth$" && ok "status: the address to give the router" || bad "status: address"
runuser -u pi -- "$H" pause 60 && ok "pause as pi" || bad "pause as pi"
sleep 1
runuser -u pi -- "$H" status | grep -q "^blocking=disabled$" && ok "status: paused" || bad "status: not paused"
ans=$(dig +short @127.0.0.1 "$blocked" A)
[ "$ans" != 0.0.0.0 ] && ok "paused: $blocked isn't blocked" || bad "paused: still 0.0.0.0"
runuser -u pi -- "$H" resume && ok "resume as pi" || bad "resume as pi"
sleep 1
ans=$(dig +short @127.0.0.1 "$blocked" A)
[ "$ans" = 0.0.0.0 ] && ok "resumed: blocked again" || bad "resumed: '$ans'"

# The web admin, with the app's password.
code=$(curl -s -o /dev/null -w '%{http_code}' http://127.0.0.1/admin/login)
[ "$code" = 200 ] && ok "web admin answers" || bad "web admin: HTTP $code"
auth=$(curl -s -X POST -H 'Content-Type: application/json' -d "{\"password\":\"$pw\"}" http://127.0.0.1/api/auth)
echo "$auth" | grep -q '"valid":[[:space:]]*true' && ok "web admin: the app's password works" || bad "web admin password: $auth"
auth=$(curl -s -X POST -H 'Content-Type: application/json' -d '{"password":"wrong"}' http://127.0.0.1/api/auth)
echo "$auth" | grep -q '"valid":[[:space:]]*true' && bad "web admin: a wrong password works" || ok "web admin: a wrong password doesn't"

/usr/local/bin/pihole -up | grep -q "Apps app" && ok "pihole -up points to Apps" || bad "pihole -up"
/usr/local/bin/pihole -v > /tmp/pihole-v.txt 2>&1; grep -q "v6" /tmp/pihole-v.txt && ok "pihole -v" ||
    { bad "pihole -v"; sed 's/^/     /' /tmp/pihole-v.txt; }

kill "$FTL_PID" 2>/dev/null; wait "$FTL_PID" 2>/dev/null; FTL_PID=""
if zeroos-apps remove pihole > /tmp/pihole-remove.log 2>&1 && [ ! -e /usr/bin/pihole-FTL ]; then
    ok "removes"
else
    bad "won't remove"; tail -15 /tmp/pihole-remove.log | sed 's/^/     /'
fi

if [ "$fails" -gt 0 ]; then echo "pihole-live: $fails failed"; exit 1; fi
echo "pihole-live: all passed"
