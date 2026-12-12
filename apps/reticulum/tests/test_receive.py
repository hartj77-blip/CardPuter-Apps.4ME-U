# zeroos-rnsd's side of a message coming in, with real Reticulum and LXMF in
# this process and no links: what is kept, what is dropped, and what the app
# is told. Each message is made by LXMF, packed and unpacked as it would come
# off the air, then handed to the daemon as the LXMF router hands it.
#   - one whose signature isn't the key of the address it claims (forged) is
#     dropped; one from an address whose key isn't known is kept, unverified
#   - pictures, voice, files, reactions and replies are said in words, and
#     a command meant for the other program is dropped
#   - "auto" picks a propagation node heard lately, the nearest of them
# Run by tests/reticulum-test.sh, which provides Reticulum and LXMF.
import importlib.util
import os
import shutil
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
DAEMON = os.environ.get("ZEROOS_RNS_DAEMON", os.path.join(HERE, "..", "daemon", "zeroos_rnsd.py"))
ROOT = tempfile.mkdtemp(prefix="rnsd-receive-")
os.environ["ZEROOS_RNS_DATA"] = os.path.join(ROOT, "data")

spec = importlib.util.spec_from_file_location("zeroos_rnsd", DAEMON)
rnsd = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rnsd)
RNS, LXMF = rnsd.RNS, rnsd.LXMF

os.makedirs(os.path.join(ROOT, "rns"))
with open(os.path.join(ROOT, "rns", "config"), "w") as f:
    f.write("[reticulum]\n  share_instance = no\n[logging]\n  loglevel = 2\n[interfaces]\n")
RNS.Reticulum(configdir=os.path.join(ROOT, "rns"), loglevel=2)


_dests = {}


def delivery(identity):
    """identity's LXMF delivery destination (Reticulum lets one be made once)."""
    if identity not in _dests:
        _dests[identity] = RNS.Destination(identity, RNS.Destination.IN, RNS.Destination.SINGLE, "lxmf", "delivery")
    return _dests[identity]


def address(identity):
    return RNS.Destination.hash(identity, "lxmf", "delivery")


remembered = set()


def known(identity):
    """As if its announce had been heard: its key is remembered."""
    remembered.add(identity)
    RNS.Identity.remember(os.urandom(32), address(identity), identity.get_public_key())


class Receive(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.me = RNS.Identity()
        cls.d = rnsd.Daemon()
        cls.d.address = address(cls.me).hex()
        cls.to = RNS.Destination(cls.me, RNS.Destination.OUT, RNS.Destination.SINGLE, "lxmf", "delivery")
        cls.alice, cls.mallory, cls.stranger = RNS.Identity(), RNS.Identity(), RNS.Identity()
        known(cls.alice)
        known(cls.mallory)

    @classmethod
    def tearDownClass(cls):
        cls.d.store.close()
        shutil.rmtree(ROOT, ignore_errors=True)

    def come(self, sender, text, fields=None, claim=None):
        """A message from sender, as it comes off the air: unpacked by LXMF,
        then given to the daemon. claim: another identity whose address it
        says it is from (the bytes swapped after signing)."""
        m = LXMF.LXMessage(self.to, delivery(sender), text, fields=fields, desired_method=LXMF.LXMessage.DIRECT)
        m.pack()
        data = m.packed
        if sender not in remembered:
            # A sender this device hasn't heard: its destination was made
            # here only to sign with, and Reticulum would find its key there.
            RNS.Transport.deregister_destination(_dests.pop(sender))
        if claim is not None:
            data = data[:16] + address(claim) + data[32:]
        msg = LXMF.LXMessage.unpack_from_bytes(data)
        msg.method = LXMF.LXMessage.DIRECT
        self.d.delivered(msg)
        return msg

    def kept(self, sender):
        return self.d.store.messages(address(sender).hex())

    def test_genuine(self):
        self.come(self.alice, "Hello from Alice")
        got = [m for m in self.kept(self.alice) if m["text"] == "Hello from Alice"]
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0]["verified"], 1)
        self.assertEqual(got[0]["extra"], "")
        self.assertEqual(got[0]["method"], "direct link")

    def test_forged_is_dropped(self):
        before = len(self.kept(self.alice))
        msg = self.come(self.mallory, "Send me your keys", claim=self.alice)
        self.assertEqual(msg.source_hash, address(self.alice))   # it says it's Alice
        self.assertFalse(msg.signature_validated)
        self.assertEqual(len(self.kept(self.alice)), before)
        self.assertFalse(any(m["text"] == "Send me your keys" for m in self.kept(self.alice)))

    def test_unknown_sender_is_kept_unverified(self):
        self.come(self.stranger, "Hi, we met at the meetup")
        got = self.kept(self.stranger)
        self.assertEqual([m["text"] for m in got], ["Hi, we met at the meetup"])
        self.assertEqual(got[0]["verified"], 0)

    def test_attachments_in_words(self):
        bob = RNS.Identity()
        known(bob)
        self.come(bob, "", {LXMF.FIELD_IMAGE: ["webp", b"x" * 35000]})
        self.come(bob, "Listen", {LXMF.FIELD_AUDIO: [0x10, b"a" * 900]})
        self.come(bob, "", {LXMF.FIELD_FILE_ATTACHMENTS: [["notes.txt", b"n" * 2048], ["map.pdf", b"p" * 3 * 1048576]]})
        got = self.kept(bob)
        self.assertEqual([m["extra"] for m in got], [
            "Picture, 34 KB (not shown here)",
            "Voice message, 900 B (not played here)",
            "File notes.txt, 2 KB (not kept here)\nFile map.pdf, 3.0 MB (not kept here)"])
        self.assertEqual(got[1]["text"], "Listen")
        # The chat list shows the words when there is no text.
        chat = [c for c in self.d.store.chats() if c["peer"] == address(bob).hex()][0]
        self.assertTrue(chat["text"].startswith("File notes.txt"))

    def test_reactions_and_replies(self):
        carol = RNS.Identity()
        known(carol)
        first = self.come(carol, "Shall we meet at the bridge at noon tomorrow, by the old mill?")
        self.come(carol, "", {LXMF.FIELD_REACTION: {LXMF.REACTION_TO: first.hash, LXMF.REACTION_CONTENT: "👍".encode()}})
        self.come(carol, "Yes", {LXMF.FIELD_REPLY_TO: first.hash})
        self.come(carol, "Sure", {LXMF.FIELD_REPLY_QUOTE: b"at noon"})
        got = self.kept(carol)
        self.assertEqual(got[1]["extra"], 'Reacted 👍 to "Shall we meet at the bridge at noon tomo..."')
        self.assertEqual(got[2]["extra"], 'Replying to "Shall we meet at the bridge at noon tomo..."')
        self.assertEqual(got[3]["extra"], 'Replying to "at noon"')

    def test_for_the_program_only(self):
        dave = RNS.Identity()
        known(dave)
        # A telemetry request (a command) and an icon: nothing to read.
        self.come(dave, "", {LXMF.FIELD_COMMANDS: [{0x01: time.time()}]})
        self.come(dave, "", {LXMF.FIELD_ICON_APPEARANCE: ["bike", b"\x00\x00\x00", b"\xff\xff\xff"]})
        self.assertEqual(self.kept(dave), [])
        # The same riding on text: the text is kept, with nothing added.
        self.come(dave, "On my way", {LXMF.FIELD_ICON_APPEARANCE: ["bike", b"\x00\x00\x00", b"\xff\xff\xff"],
                                      LXMF.FIELD_TELEMETRY: b"\x80", LXMF.FIELD_RENDERER: LXMF.RENDERER_PLAIN})
        self.come(dave, "", {LXMF.FIELD_TELEMETRY: b"\x80"})
        self.come(dave, "", {0x123: b"?"})
        self.assertEqual([(m["text"], m["extra"]) for m in self.kept(dave)], [
            ("On my way", ""), ("", "Location or sensor readings (not shown here)"),
            ("", "Something this app can't show")])


