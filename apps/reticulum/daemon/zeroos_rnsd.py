#!/usr/bin/python3
# Reticulum (README.md): zeroos-rnsd, the app's daemon. It runs Reticulum and
# an LXMF router (the messaging layer Sideband, NomadNet and MeshChat use) for
# the person using the Cardputer, keeps their messages while the app is
# closed, and answers the app on a Unix socket.
#
# Reticulum and LXMF come with the app (/usr/lib/zeroos/reticulum/vendor,
# fetched at pinned versions by prepare.sh): Debian doesn't package them.
#
# Where things are (ZEROOS_RNS_DATA moves them, for tests):
#   ~/.local/share/zeroos/reticulum/
#       on              the app turned it on: the service starts at boot
#       settings.json   name, links, radio settings (written here only)
#       identity        this device's Reticulum identity (its address)
#       messages.db     messages, peers, propagation nodes (store.py)
#       rns/            Reticulum's config (made afresh at every start from
#                       settings.json), storage and interfaces/
#       lxmf/           the LXMF router's storage
#       cap-on          the Cap LoRa-1262 is wanted: the service's root
#                       helper turns the cap's power and antenna on
#   /run/zeroos-reticulum/ctl.sock   the app's socket (ZEROOS_RNS_SOCKET)
#
# The socket speaks one JSON object per line each way: {"op": ...} in, an
# answer with "ok" out. The ops are in Daemon.handle(). Changing a link or a
# radio setting saves it and restarts the daemon (exit 75; systemd starts it
# again), since Reticulum's interfaces are only set up at start.
import json
import os
import re
import secrets
import shutil
import signal
import socket
import socketserver
import sys
import threading
import time
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
VENDOR = os.environ.get("ZEROOS_RNS_VENDOR", os.path.join(HERE, "vendor"))
if os.path.isdir(VENDOR):
    sys.path.insert(0, VENDOR)
sys.path.insert(0, HERE)

import RNS  # noqa: E402
import LXMF  # noqa: E402
from store import Store  # noqa: E402

RESTART = 75
HOME = os.path.expanduser("~")
DATA = os.environ.get("ZEROOS_RNS_DATA", os.path.join(HOME, ".local/share/zeroos/reticulum"))
SOCKET = os.environ.get("ZEROOS_RNS_SOCKET", "/run/zeroos-reticulum/ctl.sock")

# Names of the links, as Reticulum and the app know them.
IF_AUTO, IF_HUB, IF_CAP, IF_USB = "Local network", "Internet hub", "Cap LoRa-1262", "USB RNode"

DEFAULTS = {
    "name": "",
    "auto": True,             # AutoInterface: other Reticulum devices on this network
    "hub_on": False,          # TCPClientInterface to "hub"
    "hub": "",                # host:port
    "cap": False,             # the Cap LoRa-1262 (cap1262.py)
    "usb": False,             # an RNode on USB (RNodeInterface)
    "usb_port": "",           # "" finds it
    "freq": 867200000,        # the LoRa settings both radios use
    "bw": 125000,
    "sf": 8,
    "cr": 5,
    "txp": 14,
    "announce_every": 180,    # minutes; 0: only when asked
    "prop": "auto",           # propagation node: off, auto (nearest heard), or an address
    "transport": False,       # pass on other people's traffic
}
RESTART_KEYS = {"auto", "hub_on", "hub", "cap", "usb", "usb_port", "freq", "bw", "sf", "cr", "txp", "transport"}
BANDWIDTHS = [7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000]
HEX32 = re.compile(r"^[0-9a-f]{32}$")
LOOK_FOR_S = 120              # how long a message waits for an unknown address
PROP_FRESH_S = 86400          # "auto" prefers propagation nodes heard this recently

