# Reticulum (README.md): what zeroos-rnsd keeps, in one SQLite file in the
# person's home (~/.local/share/zeroos/reticulum/messages.db): the messages,
# everyone heard announcing, and the propagation nodes. One connection,
# behind a lock, shared by the daemon's threads.
import sqlite3
import threading
import time

SCHEMA = """
CREATE TABLE IF NOT EXISTS peers (
    hash TEXT PRIMARY KEY,      -- LXMF delivery address, 32 hex digits
    name TEXT NOT NULL DEFAULT '',
    heard_at REAL NOT NULL DEFAULT 0,
    hops INTEGER NOT NULL DEFAULT -1,
    via TEXT NOT NULL DEFAULT '',
    fav INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS props (
    hash TEXT PRIMARY KEY,      -- an LXMF propagation node
    name TEXT NOT NULL DEFAULT '',
    heard_at REAL NOT NULL DEFAULT 0,
    hops INTEGER NOT NULL DEFAULT -1
);
CREATE TABLE IF NOT EXISTS messages (
    id TEXT PRIMARY KEY,
    peer TEXT NOT NULL,
    out INTEGER NOT NULL,
    text TEXT NOT NULL,
    title TEXT NOT NULL DEFAULT '',
    at REAL NOT NULL,
    state TEXT NOT NULL,        -- sending, sent, delivered, failed, received
    note TEXT NOT NULL DEFAULT '',
    method TEXT NOT NULL DEFAULT '',
    rssi REAL,
    snr REAL,
    unread INTEGER NOT NULL DEFAULT 0,
    lxm TEXT NOT NULL DEFAULT '',  -- the LXMF message hash, to drop repeats
    extra TEXT NOT NULL DEFAULT '',     -- what came besides the text, in words
    verified INTEGER NOT NULL DEFAULT 1 -- 0: the sender's key wasn't known, so unchecked
);
CREATE INDEX IF NOT EXISTS messages_peer ON messages (peer, at);
CREATE INDEX IF NOT EXISTS messages_lxm ON messages (lxm);
"""

MAX_PEERS = 500