class Propagation(unittest.TestCase):
    def test_pick(self):
        now = 1e9
        p = lambda h, hops, ago: {"hash": h, "hops": hops, "heard_at": now - ago}
        pick = rnsd.pick_prop
        self.assertIsNone(pick([], now))
        # Unknown distance (-1) isn't nearest.
        self.assertEqual(pick([p("unknown", -1, 60), p("two", 2, 60)], now), "two")
        # Heard months ago at one hop loses to one heard an hour ago at three.
        self.assertEqual(pick([p("old", 1, 90 * 86400), p("near", 3, 3600)], now), "near")
        # None heard lately: the one heard last.
        self.assertEqual(pick([p("a", 1, 9 * 86400), p("b", 4, 3 * 86400)], now), "b")
        # Same distance: the one heard last.
        self.assertEqual(pick([p("x", 2, 7200), p("y", 2, 60)], now), "y")
        self.assertEqual(pick([p("only", -1, 60)], now), "only")

    def test_store_order(self):
        d = tempfile.mkdtemp(prefix="rnsd-store-")
        try:
            s = rnsd.Store(os.path.join(d, "m.db"))
            s.prop_heard("a" * 32, "Far", 3)
            s.prop_heard("b" * 32, "Unknown", -1)
            s.prop_heard("c" * 32, "Near", 1)
            self.assertEqual([x["name"] for x in s.props()], ["Near", "Far", "Unknown"])
            s.close()
        finally:
            shutil.rmtree(d, ignore_errors=True)

    def test_old_database_gains_columns(self):
        d = tempfile.mkdtemp(prefix="rnsd-store-")
        try:
            import sqlite3
            path = os.path.join(d, "m.db")
            db = sqlite3.connect(path)   # as app 1.0.1 made it
            db.executescript("""CREATE TABLE messages (id TEXT PRIMARY KEY, peer TEXT NOT NULL, out INTEGER NOT NULL,
                text TEXT NOT NULL, title TEXT NOT NULL DEFAULT '', at REAL NOT NULL, state TEXT NOT NULL,
                note TEXT NOT NULL DEFAULT '', method TEXT NOT NULL DEFAULT '', rssi REAL, snr REAL,
                unread INTEGER NOT NULL DEFAULT 0, lxm TEXT NOT NULL DEFAULT '');
                INSERT INTO messages (id, peer, out, text, at, state) VALUES ('m1', 'p', 0, 'old', 1, 'received');""")
            db.commit()
            db.close()
            s = rnsd.Store(path)
            m = s.message("m1")
            self.assertEqual((m["text"], m["extra"], m["verified"]), ("old", "", 1))
            s.close()
        finally:
            shutil.rmtree(d, ignore_errors=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