# LXMF fields (LXMF/LXMF.py) the app describes, and the ones that are for
# the other program, not the person: a message with only those is dropped.
F_TELEMETRY, F_TELEMETRY_STREAM, F_ICON, F_FILES, F_IMAGE, F_AUDIO = 0x02, 0x03, 0x04, 0x05, 0x06, 0x07
F_COMMANDS, F_RESULTS, F_TICKET = 0x09, 0x0A, 0x0C
F_REPLY_TO, F_REPLY_QUOTE, F_REACTION = 0x30, 0x31, 0x40
NOT_FOR_PEOPLE = {F_ICON, F_COMMANDS, F_RESULTS, F_TICKET, F_TELEMETRY_STREAM}
REACTION_TO, REACTION_CONTENT = 0x00, 0x01


def hexh(b):
    return b.hex() if b else ""


def valid(key, v):
    """The value to store for a setting, or None if it isn't one."""
    if key not in DEFAULTS:
        return None
    t = type(DEFAULTS[key])
    if t is bool:
        return v if isinstance(v, bool) else None
    if t is int:
        if isinstance(v, bool) or not isinstance(v, (int, float)):
            return None
        v = int(v)
        ok = {"freq": 137000000 <= v <= 1020000000, "bw": v in BANDWIDTHS, "sf": 5 <= v <= 12,
              "cr": 5 <= v <= 8, "txp": -9 <= v <= 22, "announce_every": 0 <= v <= 10080}
        return v if ok.get(key, False) else None
    if not isinstance(v, str):
        return None
    v = v.strip()
    if key == "name":
        return v[:32]
    if key == "hub":
        if v == "":
            return v
        m = re.match(r"^([A-Za-z0-9.\-]+|\[[0-9A-Fa-f:]+\])(?::(\d{1,5}))?$", v)
        return v if m and (m.group(2) is None or 0 < int(m.group(2)) < 65536) else None
    if key == "prop":
        v = v.lower()
        return v if v in ("off", "auto") or HEX32.match(v) else None
    if key == "usb_port":
        return v if v == "" or v.startswith("/dev/") else None
    return None


def size_text(n):
    if n < 1024:
        return "%d B" % n
    if n < 1024 * 1024:
        return "%d KB" % round(n / 1024)
    return "%.1f MB" % (n / 1048576)


def text_of(v):
    if isinstance(v, bytes):
        return v.decode("utf-8", "replace")
    return v if isinstance(v, str) else ""


def short_quote(q):
    q = " ".join(q.split())
    return "\"%s\"" % (q[:40] + "..." if len(q) > 40 else q)


def describe_fields(fields, quote=lambda lxm: "", has_text=False):
    """What a message carries besides its text, in words, one thing a line:
    the app can't show pictures, sound or files, but says they came.
    quote(hash hex) gives the text of a message here, ours or theirs, for a
    reaction or a reply. Sideband can put its location on every message:
    that is only mentioned on one with no text. None when the message holds
    only what is for the other program (a command, a ticket, its icon)."""
    if not isinstance(fields, dict) or not fields:
        return ""
    lines = []
    unknown = False
    for key, v in fields.items():
        try:
            if key == F_IMAGE:
                lines.append("Picture, %s (not shown here)" % size_text(len(v[1])))
            elif key == F_AUDIO:
                lines.append("Voice message, %s (not played here)" % size_text(len(v[1])))
            elif key == F_FILES:
                for f in v:
                    lines.append("File %s, %s (not kept here)" % (text_of(f[0])[:40] or "?", size_text(len(f[1]))))
            elif key == F_REACTION:
                to = v.get(REACTION_TO)
                q = quote(to.hex()) if isinstance(to, bytes) else ""
                lines.append("Reacted %s" % (text_of(v.get(REACTION_CONTENT))[:16] or "?") +
                             (" to " + short_quote(q) if q.strip() else ""))
            elif key == F_REPLY_TO and F_REPLY_QUOTE not in fields:
                q = quote(v.hex()) if isinstance(v, bytes) else ""
                if q.strip():
                    lines.insert(0, "Replying to " + short_quote(q))
            elif key == F_REPLY_QUOTE:
                q = text_of(v)
                if q.strip():
                    lines.insert(0, "Replying to " + short_quote(q))
            elif key == F_TELEMETRY:
                if not has_text:
                    lines.append("Location or sensor readings (not shown here)")
            elif key not in NOT_FOR_PEOPLE:
                unknown = True
        except (TypeError, IndexError, KeyError, AttributeError):
            unknown = True
    # A field this app doesn't know is only worth a word on a message with
    # nothing else to read (a thread or renderer field rides on plain text).
    if unknown and not lines and not has_text:
        lines.append("Something this app can't show")
    if not lines:
        return None
    return "\n".join(dict.fromkeys(lines))


