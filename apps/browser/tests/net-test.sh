#!/usr/bin/env bash
# The Browser's requests against a stand-in web site (fake_site.py), over real
# HTTP with the real curl: pages and their saved copies, redirects, cookies,
# what a site is told about you, forms (POST and file uploads), a sign-in,
# error pages, files too big to be pages, and downloads.
#   apps/browser/tests/net-test.sh [build-dir]     (default: build/headless)
# Needs: curl, python3.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
BUILD=$(realpath "${1:-$ROOT/build/headless}")
[ -x "$BUILD/browser_net_test" ] || { echo "FAIL $BUILD/browser_net_test isn't built"; exit 1; }
LOG=$(mktemp)
python3 "$HERE/fake_site.py" > "$LOG" &
SITE=$!
trap 'kill "$SITE" 2>/dev/null || true; rm -f -- "$LOG"' EXIT
for _ in $(seq 50); do [ -s "$LOG" ] && break; sleep 0.1; done
PORT=$(head -n 1 "$LOG")
[ -n "$PORT" ] || { echo "FAIL the stand-in site didn't start"; exit 1; }
# Straight to the stand-in site, whatever proxy this machine uses for the web.
env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY \
    "$BUILD/browser_net_test" "http://127.0.0.1:$PORT"
# No password ever reached the site in an address.
if grep -q 'lace' "$LOG"; then echo "FAIL a password was in an address"; exit 1; fi
echo "ok   browser requests: $(($(wc -l < "$LOG") - 1)) made to the stand-in site"