class Store:
    def __init__(self, path):
        self.lock = threading.RLock()
        self.db = sqlite3.connect(path, check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        self.db.executescript(SCHEMA)
        # Columns added since the first version (app 1.0.2).
        have = {r["name"] for r in self.db.execute("PRAGMA table_info(messages)")}
        for col, decl in (("extra", "TEXT NOT NULL DEFAULT ''"), ("verified", "INTEGER NOT NULL DEFAULT 1")):
            if col not in have:
                self.db.execute("ALTER TABLE messages ADD COLUMN %s %s" % (col, decl))
        self.db.commit()

    def close(self):
        with self.lock:
            self.db.close()

    # ---- Peers
    def heard(self, h, name, hops, via, now=None):
        now = now or time.time()
        with self.lock:
            row = self.db.execute("SELECT name FROM peers WHERE hash = ?", (h,)).fetchone()
            if row is None:
                self.db.execute("INSERT INTO peers (hash, name, heard_at, hops, via) VALUES (?, ?, ?, ?, ?)",
                                (h, name or "", now, hops, via))
                # Keep the list bounded: the oldest heard go, favourites and
                # anyone written to stay.
                self.db.execute("""DELETE FROM peers WHERE hash IN (
                    SELECT hash FROM peers WHERE fav = 0 AND hash NOT IN (SELECT DISTINCT peer FROM messages)
                    ORDER BY heard_at DESC LIMIT -1 OFFSET ?)""", (MAX_PEERS,))
            else:
                self.db.execute("UPDATE peers SET name = ?, heard_at = ?, hops = ?, via = ? WHERE hash = ?",
                                (name or row["name"], now, hops, via, h))
            self.db.commit()

    def peer(self, h):
        with self.lock:
            r = self.db.execute("SELECT * FROM peers WHERE hash = ?", (h,)).fetchone()
            return dict(r) if r else None

    def peers(self):
        with self.lock:
            return [dict(r) for r in self.db.execute("SELECT * FROM peers ORDER BY fav DESC, heard_at DESC")]

    def name_of(self, h):
        with self.lock:
            r = self.db.execute("SELECT name FROM peers WHERE hash = ?", (h,)).fetchone()
            return r["name"] if r and r["name"] else ""

    def set_fav(self, h, on):
        with self.lock:
            if not self.db.execute("SELECT 1 FROM peers WHERE hash = ?", (h,)).fetchone():
                self.db.execute("INSERT INTO peers (hash) VALUES (?)", (h,))
            self.db.execute("UPDATE peers SET fav = ? WHERE hash = ?", (1 if on else 0, h))
            self.db.commit()

    def set_name(self, h, name):
        with self.lock:
            if not self.db.execute("SELECT 1 FROM peers WHERE hash = ?", (h,)).fetchone():
                self.db.execute("INSERT INTO peers (hash) VALUES (?)", (h,))
            self.db.execute("UPDATE peers SET name = ? WHERE hash = ?", (name, h))
            self.db.commit()

    def forget(self, h):
        with self.lock:
            self.db.execute("DELETE FROM peers WHERE hash = ?", (h,))
            self.db.commit()

    # ---- Propagation nodes
    def prop_heard(self, h, name, hops, now=None):
        with self.lock:
            self.db.execute("""INSERT INTO props (hash, name, heard_at, hops) VALUES (?, ?, ?, ?)
                ON CONFLICT(hash) DO UPDATE SET name = excluded.name, heard_at = excluded.heard_at,
                hops = excluded.hops""", (h, name or "", now or time.time(), hops))
            self.db.commit()

    def props(self):
        with self.lock:
            # Nearest first; an unknown distance (-1) counts as farthest.
            return [dict(r) for r in self.db.execute(
                "SELECT * FROM props ORDER BY hops < 0, hops ASC, heard_at DESC")]

    # ---- Messages
    def add(self, m):
        keys = ["id", "peer", "out", "text", "title", "at", "state", "note", "method", "rssi", "snr", "unread", "lxm",
                "extra", "verified"]
        default = {"title": "", "note": "", "method": "", "lxm": "", "extra": "", "rssi": None, "snr": None, "verified": 1}
        with self.lock:
            self.db.execute("INSERT INTO messages (%s) VALUES (%s)" % (", ".join(keys), ", ".join("?" * len(keys))),
                            [m.get(k, default.get(k, 0)) for k in keys])
            self.db.commit()

    def have_lxm(self, lxm):
        with self.lock:
            return self.db.execute("SELECT 1 FROM messages WHERE lxm = ?", (lxm,)).fetchone() is not None

    def text_of_lxm(self, lxm):
        """The text of the message with this LXMF hash, ours or theirs ("" if
        it isn't here)."""
        with self.lock:
            r = self.db.execute("SELECT text, extra FROM messages WHERE lxm = ?", (lxm,)).fetchone()
            return (r["text"] or r["extra"]) if r else ""

    def update(self, mid, **fields):
        if not fields:
            return
        with self.lock:
            self.db.execute("UPDATE messages SET %s WHERE id = ?" % ", ".join("%s = ?" % k for k in fields),
                            list(fields.values()) + [mid])
            self.db.commit()

    def message(self, mid):
        with self.lock:
            r = self.db.execute("SELECT * FROM messages WHERE id = ?", (mid,)).fetchone()
            return dict(r) if r else None

    def messages(self, peer, limit=200):
        with self.lock:
            rows = self.db.execute("SELECT * FROM messages WHERE peer = ? ORDER BY at DESC LIMIT ?", (peer, limit))
            return [dict(r) for r in rows][::-1]

    def chats(self):
        with self.lock:
            rows = self.db.execute("""
                SELECT m.peer AS peer, CASE WHEN m.text = '' THEN m.extra ELSE m.text END AS text, m.at AS at, m.out AS out, m.state AS state,
                       (SELECT COUNT(*) FROM messages u WHERE u.peer = m.peer AND u.unread = 1) AS unread,
                       COALESCE(p.name, '') AS name
                FROM messages m LEFT JOIN peers p ON p.hash = m.peer
                WHERE m.at = (SELECT MAX(at) FROM messages x WHERE x.peer = m.peer)
                GROUP BY m.peer ORDER BY m.at DESC""")
            return [dict(r) for r in rows]

    def mark_read(self, peer=None):
        with self.lock:
            if peer:
                self.db.execute("UPDATE messages SET unread = 0 WHERE peer = ?", (peer,))
            else:
                self.db.execute("UPDATE messages SET unread = 0")
            self.db.commit()

    def delete_chat(self, peer):
        with self.lock:
            self.db.execute("DELETE FROM messages WHERE peer = ?", (peer,))
            self.db.commit()

    def unsettled(self):
        """Messages of ours still on their way when the daemon last stopped."""
        with self.lock:
            return [dict(r) for r in self.db.execute("SELECT * FROM messages WHERE out = 1 AND state = 'sending'")]
