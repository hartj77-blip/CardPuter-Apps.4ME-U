#!/usr/bin/env bash
# Tests for Pi-hole's helper (files/zeroos-pihole), with no device: pihole-FTL,
# pihole, systemctl, ip and systemd-sysusers are stand-ins on PATH that log
# what they were asked, a folder stands in for /, and a small HTTP server
# stands in for FTL's API. Nothing on this machine is changed.
#   apps/pihole/tests/pihole-test.sh
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
HELPER=$ROOT/files/zeroos-pihole
T=$(mktemp -d)
SERVER_PID=""
trap '[ -n "$SERVER_PID" ] && kill "$SERVER_PID" 2>/dev/null; rm -rf "$T"' EXIT
fails=0
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fails=$((fails + 1)); }
has() {   # has <name> <file> <fixed text>
    if grep -qF -- "$3" "$2" 2>/dev/null; then ok "$1"; else bad "$1 (no '$3' in $(basename "$2"))"; sed 's/^/     /' "$2" 2>/dev/null || true; fi
}
hasnt() {
    if grep -qF -- "$3" "$2" 2>/dev/null; then bad "$1 ('$3' in $(basename "$2"))"; else ok "$1"; fi
}

R=$T/root
mkdir -p "$T/bin" "$R/etc/pihole" "$R/sys/class/net/eth0" "$R/sys/class/net/wlan0" "$R/usr/share/zeroos/pihole"
echo "aa:bb:cc:dd:ee:01" > "$R/sys/class/net/eth0/address"
echo 1 > "$R/sys/class/net/eth0/carrier"
echo "aa:bb:cc:dd:ee:02" > "$R/sys/class/net/wlan0/address"
echo 1 > "$R/sys/class/net/wlan0/carrier"
printf 'CORE_VERSION=v6.6\nCORE_HASH=f7c0220e\nWEB_VERSION=v6.6.1\nWEB_HASH=fb699c4e\nFTL_VERSION=v6.9\n' \
    > "$R/usr/share/zeroos/pihole/versions"
export LOG=$T/log FAKE=$T ZEROOS_PIHOLE_ROOT=$R
# pihole-FTL --config: logged, and the first one makes pihole.toml, as FTL does.
cat > "$T/bin/pihole-FTL" <<'EOF'
#!/bin/sh
echo "pihole-FTL $*" >> "$LOG"
[ "$1" = --config ] && touch "$ZEROOS_PIHOLE_ROOT/etc/pihole/pihole.toml"
exit 0
EOF
# systemctl: "show -p ActiveState" answers from $FAKE/active.
cat > "$T/bin/systemctl" <<'EOF'
#!/bin/sh
echo "systemctl $*" >> "$LOG"
case "$1" in show) cat "$FAKE/active" 2>/dev/null || echo inactive ;; esac
exit 0
EOF
# pihole -g: fails if $FAKE/gravity-fails is there.
cat > "$T/bin/pihole" <<'EOF'
#!/bin/sh
echo "pihole $*" >> "$LOG"
if [ -f "$FAKE/gravity-fails" ]; then echo "  [x] Unable to download lists"; exit 1; fi
echo "  [i] Done."
EOF
cat > "$T/bin/ip" <<'EOF'
#!/bin/sh
echo '[{"ifname":"lo","addr_info":[{"family":"inet","local":"127.0.0.1"}]},
 {"ifname":"eth0","addr_info":[{"family":"inet","local":"192.168.1.50"}]},
 {"ifname":"wlan0","addr_info":[{"family":"inet","local":"192.168.1.73"}]}]'
EOF
printf '#!/bin/sh\necho "systemd-sysusers $*" >> "$LOG"\n' > "$T/bin/systemd-sysusers"
chmod +x "$T/bin/"*
export PATH="$T/bin:$PATH" ZEROOS_PIHOLE_CMD="$T/bin/pihole"
H() { python3 "$HELPER" "$@"; }

