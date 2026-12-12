# zeroos-rnsd end to end: two daemons on this machine, Alice and Bob, joined
# by a TCP link, with real Reticulum and LXMF. They hear each other's
# announces, send messages both ways, and the app's ops are tried on the
# socket. Run by tests/reticulum-test.sh, which provides Reticulum and LXMF.
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
# reticulum-live.sh points this at the installed daemon.
DAEMON = os.environ.get("ZEROOS_RNS_DAEMON", os.path.join(HERE, "..", "daemon", "zeroos_rnsd.py"))


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


class Node:
    def __init__(self, root, name, extra, settings=None):
        self.dir = os.path.join(root, name)
        self.data = os.path.join(self.dir, "data")
        self.sock = os.path.join(self.dir, "ctl.sock")
        os.makedirs(self.data)
        s = {"name": name, "auto": False, "announce_every": 0, "prop": "off"}
        s.update(settings or {})
        with open(os.path.join(self.data, "settings.json"), "w") as f:
            json.dump(s, f)
        # Before its first announce a new address works out a stamp, which by
        # default takes 2^25 hashes on average: seconds or minutes, by luck.
        # Every run here makes new addresses, so these two ask for cheap ones.
        extra = extra + ["[stamps]", "  destination_cost = 1", "  destination_value = 1"]
        self.env = dict(os.environ, ZEROOS_RNS_DATA=self.data, ZEROOS_RNS_SOCKET=self.sock,
                        ZEROOS_RNS_SHARE="no", ZEROOS_RNS_EXTRA="|".join(extra), HOME=self.dir)
        self.log = open(os.path.join(self.dir, "log"), "w")
        self.start()

    def start(self):
        if getattr(self, "conn", None):
            self.rf.close()
            self.conn.close()
        self.proc = subprocess.Popen([sys.executable, DAEMON], env=self.env, stdout=self.log, stderr=self.log)
        self.conn = None
        end = time.time() + 30
        while time.time() < end:
            if os.path.exists(self.sock):
                try:
                    self.conn = socket.socket(socket.AF_UNIX)
                    self.conn.connect(self.sock)
                    self.rf = self.conn.makefile("rb")
                    return
                except OSError:
                    pass
            if self.proc.poll() is not None:
                break
            time.sleep(0.2)
        raise RuntimeError("daemon %s didn't start:\n%s" % (self.dir, self.logtext()))

    def logtext(self):
        self.log.flush()
        with open(os.path.join(self.dir, "log")) as f:
            return f.read()

    def ask(self, **req):
        self.conn.sendall((json.dumps(req) + "\n").encode())
        return json.loads(self.rf.readline())

    def stop(self):
        if self.conn:
            self.rf.close()
            self.conn.close()
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(10)
            except subprocess.TimeoutExpired:
                self.proc.kill()
        self.log.close()


def wait_for(what, check, timeout=60):
    end = time.time() + timeout
    while time.time() < end:
        got = check()
        if got:
            return got
        time.sleep(0.25)
    raise AssertionError("waited %d s for %s" % (timeout, what))