def find_rnode(port):
    """The USB RNode's serial port: the one set, or the first USB serial device."""
    if port:
        return port if os.path.exists(port) else None
    by_id = "/dev/serial/by-id"
    if os.path.isdir(by_id):
        for n in sorted(os.listdir(by_id)):
            return os.path.join(by_id, n)
    for p in ("/dev/ttyACM0", "/dev/ttyUSB0"):
        if os.path.exists(p):
            return p
    return None


def pick_prop(props, now):
    """The propagation node "auto" uses: the nearest heard in the last day
    (an unknown distance counts as farthest), else the one heard last."""
    if not props:
        return None
    fresh = [p for p in props if now - p["heard_at"] < PROP_FRESH_S]
    if fresh:
        return min(fresh, key=lambda p: (p["hops"] < 0, p["hops"], -p["heard_at"]))["hash"]
    return max(props, key=lambda p: p["heard_at"])["hash"]


class Daemon:
    def __init__(self):
        os.makedirs(DATA, exist_ok=True)
        self.lock = threading.RLock()
        self.settings = self.load_settings()
        self.log = deque(maxlen=300)
        self.revs = {"chats": 1, "peers": 1, "net": 1, "log": 1}
        self.started = time.time()
        self.announced_at = 0
        self.synced_at = 0
        self.sync_state = ""
        self.restart_at = 0
        self.pending = {}         # our message id -> {"peer", "lxm", "since", "asked_at"}
        self.usb_port = None
        self.store = Store(os.path.join(DATA, "messages.db"))

    # ---- Settings
    def load_settings(self):
        s = dict(DEFAULTS)
        try:
            with open(os.path.join(DATA, "settings.json")) as f:
                for k, v in json.load(f).items():
                    v = valid(k, v)
                    if v is not None:
                        s[k] = v
        except (OSError, ValueError):
            pass
        return s

    def save_settings(self):
        path = os.path.join(DATA, "settings.json")
        with open(path + ".tmp", "w") as f:
            json.dump(self.settings, f, indent=1, sort_keys=True)
        os.replace(path + ".tmp", path)
        marker = os.path.join(DATA, "cap-on")
        if self.settings["cap"]:
            open(marker, "a").close()
        elif os.path.exists(marker):
            os.remove(marker)

    def rns_config(self):
        s = self.settings
        share = os.environ.get("ZEROOS_RNS_SHARE", "yes")
        lines = ["# Made by zeroos-rnsd from settings.json at every start: changes here are lost.",
                 "[reticulum]",
                 "  enable_transport = %s" % ("yes" if s["transport"] else "no"),
                 "  share_instance = %s" % share,
                 "  panic_on_interface_error = no",
                 "", "[logging]", "  loglevel = 4", "", "[interfaces]"]
        if s["auto"]:
            lines += ["  [[%s]]" % IF_AUTO, "    type = AutoInterface", "    enabled = yes"]
            group = os.environ.get("ZEROOS_RNS_AUTO_GROUP")
            if group:
                lines.append("    group_id = %s" % group)
        if s["hub_on"] and s["hub"]:
            host, _, port = s["hub"].rpartition(":") if ":" in s["hub"] and not s["hub"].endswith("]") else (s["hub"], "", "4242")
            lines += ["  [[%s]]" % IF_HUB, "    type = TCPClientInterface", "    enabled = yes",
                      "    target_host = %s" % host.strip("[]"), "    target_port = %s" % (port or "4242")]
        radio = ["    frequency = %d" % s["freq"], "    bandwidth = %d" % s["bw"],
                 "    spreadingfactor = %d" % s["sf"], "    codingrate = %d" % s["cr"],
                 "    txpower = %d" % s["txp"]]
        if s["cap"]:
            lines += ["  [[%s]]" % IF_CAP, "    type = Cap1262Interface", "    enabled = yes"] + radio
        if s["usb"]:
            self.usb_port = find_rnode(s["usb_port"])
            if self.usb_port:
                lines += ["  [[%s]]" % IF_USB, "    type = RNodeInterface", "    enabled = yes",
                          "    port = %s" % self.usb_port] + radio
        for extra in filter(None, os.environ.get("ZEROOS_RNS_EXTRA", "").split("|")):
            lines.append(extra)   # tests: a TCP link between two daemons
        return "\n".join(lines) + "\n"

    # ---- Starting
    def logcall(self, line):
        with self.lock:
            self.log.append(line)
            self.revs["log"] += 1
        sys.stderr.write(line + "\n")

    def start(self):
        rns_dir = os.path.join(DATA, "rns")
        os.makedirs(os.path.join(rns_dir, "interfaces"), exist_ok=True)
        with open(os.path.join(rns_dir, "config"), "w") as f:
            f.write(self.rns_config())
        shutil.copyfile(os.path.join(HERE, "cap1262.py"), os.path.join(rns_dir, "interfaces", "Cap1262Interface.py"))
        self.save_settings()

        self.reticulum = RNS.Reticulum(configdir=rns_dir, logdest=self.logcall)
        id_path = os.path.join(DATA, "identity")
        self.identity = RNS.Identity.from_file(id_path) if os.path.isfile(id_path) else None
        if self.identity is None:
            self.identity = RNS.Identity()
            self.identity.to_file(id_path)
            os.chmod(id_path, 0o600)
        self.router = LXMF.LXMRouter(identity=self.identity, storagepath=os.path.join(DATA, "lxmf"),
                                     autopeer=False)
        self.dest = self.router.register_delivery_identity(self.identity, display_name=self.settings["name"] or None)
        # Path answers carry the name too, even when it was set after start.
        self.dest.set_default_app_data(lambda: self.router.get_announce_app_data(self.dest.hash))
        self.router.register_delivery_callback(self.delivered)
        RNS.Transport.register_announce_handler(AnnounceHandler(self, "lxmf.delivery"))
        RNS.Transport.register_announce_handler(AnnounceHandler(self, "lxmf.propagation"))
        self.address = hexh(self.dest.hash)
        self.choose_prop()
        # Ours that were on their way when we stopped go out again.
        for m in self.store.unsettled():
            self.pending[m["id"]] = {"peer": m["peer"], "lxm": None, "since": time.time(), "asked_at": 0}
        threading.Thread(target=self.housekeeping, daemon=True, name="housekeeping").start()

    def choose_prop(self):
        p = self.settings["prop"]
        h = None
        if p == "auto":
            h = pick_prop(self.store.props(), time.time())
        elif p != "off":
            h = p
        current = hexh(getattr(self.router, "outbound_propagation_node", None))
        if h and h != current:
            self.router.set_outbound_propagation_node(bytes.fromhex(h))
        self.prop = h

    # ---- Background work
    def housekeeping(self):
        time.sleep(3)
        if self.settings["announce_every"] or self.settings["name"]:
            self.announce()
        last_sync_try = 0
        while True:
            try:
                now = time.time()
                self.push_pending()
                every = self.settings["announce_every"] * 60
                if every and now - self.announced_at > every:
                    self.announce()
                if now - last_sync_try > 3600:
                    last_sync_try = now
                    if self.settings["prop"] == "auto":
                        self.choose_prop()      # the nearest may have gone quiet
                    if self.prop:
                        self.sync()
                self.watch_sync()
                if self.settings["usb"] and not self.usb_port and find_rnode(self.settings["usb_port"]):
                    self.restart_soon("an RNode was plugged in")
            except Exception as e:
                RNS.log("zeroos-rnsd: housekeeping: %s" % e, RNS.LOG_ERROR)
            if self.restart_at and time.time() >= self.restart_at:
                os.kill(os.getpid(), signal.SIGUSR1)
            time.sleep(1)

    def restart_soon(self, why):
        RNS.log("zeroos-rnsd: restarting: " + why, RNS.LOG_NOTICE)
        self.restart_at = time.time() + 0.5

    def announce(self):
        self.router.announce(self.dest.hash)
        with self.lock:
            self.announced_at = time.time()
            self.revs["net"] += 1

    def sync(self):
        if not self.prop:
            return False
        self.router.request_messages_from_propagation_node(self.identity)
        with self.lock:
            self.synced_at = time.time()
            self.sync_state = "Asking"
            self.revs["net"] += 1
        return True

    def watch_sync(self):
        st = getattr(self.router, "propagation_transfer_state", None)
        names = {LXMF.LXMRouter.PR_IDLE: "", LXMF.LXMRouter.PR_COMPLETE: "Done",
                 LXMF.LXMRouter.PR_NO_PATH: "Not found", LXMF.LXMRouter.PR_LINK_FAILED: "No link",
                 LXMF.LXMRouter.PR_TRANSFER_FAILED: "Failed", LXMF.LXMRouter.PR_NO_IDENTITY_RCVD: "Failed",
                 LXMF.LXMRouter.PR_NO_ACCESS: "Not allowed"}
        text = names.get(st, "Asking") if st is not None else ""
        if self.sync_state and text != self.sync_state and not (text == "" and self.sync_state == "Asking"):
            with self.lock:
                self.sync_state = text
                self.revs["net"] += 1

    # ---- Messages
    def delivered(self, message):
        lxm = hexh(message.hash)
        if self.store.have_lxm(lxm):
            return
        peer = hexh(message.source_hash)
        # LXMF passes on messages whose signature doesn't match the key of
        # the address they claim to be from: anyone could have written them.
        # Those go. One from an address whose key isn't known yet can't be
        # checked: it's kept, marked, and we ask for their key.
        verified = 1
        if not message.signature_validated:
            if message.unverified_reason == LXMF.LXMessage.SOURCE_UNKNOWN:
                verified = 0
                try:
                    RNS.Transport.request_path(message.source_hash)
                except Exception:
                    pass
            else:
                RNS.log("zeroos-rnsd: dropped a message claiming to be from %s: its signature isn't theirs" % peer,
                        RNS.LOG_WARNING)
                return
        text = message.content_as_string() or ""
        title = message.title_as_string() or ""
        extra = describe_fields(message.fields, self.store.text_of_lxm, bool(text.strip() or title.strip()))
        if extra is None:
            if not text.strip() and not title.strip():
                return            # a command or ticket for the program, nothing to read
            extra = ""
        method = {LXMF.LXMessage.OPPORTUNISTIC: "single packet", LXMF.LXMessage.DIRECT: "direct link",
                  LXMF.LXMessage.PROPAGATED: "propagation node", LXMF.LXMessage.PAPER: "paper"}.get(message.method, "")
        at = message.timestamp if message.timestamp and abs(message.timestamp - time.time()) < 86400 * 365 else time.time()
        self.store.add({"id": secrets.token_hex(8), "peer": peer, "out": 0, "text": text, "title": title,
                        "extra": extra, "verified": verified, "at": at, "state": "received", "method": method,
                        "rssi": message.rssi, "snr": message.snr, "unread": 1, "lxm": lxm})
        with self.lock:
            self.revs["chats"] += 1

    def send(self, peer, text):
        mid = secrets.token_hex(8)
        self.store.add({"id": mid, "peer": peer, "out": 1, "text": text, "at": time.time(), "state": "sending",
                        "note": "", "unread": 0})
        with self.lock:
            self.pending[mid] = {"peer": peer, "lxm": None, "since": time.time(), "asked_at": 0}
            self.revs["chats"] += 1
        self.push_pending()
        return mid

    def retry(self, mid):
        m = self.store.message(mid)
        if not m or not m["out"] or m["state"] != "failed":
            return False
        self.store.update(mid, state="sending", note="", at=time.time())
        with self.lock:
            self.pending[mid] = {"peer": m["peer"], "lxm": None, "since": time.time(), "asked_at": 0}
            self.revs["chats"] += 1
        self.push_pending()
        return True

    def push_pending(self):
        with self.lock:
            items = list(self.pending.items())
        for mid, p in items:
            try:
                self.push_one(mid, p)
            except Exception as e:
                RNS.log("zeroos-rnsd: sending %s: %s" % (mid, e), RNS.LOG_ERROR)
                self.settle(mid, "failed", "Couldn't send: %s" % e)

    def push_one(self, mid, p):
        now = time.time()
        if p["lxm"] is None:
            dh = bytes.fromhex(p["peer"])
            ident = RNS.Identity.recall(dh)
            if ident is None:
                if now - p["since"] > LOOK_FOR_S:
                    self.settle(mid, "failed", "Not found: they need to announce first")
                    return
                if now - p["asked_at"] > 15:
                    p["asked_at"] = now
                    RNS.Transport.request_path(dh)
                    self.note(mid, "Looking for them")
                return
            m = self.store.message(mid)
            if m is None:
                with self.lock:
                    self.pending.pop(mid, None)
                return
            dest = RNS.Destination(ident, RNS.Destination.OUT, RNS.Destination.SINGLE, "lxmf", "delivery")
            lxm = LXMF.LXMessage(dest, self.dest, m["text"], title="", desired_method=LXMF.LXMessage.DIRECT,
                                 stamp_cost=self.router.get_outbound_stamp_cost(dh), include_ticket=True)
            lxm.try_propagation_on_fail = bool(self.prop)
            p["lxm"] = lxm
            self.router.handle_outbound(lxm)
            self.note(mid, "")
            return
        lxm = p["lxm"]
        st = lxm.state
        method = {LXMF.LXMessage.OPPORTUNISTIC: "single packet", LXMF.LXMessage.DIRECT: "direct link",
                  LXMF.LXMessage.PROPAGATED: "propagation node"}.get(lxm.method, "")
        if st == LXMF.LXMessage.DELIVERED:
            self.settle(mid, "delivered", "", method, hexh(lxm.hash))
        elif st == LXMF.LXMessage.SENT and lxm.method in (LXMF.LXMessage.PROPAGATED, LXMF.LXMessage.OPPORTUNISTIC):
            note = "Left with the propagation node" if lxm.method == LXMF.LXMessage.PROPAGATED else ""
            self.settle(mid, "sent", note, method, hexh(lxm.hash))
        elif st in (LXMF.LXMessage.FAILED, LXMF.LXMessage.REJECTED, LXMF.LXMessage.CANCELLED):
            why = {LXMF.LXMessage.REJECTED: "They turned it down", LXMF.LXMessage.CANCELLED: "Cancelled"}
            self.settle(mid, "failed", why.get(st, "No answer from them"), method, hexh(lxm.hash))
        else:
            pct = int((lxm.progress or 0) * 100)
            self.note(mid, "Sending %d%%" % pct if pct else "")

    def note(self, mid, text):
        m = self.store.message(mid)
        if m and m["note"] != text:
            self.store.update(mid, note=text)
            with self.lock:
                self.revs["chats"] += 1

    def settle(self, mid, state, note, method="", lxm=""):
        self.store.update(mid, state=state, note=note, method=method, lxm=lxm)
        with self.lock:
            self.pending.pop(mid, None)
            self.revs["chats"] += 1

    # ---- What the app sees
    def links(self):
        s = self.settings
        found = {i.name: i for i in RNS.Transport.interfaces if getattr(i, "name", None)}
        out = []

        def one(key, name, wanted, extra=""):
            i = found.get(name)
            row = {"id": key, "name": name, "on": wanted, "online": False, "note": "", "rx": 0, "tx": 0}
            if wanted and i is not None:
                row.update(online=bool(i.online), rx=int(i.rxb), tx=int(i.txb))
                note = getattr(i, "status_note", "")
                if key == "auto":
                    n = len(getattr(i, "peers", {}) or {})
                    note = "%d nearby" % n if i.online else "No network"
                elif key == "hub":
                    note = "Connected" if i.online else "Connecting"
                elif key == "usb":
                    note = "On the air" if i.online else "Starting"
                elif key == "cap" and i.online:
                    note = "On the air"
                row["note"] = note
            elif wanted:
                row["note"] = extra or "Couldn't start: see Log"
            out.append(row)

        one("auto", IF_AUTO, s["auto"])
        one("hub", IF_HUB, s["hub_on"] and bool(s["hub"]), "Set the hub's address first" if not s["hub"] else "")
        one("cap", IF_CAP, s["cap"])
        one("usb", IF_USB, s["usb"], "No RNode plugged in" if s["usb"] and not self.usb_port else "")
        return out

    def status(self):
        with self.lock:
            revs = dict(self.revs)
        props = self.store.props()
        prop_name = next((p["name"] for p in props if p["hash"] == self.prop), "")
        return {"ok": True, "address": self.address, "name": self.settings["name"], "revs": revs,
                "links": self.links(), "settings": self.settings, "announced_at": self.announced_at,
                "prop": self.prop or "", "prop_name": prop_name, "sync": self.sync_state,
                "synced_at": self.synced_at, "pending": len(self.pending),
                "restarting": bool(self.restart_at), "version": RNS.__version__ if hasattr(RNS, "__version__") else ""}

    def peers(self):
        rows = []
        for p in self.store.peers():
            h = bytes.fromhex(p["hash"])
            hops = RNS.Transport.hops_to(h) if RNS.Transport.has_path(h) else p["hops"]
            if hops == RNS.Transport.PATHFINDER_M:
                hops = -1
            rows.append({"hash": p["hash"], "name": p["name"], "heard_at": p["heard_at"], "hops": hops,
                         "via": p["via"], "fav": bool(p["fav"])})
        return rows

    # ---- The socket
    def handle(self, req):
        op = req.get("op")
        peer = str(req.get("peer", "")).lower()
        if op in ("messages", "send", "read", "delete_chat", "fav", "forget", "rename", "path") and not HEX32.match(peer):
            return {"ok": False, "error": "That isn't an address"}
        if op == "status":
            return self.status()
        if op == "chats":
            return {"ok": True, "chats": self.store.chats()}
        if op == "peers":
            return {"ok": True, "peers": self.peers()}
        if op == "props":
            return {"ok": True, "props": self.store.props()}
        if op == "messages":
            return {"ok": True, "messages": self.store.messages(peer, int(req.get("limit", 200)))}
        if op == "send":
            text = str(req.get("text", ""))
            if not text.strip():
                return {"ok": False, "error": "Nothing to send"}
            if len(text.encode()) > 4000:
                return {"ok": False, "error": "Too long"}
            return {"ok": True, "id": self.send(peer, text)}
        if op == "retry":
            return {"ok": self.retry(str(req.get("id", "")))}
        if op == "read":
            self.store.mark_read(peer)
            self.bump("chats")
            return {"ok": True}
        if op == "read_all":
            self.store.mark_read()
            self.bump("chats")
            return {"ok": True}
        if op == "delete_chat":
            self.store.delete_chat(peer)
            self.bump("chats")
            return {"ok": True}
        if op == "fav":
            self.store.set_fav(peer, bool(req.get("on")))
            self.bump("peers")
            return {"ok": True}
        if op == "rename":
            self.store.set_name(peer, str(req.get("name", ""))[:32])
            self.bump("peers")
            self.bump("chats")
            return {"ok": True}
        if op == "forget":
            self.store.forget(peer)
            self.bump("peers")
            return {"ok": True}
        if op == "path":
            RNS.Transport.request_path(bytes.fromhex(peer))
            return {"ok": True}
        if op == "announce":
            self.announce()
            return {"ok": True}
        if op == "sync":
            return {"ok": self.sync(), "error": "No propagation node" if not self.prop else ""}
        if op == "log":
            with self.lock:
                return {"ok": True, "lines": list(self.log)}
        if op == "set":
            return self.set(str(req.get("key", "")), req.get("value"))
        return {"ok": False, "error": "Unknown op"}

    def bump(self, what):
        with self.lock:
            self.revs[what] += 1

    def set(self, key, value):
        v = valid(key, value)
        if v is None:
            return {"ok": False, "error": "Not a value for %s" % key}
        if self.settings[key] == v:
            return {"ok": True, "restart": False}
        self.settings[key] = v
        self.save_settings()
        self.bump("net")
        if key == "name":
            self.dest.display_name = v or None
            self.announce()
        if key == "prop":
            self.choose_prop()
        restart = key in RESTART_KEYS
        if restart:
            self.restart_soon("%s changed" % key)
        return {"ok": True, "restart": restart}