# --- setup, the first time --------------------------------------------------
: > "$LOG"
H setup
has "setup: makes the pihole user" "$LOG" "systemd-sysusers $R/usr/lib/sysusers.d/zeroos-pihole.conf"
has "setup: the default blocklist" "$R/etc/pihole/adlists.list" "https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts"
has "setup: upstream DNS servers" "$LOG" 'pihole-FTL --config dns.upstreams ["1.1.1.1", "1.0.0.1"]'
has "setup: listening mode left to the app" "$LOG" "pihole-FTL --config dns.listeningMode NONE"
has "setup: a web admin password" "$LOG" "pihole-FTL --config webserver.api.password "
pw=$(cat "$R/var/lib/zeroos/pihole/password")
[[ $pw =~ ^[a-z2-9]{10}$ ]] && ok "setup: the password is 10 easy characters ($pw)" || bad "setup: password '$pw'"
has "setup: the same password went to FTL" "$LOG" "webserver.api.password $pw"
[ "$(stat -c %a "$R/var/lib/zeroos/pihole/password")" = 600 ] && ok "setup: password file is private" || bad "password file mode"
has "setup: versions for the web admin" "$R/etc/pihole/versions" "GITHUB_CORE_VERSION=v6.6"
has "setup: FTL's version" "$R/etc/pihole/versions" "FTL_VERSION=v6.9"
has "setup: off until turned on" "$R/run/zeroos/pihole.state" "state=off"
hasnt "setup: Pi-hole not started while off" "$LOG" "systemctl start"

# --- setup again: nothing new -------------------------------------------------
: > "$LOG"
H setup
hasnt "setup again: settings left alone" "$LOG" "pihole-FTL --config"
[ "$(cat "$R/var/lib/zeroos/pihole/password")" = "$pw" ] && ok "setup again: same password" || bad "password changed"

# --- on over Ethernet ---------------------------------------------------------
: > "$LOG"
echo active > "$T/active"
echo "s3cret" > "$R/etc/pihole/cli_pw"
H action ethernet
has "ethernet: the mode is kept" "$R/var/lib/zeroos/pihole.mode" "ethernet"
has "ethernet: answers on eth0 only" "$LOG" 'pihole-FTL --config misc.dnsmasq_lines ["interface=eth0", "bind-dynamic"]'
has "ethernet: FTL restarted" "$LOG" "systemctl restart pihole-FTL.service"
has "ethernet: on" "$R/run/zeroos/pihole.state" "state=on"
has "ethernet: first blocklists downloaded" "$LOG" "systemctl start --no-block zeroos-pihole-gravity.service"
has "ethernet: CLI password for the app" "$R/run/zeroos/pihole-cli-pw" "s3cret"
: > "$LOG"
touch "$R/etc/pihole/gravity.db"
H action ethernet
hasnt "ethernet again: settings left alone" "$LOG" "pihole-FTL --config"
hasnt "ethernet again: lists not downloaded again" "$LOG" "zeroos-pihole-gravity"

# --- Wi-Fi --------------------------------------------------------------------
: > "$LOG"
H action wifi
has "wifi: answers on Wi-Fi only" "$LOG" 'pihole-FTL --config misc.dnsmasq_lines ["interface=wlan*", "bind-dynamic"]'
has "wifi: the mode is kept" "$R/var/lib/zeroos/pihole.mode" "wifi"

# --- FTL won't start ------------------------------------------------------------
echo failed > "$T/active"
H action ethernet &
pid=$!
# 30 one-second tries; don't wait for them in a test.
sleep 2
has "failed start: starting meanwhile" "$R/run/zeroos/pihole.state" "state=starting"
kill "$pid" 2>/dev/null || true
wait "$pid" 2>/dev/null || true
echo active > "$T/active"
H action ethernet