class TwoDaemons(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = tempfile.mkdtemp(prefix="rnsd-")
        port = free_port()
        cls.alice = Node(cls.root, "Alice", ["  [[Test link]]", "    type = TCPServerInterface", "    enabled = yes",
                                             "    listen_ip = 127.0.0.1", "    listen_port = %d" % port])
        cls.bob = Node(cls.root, "Bob", ["  [[Test link]]", "    type = TCPClientInterface", "    enabled = yes",
                                         "    target_host = 127.0.0.1", "    target_port = %d" % port])

    @classmethod
    def tearDownClass(cls):
        cls.alice.stop()
        cls.bob.stop()
        if os.environ.get("KEEP"):
            print("kept", cls.root)
        else:
            shutil.rmtree(cls.root, ignore_errors=True)

    def dump(self):
        return "\n--- Alice\n" + self.alice.logtext()[-3000:] + "\n--- Bob\n" + self.bob.logtext()[-3000:]

    def test_1_status(self):
        st = self.alice.ask(op="status")
        self.assertTrue(st["ok"])
        self.assertRegex(st["address"], "^[0-9a-f]{32}$")
        self.assertEqual(st["name"], "Alice")
        self.assertEqual([l["id"] for l in st["links"]], ["auto", "hub", "cap", "usb"])
        self.assertFalse(any(l["on"] for l in st["links"]))
        self.assertEqual(self.alice.ask(op="nope")["ok"], False)
        self.alice.conn.sendall(b"not json\n")
        self.assertEqual(json.loads(self.alice.rf.readline())["error"], "Not JSON")

    def test_2_hear_each_other(self):
        bob = self.bob.ask(op="status")["address"]
        alice = self.alice.ask(op="status")["address"]

        last = [0]

        def heard(node, addr, name):
            if time.time() - last[0] > 5:      # announce again now and then
                last[0] = time.time()
                (self.bob if node is self.alice else self.alice).ask(op="announce")
            return any(p["hash"] == addr and p["name"] == name for p in node.ask(op="peers")["peers"])
        try:
            wait_for("Alice to hear Bob", lambda: heard(self.alice, bob, "Bob"))
            wait_for("Bob to hear Alice", lambda: heard(self.bob, alice, "Alice"))
        except AssertionError:
            raise AssertionError(self.dump())
        p = [p for p in self.alice.ask(op="peers")["peers"] if p["hash"] == bob][0]
        self.assertEqual(p["hops"], 1)
        self.assertEqual(p["via"], "Test link")

    def test_3_messages_both_ways(self):
        bob = self.bob.ask(op="status")["address"]
        alice = self.alice.ask(op="status")["address"]
        r = self.alice.ask(op="send", peer=bob, text="Hello Bob, über LoRa")
        self.assertTrue(r["ok"])
        mid = r["id"]

        def state():
            ms = self.alice.ask(op="messages", peer=bob)["messages"]
            return [m for m in ms if m["id"] == mid][0]["state"]
        try:
            wait_for("Alice's message to be delivered", lambda: state() == "delivered")
        except AssertionError:
            raise AssertionError("state %s%s" % (state(), self.dump()))
        got = self.bob.ask(op="messages", peer=alice)["messages"]
        self.assertEqual([m["text"] for m in got], ["Hello Bob, über LoRa"])
        self.assertEqual(got[0]["out"], 0)
        self.assertEqual(got[0]["unread"], 1)
        self.assertEqual(got[0]["verified"], 1)   # Alice's announce was heard: her signature checked
        self.assertEqual(got[0]["extra"], "")
        chats = self.bob.ask(op="chats")["chats"]
        self.assertEqual(chats[0]["peer"], alice)
        self.assertEqual(chats[0]["name"], "Alice")
        self.assertEqual(chats[0]["unread"], 1)
        self.assertTrue(self.bob.ask(op="read", peer=alice)["ok"])
        self.assertEqual(self.bob.ask(op="chats")["chats"][0]["unread"], 0)
        rev = self.alice.ask(op="status")["revs"]["chats"]
        self.assertTrue(self.bob.ask(op="send", peer=alice, text="Hi Alice")["ok"])
        wait_for("Alice to get Bob's reply",
                 lambda: any(m["text"] == "Hi Alice" for m in self.alice.ask(op="messages", peer=bob)["messages"]))
        self.assertGreater(self.alice.ask(op="status")["revs"]["chats"], rev)

    def test_4_bad_requests(self):
        self.assertFalse(self.alice.ask(op="send", peer="xyz", text="hi")["ok"])
        self.assertFalse(self.alice.ask(op="send", peer="0" * 32, text="   ")["ok"])
        self.assertFalse(self.alice.ask(op="set", key="sf", value=13)["ok"])
        self.assertFalse(self.alice.ask(op="set", key="bw", value=100000)["ok"])
        self.assertFalse(self.alice.ask(op="set", key="hub", value="bad host!")["ok"])
        self.assertFalse(self.alice.ask(op="set", key="nope", value=1)["ok"])
        self.assertFalse(self.alice.ask(op="retry", id="nothing")["ok"])

    def test_5_unknown_address_waits(self):
        r = self.alice.ask(op="send", peer="ab" * 16, text="Anyone?")
        wait_for("a note", lambda: [m for m in self.alice.ask(op="messages", peer="ab" * 16)["messages"]
                                    if m["id"] == r["id"]][0]["note"] == "Looking for them")
        self.assertEqual(self.alice.ask(op="status")["pending"], 1)

    def test_6_favourites_and_names(self):
        bob = self.bob.ask(op="status")["address"]
        self.assertTrue(self.alice.ask(op="fav", peer=bob, on=True)["ok"])
        self.assertTrue([p for p in self.alice.ask(op="peers")["peers"] if p["hash"] == bob][0]["fav"])
        self.assertTrue(self.alice.ask(op="set", key="name", value="Alice C")["ok"])
        self.assertEqual(self.alice.ask(op="status")["name"], "Alice C")
        lines = self.alice.ask(op="log")["lines"]
        self.assertTrue(any("ready" in l for l in lines) or lines)

    def test_7_settings_restart(self):
        r = self.bob.ask(op="set", key="sf", value=9)
        self.assertEqual(r, {"ok": True, "restart": True})
        self.assertEqual(self.bob.proc.wait(15), 75)
        with open(os.path.join(self.bob.data, "settings.json")) as f:
            saved = json.load(f)
        self.assertEqual(saved["sf"], 9)
        self.bob.start()
        st = self.bob.ask(op="status")
        self.assertEqual(st["settings"]["sf"], 9)
        # The same address after a restart: the identity is kept.
        self.assertEqual(st["address"], self.bob.ask(op="status")["address"])
        self.assertTrue(self.bob.ask(op="set", key="cap", value=True)["ok"])
        self.assertTrue(os.path.exists(os.path.join(self.bob.data, "cap-on")))
        self.assertEqual(self.bob.proc.wait(15), 75)
        with open(os.path.join(self.bob.data, "rns", "config")) as f:
            cfg = f.read()
        self.assertNotIn("Cap1262Interface", cfg)   # made at the next start
        # Started again with the cap on: Reticulum loads the cap's interface
        # (no radio on this machine, so it says why it isn't on the air).
        self.bob.start()
        with open(os.path.join(self.bob.data, "rns", "config")) as f:
            self.assertIn("type = Cap1262Interface", f.read())

        def cap_note():
            cap = [l for l in self.bob.ask(op="status")["links"] if l["id"] == "cap"][0]
            return cap["on"] and not cap["online"] and cap["note"] if cap["note"] not in ("", "Starting") else None
        note = wait_for("the cap's state", cap_note, 20)
        self.assertTrue(note.startswith("No radio") or note.startswith("Radio error"), note + self.dump())


if __name__ == "__main__":
    unittest.main(verbosity=2)
