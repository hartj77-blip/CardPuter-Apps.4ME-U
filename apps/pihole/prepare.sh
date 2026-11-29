#!/usr/bin/env bash
# Pi-hole's three parts (README.md), into $WORK/pihole, kept if they are
# already there:
#   - FTL, the DNS server with the web server and the API built in: Pi-hole's
#     own arm64 release binary, checked against the SHA-256 below;
#   - the core scripts (pihole, gravity.sh and friends), at one commit;
#   - the web admin interface, at one commit.
# These are the same files Pi-hole's own installer puts on a Raspberry Pi; the
# package puts them in the same places (pihole.pkg), so `pihole` and the web
# admin work as Pi-hole documents them.
#
# Two changes to the core scripts, both because ZeroOS installs and updates
# Pi-hole through the Apps app, not from a git checkout:
#   - `pihole -up`, `repair`, `checkout` and `uninstall` say so and stop;
#   - the logrotate file is rendered as the installer would.
#
# To move to a newer Pi-hole: change the three versions, commits and the
# SHA-256 together, raise APP_VERSION, and check the release notes for a new
# file the installer puts somewhere.
set -euo pipefail
OUT=$WORK/pihole

FTL_VERSION=v6.9
FTL_URL=https://github.com/pi-hole/FTL/releases/download/$FTL_VERSION/pihole-FTL-arm64
FTL_SHA256=00c1d51bca1f9539af7cada95532cdabf9755a42fd8e41802c75e5758a8daa60
CORE_VERSION=v6.6
CORE_URL=https://github.com/pi-hole/pi-hole
CORE_COMMIT=f7c0220e63e753c664a1ec08d42d6b647b86005d
WEB_VERSION=v6.6.1
WEB_URL=https://github.com/pi-hole/web
WEB_COMMIT=fb699c4e3fd6965d1c9a5253250d8a9b3c6f7a0e

# Fetched again when this script changes (the versions are named here).
stamp=$(cat "$0" | sha256sum | cut -d' ' -f1)
if [ "$(cat "$OUT/stamp" 2>/dev/null)" = "$stamp" ] && [ -x "$OUT/pihole-FTL" ] &&
   [ -f "$OUT/core/gravity.sh" ] && [ -f "$OUT/web/index.lp" ]; then
    exit 0
fi
for tool in git curl sha256sum python3; do
    command -v "$tool" >/dev/null || { echo "error: Pi-hole's prepare.sh needs $tool" >&2; exit 1; }
done
rm -rf "$OUT"
mkdir -p "$OUT"

# fetch URL COMMIT DIR: that one commit, whatever the branches say now.
fetch() {
    git init -q "$3"
    git -C "$3" fetch -q --depth 1 "$1" "$2"
    git -C "$3" -c advice.detachedHead=false checkout -q FETCH_HEAD
    [ "$(git -C "$3" rev-parse HEAD)" = "$2" ] || { echo "error: $1 isn't at $2" >&2; exit 1; }
    # The repository's own dot files (.git, .github, editor settings) stay behind.
    find "$3" -mindepth 1 -maxdepth 1 -name '.*' -exec rm -rf {} +
}

curl -fsSL --retry 3 -o "$OUT/pihole-FTL" "$FTL_URL"
echo "$FTL_SHA256  $OUT/pihole-FTL" | sha256sum -c --quiet - ||
    { echo "error: $FTL_URL isn't the file this script was written for" >&2; exit 1; }
chmod 0755 "$OUT/pihole-FTL"

fetch "$CORE_URL" "$CORE_COMMIT" "$OUT/core"
fetch "$WEB_URL" "$WEB_COMMIT" "$OUT/web"
# Only what runs on the device.
rm -rf "$OUT/core/test" "$OUT/core/AGENTS.md" "$OUT/web/node_modules"

# The versions, for /etc/pihole/versions (the web admin's footer, pihole -v).
cat > "$OUT/versions.txt" <<EOF
CORE_VERSION=$CORE_VERSION
CORE_HASH=${CORE_COMMIT:0:8}
WEB_VERSION=$WEB_VERSION
WEB_HASH=${WEB_COMMIT:0:8}
FTL_VERSION=$FTL_VERSION
EOF

# Updates come from the Apps app: the commands that would fetch Pi-hole from
# git say so instead. Each function is replaced whole, and only if it is
# there exactly once.
python3 - "$OUT/core/pihole" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p).read()
note = ('zeroosManaged() {\n'
        '  echo "  Pi-hole on ZeroOS is installed and updated with the Apps app (Pi-hole, Update),"\n'
        '  echo "  not from git. Remove it there too."\n'
        '  exit 0\n'
        '}\n\n')
for name in ("updatePiholeFunc", "repairPiholeFunc", "uninstallFunc", "piholeCheckoutFunc"):
    pat = re.compile(r"^%s\(\) \{\n.*?^\}\n" % name, re.M | re.S)
    if len(pat.findall(s)) != 1:
        sys.exit(f"error: pihole: {name}() found {len(pat.findall(s))} times, expected 1")
    s = pat.sub("%s() {\n  zeroosManaged\n}\n" % name, s, count=1)
anchor = "updatePiholeFunc() {\n"
if s.count(anchor) != 1:
    sys.exit("error: pihole: no place for zeroosManaged()")
s = s.replace(anchor, note + anchor, 1)
open(p, "w").write(s)
PY
grep -q "zeroosManaged" "$OUT/core/pihole" || { echo "error: pihole script not patched" >&2; exit 1; }

# logrotate: as the installer renders it (su to the owner of /var/log,
# root on Raspberry Pi OS).
sed 's/# su #/su root root/' "$OUT/core/advanced/Templates/logrotate" > "$OUT/logrotate"
grep -q "su root root" "$OUT/logrotate" || { echo "error: logrotate template changed" >&2; exit 1; }

echo "$stamp" > "$OUT/stamp"
echo "pihole: FTL $FTL_VERSION, core $CORE_VERSION, web $WEB_VERSION in $OUT" >&2