# --- status, against a stand-in API ---------------------------------------------
cat > "$T/api.py" <<'EOF'
import json, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
log = open(sys.argv[2], "a")
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def reply(self, code, obj):
        b = json.dumps(obj).encode()
        self.send_response(code); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def authed(self): return self.headers.get("X-FTL-SID") == "SID1"
    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return json.loads(self.rfile.read(n) or b"{}")
    def do_POST(self):
        b = self.body()
        log.write(f"POST {self.path} {json.dumps(b, sort_keys=True)}\n"); log.flush()
        if self.path == "/api/auth":
            good = b.get("password") == "s3cret"
            return self.reply(200 if good else 401, {"session": {"valid": good, "sid": "SID1" if good else None}})
        if self.path == "/api/dns/blocking" and self.authed():
            return self.reply(200, {"blocking": "enabled" if b.get("blocking") else "disabled", "timer": b.get("timer")})
        self.reply(401, {"error": {}})
    def do_GET(self):
        if not self.authed(): return self.reply(401, {"error": {}})
        if self.path == "/api/stats/summary":
            return self.reply(200, {"queries": {"total": 12345, "blocked": 2345, "percent_blocked": 18.99596},
                                    "clients": {"active": 7, "total": 9}, "gravity": {"domains_being_blocked": 81234}})
        if self.path == "/api/dns/blocking":
            return self.reply(200, {"blocking": "disabled", "timer": 299.5})
        self.reply(404, {})
    def do_DELETE(self):
        log.write(f"DELETE {self.path} {self.headers.get('X-FTL-SID')}\n"); log.flush()
        self.send_response(204); self.end_headers()
srv = HTTPServer(("127.0.0.1", 0), H)
open(sys.argv[1], "w").write(str(srv.server_address[1]))
srv.serve_forever()
EOF
python3 "$T/api.py" "$T/port" "$T/api.log" &
SERVER_PID=$!
for _ in $(seq 50); do [ -s "$T/port" ] && break; sleep 0.1; done
export ZEROOS_PIHOLE_API="http://127.0.0.1:$(cat "$T/port")/api/"
H status > "$T/status"
has "status: mode" "$T/status" "mode=ethernet"
has "status: on" "$T/status" "state=on"
has "status: the address to give the router" "$T/status" "address=192.168.1.50"
has "status: cable in" "$T/status" "carrier=1"
has "status: the password" "$T/status" "password=$pw"
has "status: signed in to the API" "$T/status" "api=ok"
has "status: queries" "$T/status" "queries=12345"
has "status: blocked" "$T/status" "blocked=2345"
has "status: percent" "$T/status" "percent=19.0"
has "status: blocklist size" "$T/status" "domains=81234"
has "status: devices" "$T/status" "clients=7"
has "status: paused" "$T/status" "blocking=disabled"
has "status: time left" "$T/status" "timer=299"
has "status: lists downloaded" "$T/status" "gravity=done"
has "status: signs out again" "$T/api.log" "DELETE /api/auth SID1"
echo "mode=ethernet" > "$R/run/zeroos/router.state"
H status > "$T/status"
has "status: Router's mode, for the clash" "$T/status" "router=ethernet"
rm -f "$R/run/zeroos/pihole-cli-pw"; echo "wrong" > "$R/run/zeroos/pihole-cli-pw"
H status > "$T/status"
has "status: no numbers without the CLI password" "$T/status" "api=noauth"
hasnt "status: no numbers without the CLI password (2)" "$T/status" "queries="
rm -f "$R/run/zeroos/pihole-cli-pw"; echo "s3cret" > "$R/run/zeroos/pihole-cli-pw"

H action wifi
H status > "$T/status"
has "status on Wi-Fi: the Wi-Fi address" "$T/status" "address=192.168.1.73"
has "status on Wi-Fi: the Wi-Fi interface" "$T/status" "iface=wlan0"