class AnnounceHandler:
    def __init__(self, daemon, aspect):
        self.daemon = daemon
        self.aspect_filter = aspect
        self.receive_path_responses = True

    def received_announce(self, destination_hash, announced_identity, app_data, *args, **kwargs):
        d = self.daemon
        h = hexh(destination_hash)
        if h == d.address:
            return
        hops = RNS.Transport.hops_to(destination_hash)
        if hops == RNS.Transport.PATHFINDER_M:
            hops = -1
        iface = RNS.Transport.next_hop_interface(destination_hash)
        # A TCP server's or AutoInterface's peers are interfaces they spawned:
        # name the link itself.
        iface = getattr(iface, "parent_interface", None) or iface
        via = getattr(iface, "name", "") or ""
        if self.aspect_filter == "lxmf.delivery":
            try:
                name = LXMF.display_name_from_app_data(app_data) or ""
            except Exception:
                name = ""
            d.store.heard(h, name.replace("\n", " ")[:40], hops, via)
            d.bump("peers")
            d.bump("chats")
        else:
            try:
                if not LXMF.pn_announce_data_is_valid(app_data):
                    return
                import RNS.vendor.umsgpack as msgpack
                data = msgpack.unpackb(app_data)
                if not data[2]:
                    return        # not taking messages
                meta = data[6] if len(data) > 6 and isinstance(data[6], dict) else {}
                name = meta.get(LXMF.PN_META_NAME, b"")
                name = name.decode("utf-8", "replace") if isinstance(name, bytes) else str(name or "")
            except Exception:
                return
            d.store.prop_heard(h, name[:40], hops)
            if d.settings["prop"] == "auto":
                d.choose_prop()
            d.bump("net")


