#!/bin/bash
# zeroos-sync address against a made-up Syncthing API (no Syncthing needed).
set -eu
SYNC=$(cd "$(dirname "$0")/../files" && pwd)/zeroos-sync
T=$(mktemp -d); trap 'kill ${PID:-0} 2>/dev/null; rm -rf "$T"' EXIT
export HOME=$T
DEV=AAAAAAA-BBBBBBB-CCCCCCC-DDDDDDD-EEEEEEE-FFFFFFF-GGGGGGG-HHHHHHH
PORT=$(python3 -c 'import socket;s=socket.socket();s.bind(("127.0.0.1",0));print(s.getsockname()[1])')
cat > "$T/fake.py" <<PY
import json, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
dev = {"deviceID": "$DEV", "name": "PC", "addresses": ["dynamic"]}
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, obj):
        b = json.dumps(obj).encode(); self.send_response(200)
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if self.path.startswith("/rest/config/devices/"): self.send(dev)
        elif self.path.startswith("/rest/system/connections"):
            self.send({"connections": {"$DEV": {"connected": True, "address": "tcp://10.0.0.7:22000"}}})
        else: self.send({})
    def do_PUT(self):
        global dev
        dev = json.loads(self.rfile.read(int(self.headers["Content-Length"]))); self.send(None)
HTTPServer(("127.0.0.1", $PORT), H).serve_forever()
PY
python3 "$T/fake.py" & PID=$!
export ZEROOS_SYNCTHING_API=http://127.0.0.1:$PORT
for i in $(seq 50); do curl -s -o /dev/null "$ZEROOS_SYNCTHING_API/x" && break; sleep 0.1; done
fail() { echo "FAIL: $*"; exit 1; }

out=$("$SYNC" address $DEV)
echo "$out" | grep -q "^address	automatic$" || fail "default: $out"
echo "$out" | grep -q "^connected	10.0.0.7:22000$" || fail "live address: $out"

for a in 192.168.1.50 mypc.local:22001 tcp://10.1.1.1:9 "[fe80::1]:22000"; do
    "$SYNC" address $DEV "$a" | grep -q ok || fail "set $a"
done
"$SYNC" address $DEV 192.168.1.50 >/dev/null
"$SYNC" address $DEV | grep -q "^address	192.168.1.50:22000$" || fail "shows the fixed address"
python3 - "$ZEROOS_SYNCTHING_API" $DEV <<'PY' || fail "discovery must stay on as a fallback"
import json, sys, urllib.request
d = json.load(urllib.request.urlopen(sys.argv[1] + "/rest/config/devices/" + sys.argv[2]))
assert d["addresses"] == ["tcp://192.168.1.50:22000", "dynamic"], d["addresses"]
PY
for bad in "a b" "host:99999" "ht!tp" "-x" "192.168.1.50;ls" "http://pc"; do
    "$SYNC" address $DEV "$bad" >/dev/null 2>&1 && fail "should refuse: $bad"
done
"$SYNC" address $DEV "" | grep -q ok || fail "blank"
"$SYNC" address $DEV | grep -q "^address	automatic$" || fail "blank goes back to automatic"
echo "address tests passed"