# --- pause and resume --------------------------------------------------------------
: > "$T/api.log"
H pause 300
has "pause: five minutes" "$T/api.log" 'POST /api/dns/blocking {"blocking": false, "timer": 300}'
H pause 0
has "pause: until resumed (no timer)" "$T/api.log" 'POST /api/dns/blocking {"blocking": false}'
H resume
has "resume" "$T/api.log" 'POST /api/dns/blocking {"blocking": true}'
H pause abc 2>/dev/null && bad "pause takes only a number" || ok "pause takes only a number"

# --- the blocklists --------------------------------------------------------------
: > "$LOG"
H gravity
has "gravity: pihole -g" "$LOG" "pihole -g"
has "gravity: done" "$R/run/zeroos/pihole-gravity.state" "state=done"
touch "$T/gravity-fails"
H gravity
has "gravity: failed" "$R/run/zeroos/pihole-gravity.state" "state=failed"
has "gravity: why" "$R/run/zeroos/pihole-gravity.state" "error=[x] Unable to download lists"
rm -f "$T/gravity-fails"

# --- a new password --------------------------------------------------------------
: > "$LOG"
H action password
pw2=$(cat "$R/var/lib/zeroos/pihole/password")
[ "$pw2" != "$pw" ] && ok "password: a new one" || bad "password: unchanged"
has "password: to FTL" "$LOG" "webserver.api.password $pw2"
has "password: Pi-hole stays on" "$R/run/zeroos/pihole.state" "state=on"

# --- off ------------------------------------------------------------------------
: > "$LOG"
H action off
has "off: FTL stopped" "$LOG" "systemctl stop pihole-FTL.service"
has "off: kept off" "$R/var/lib/zeroos/pihole.mode" "off"
H status > "$T/status"
has "off: status says so" "$T/status" "state=off"
has "off: no API asked" "$T/status" "api=off"
: > "$LOG"
H gravity
hasnt "off: the weekly update does nothing" "$LOG" "pihole -g"
: > "$LOG"
H setup
hasnt "off: not started at boot" "$LOG" "systemctl start"
echo wifi > "$R/var/lib/zeroos/pihole.mode"
H setup
has "on: started again at boot" "$LOG" "systemctl start --no-block pihole-FTL.service"
H status > "$T/status"
has "on at boot: on once FTL is" "$T/status" "state=on"
echo failed > "$T/active"
H status > "$T/status"
has "on at boot: FTL failed" "$T/status" "state=error"
echo inactive > "$T/active"
echo "state=on" > "$R/run/zeroos/pihole.state"
H status > "$T/status"
has "on: FTL stopped by hand" "$T/status" "state=stopped"
echo active > "$T/active"
H action bogus 2>/dev/null && bad "unknown action refused" || ok "unknown action refused"

# --- the package's own files agree with each other ----------------------------------
F=$ROOT/files
for u in "$F"/*.service; do
    grep -q "^ExecStart=/usr/lib/zeroos/pihole " "$u" && ok "$(basename "$u") runs the helper" || bad "$(basename "$u"): ExecStart"
done
for u in ethernet wifi off password; do
    has "polkit allows $u" "$F/92-zeroos-pihole.rules" "zeroos-pihole@$u.service"
done
has "polkit: only start" "$F/92-zeroos-pihole.rules" 'verb == "start"'
for f in $(sed -n 's/.*\$F\/\([A-Za-z0-9@._-]*\).*/\1/p' "$ROOT/pihole.pkg"); do
    [ -f "$F/$f" ] && ok "pkg ships $f" || bad "pkg names $f, which isn't in files/"
done
# shellcheck disable=SC1090
ENABLE=$(. "$ROOT/pihole.pkg"; echo "$ENABLE")
for u in $ENABLE; do
    [ -f "$F/$u" ] && ok "enabled unit $u is shipped" || bad "ENABLE names $u, which isn't in files/"
done

[ "$fails" = 0 ] || { echo "$fails failed"; exit 1; }
echo "pihole-test: all passed"