class Handler(socketserver.StreamRequestHandler):
    def handle(self):
        while True:
            line = self.rfile.readline(1 << 16)
            if not line:
                return
            try:
                req = json.loads(line)
                if not isinstance(req, dict):
                    raise ValueError
                ans = self.server.daemon.handle(req)
            except ValueError:
                ans = {"ok": False, "error": "Not JSON"}
            except Exception as e:
                RNS.log("zeroos-rnsd: %s" % e, RNS.LOG_ERROR)
                ans = {"ok": False, "error": str(e)}
            self.wfile.write((json.dumps(ans, separators=(",", ":")) + "\n").encode())
            self.wfile.flush()


class Server(socketserver.ThreadingUnixStreamServer):
    daemon_threads = True


def main():
    d = Daemon()
    d.start()
    if os.path.exists(SOCKET):
        os.remove(SOCKET)
    os.makedirs(os.path.dirname(SOCKET), exist_ok=True)
    old = os.umask(0o077)
    server = Server(SOCKET, Handler)
    os.umask(old)
    server.daemon = d
    threading.Thread(target=server.serve_forever, daemon=True, name="socket").start()
    stop = threading.Event()
    code = [0]

    def on_signal(sig, frame):
        code[0] = RESTART if sig == signal.SIGUSR1 else 0
        stop.set()

    for s in (signal.SIGTERM, signal.SIGINT, signal.SIGUSR1):
        signal.signal(s, on_signal)
    RNS.log("zeroos-rnsd: ready, LXMF address " + d.address, RNS.LOG_NOTICE)
    while not stop.wait(1):
        pass
    try:
        os.remove(SOCKET)
    except OSError:
        pass
    try:
        RNS.Transport.detach_interfaces()
    except Exception:
        pass
    d.store.close()
    os._exit(code[0])


if __name__ == "__main__":
    main()
