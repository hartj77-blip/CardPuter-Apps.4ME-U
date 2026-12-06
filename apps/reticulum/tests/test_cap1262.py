# The Cap LoRa-1262 driver (daemon/cap1262.py) without a radio: RNode's
# framing, the LoRa numbers RNode uses, the SX1262 commands, and two
# Cap1262Interfaces passing packets over a simulated chip pair that share a
# pretend airwave. Needs nothing but Python.
import random
import struct
import threading
import time
import types
import unittest
import os

HERE = os.path.dirname(os.path.abspath(__file__))


# ---- Stand-ins for what Reticulum hands an external interface -------------

class FakeInterface:
    def __init__(self):
        self.rxb = self.txb = 0
        self.online = False

    @staticmethod
    def get_config_obj(c):
        return c


def load():
    rns = types.SimpleNamespace(LOG_NOTICE=3, LOG_ERROR=1, LOG_DEBUG=6, logged=[])
    rns.log = lambda msg, level=3: rns.logged.append(msg)
    g = {"Interface": FakeInterface, "RNS": rns, "__name__": "Cap1262Interface"}
    with open(os.environ.get("ZEROOS_RNS_CAP1262", os.path.join(HERE, "..", "daemon", "cap1262.py"))) as f:
        exec(f.read(), g)
    return types.SimpleNamespace(**g)


cap = load()


# ---- A simulated SX1262 ----------------------------------------------------

class Air:
    """Every chip on it hears what any other sends, if their settings match."""

    def __init__(self):
        self.chips = []

    def send(self, sender, frame):
        for c in self.chips:
            if c is not sender and c.listening() and c.tuned() == sender.tuned():
                c.hear(frame)


class FakeChip:
    def __init__(self, air=None):
        self.regs = {0x0736: 0x00, 0x0889: 0x00, 0x08D8: 0x00}
        self.buf = bytearray(256)
        self.irq = 0
        self.mode = "sleep"
        self.freq = self.mod = self.pkt = None
        self.tcxo = self.rfswitch = None
        self.ops = []
        self.rx = (0, 0)
        self.air = air
        self.sent = []
        self.answer = True
        self.inbox = []
        if air:
            air.chips.append(self)

    def tuned(self):
        return (self.freq, tuple(self.mod[:3]) if self.mod else None,
                self.regs.get(0x0740), self.regs.get(0x0741), self.pkt[2] if self.pkt else None)

    def listening(self):
        return self.mode == "rx"

    def hear(self, frame):
        # On real air frames are hundreds of ms apart; here they can come
        # faster than the reader, so they wait their turn.
        if self.irq & cap.IRQ_RX_DONE:
            self.inbox.append(frame)
            return
        self.buf[0:len(frame)] = frame
        self.rx = (len(frame), 0)
        self.irq |= cap.IRQ_RX_DONE | cap.IRQ_HEADER_VALID | cap.IRQ_PREAMBLE

    # The SPI bus
    def xfer2(self, b):
        op = b[0]
        self.ops.append(op)
        out = [0] * len(b)
        if op == cap.OP_WRITE_REG and self.answer:
            a = (b[1] << 8) | b[2]
            for i, v in enumerate(b[3:]):
                self.regs[a + i] = v
        elif op == cap.OP_READ_REG:
            out[4] = self.regs.get((b[1] << 8) | b[2], 0) if self.answer else 0
        elif op == cap.OP_WRITE_BUF:
            self.buf[b[1]:b[1] + len(b) - 2] = bytes(b[2:])
        elif op == cap.OP_READ_BUF:
            n = len(b) - 3
            out[3:] = list(self.buf[b[1]:b[1] + n])
        elif op == cap.OP_GET_IRQ:
            out[2], out[3] = self.irq >> 8, self.irq & 0xFF
        elif op == cap.OP_CLEAR_IRQ:
            self.irq &= ~((b[1] << 8) | b[2])
            if self.inbox and not self.irq & cap.IRQ_RX_DONE and self.mode == "rx":
                self.hear(self.inbox.pop(0))
        elif op == cap.OP_GET_RX_BUF:
            out[2], out[3] = self.rx
        elif op == cap.OP_GET_PKT_STATUS:
            out[2], out[3] = 180, struct.pack("b", -22)[0]   # -90 dBm, -5.5 dB
        elif op == cap.OP_SET_RF_FREQ:
            self.freq = struct.unpack(">I", bytes(b[1:5]))[0]
        elif op == cap.OP_SET_MOD_PARAMS:
            self.mod = b[1:5]
        elif op == cap.OP_SET_PKT_PARAMS:
            self.pkt = b[1:7]
        elif op == cap.OP_SET_DIO3_TCXO:
            self.tcxo = b[1:5]
        elif op == cap.OP_SET_DIO2_RF_SWITCH:
            self.rfswitch = b[1]
        elif op == cap.OP_SET_TX_PARAMS:
            self.txp = b[1:3]
        elif op == cap.OP_SET_RX:
            self.mode = "rx"
        elif op == cap.OP_SET_STANDBY:
            self.mode = "standby"
        elif op == cap.OP_SET_TX:
            n = self.pkt[3]
            frame = bytes(self.buf[0:n])
            self.sent.append(frame)
            self.mode = "standby"
            self.irq |= cap.IRQ_TX_DONE
            if self.air:
                self.air.send(self, frame)
        return out


class Pins:
    def __init__(self):
        self.levels = []

    def reset(self, level):
        self.levels.append(level)

    def busy(self):
        return False

    def close(self):
        pass


EU = dict(frequency=867200000, bw=125000, sf=8, cr=5, txp=14)


def radio(air=None):
    chip = FakeChip(air)
    r = cap.SX1262(chip, Pins(), sleep=lambda s: None)
    return chip, r


class Framing(unittest.TestCase):
    def test_small_packet_is_one_frame(self):
        frames = cap.split_packet(b"x" * 254, random.Random(1))
        self.assertEqual(len(frames), 1)
        self.assertEqual(len(frames[0]), 255)
        self.assertEqual(frames[0][0] & 0x0F, 0)

    def test_big_packet_is_two_frames_with_one_header(self):
        data = bytes(range(256)) + bytes(244)
        frames = cap.split_packet(data, random.Random(2))
        self.assertEqual([len(f) for f in frames], [255, 247])
        self.assertEqual(frames[0][0], frames[1][0])
        self.assertTrue(frames[0][0] & cap.FLAG_SPLIT)
        self.assertEqual(frames[0][1:] + frames[1][1:], data)

    def test_mtu(self):
        self.assertEqual(len(b"".join(f[1:] for f in cap.split_packet(b"y" * 508))), 508)
        with self.assertRaises(ValueError):
            cap.split_packet(b"z" * 509)

    def test_reassembly_follows_rnode(self):
        r = cap.Reassembler()
        a = cap.split_packet(b"A" * 300, random.Random(3))
        b = [bytes([0x51]) + b"B" * 254, bytes([0x51]) + b"b" * 10]
        self.assertEqual(r.feed(bytes([0x20]) + b"whole"), b"whole")
        self.assertIsNone(r.feed(a[0]))
        self.assertEqual(r.feed(a[1]), b"A" * 300)
        # A first half, then a whole packet: the half is dropped.
        self.assertIsNone(r.feed(a[0]))
        self.assertEqual(r.feed(bytes([0x30]) + b"next"), b"next")
        self.assertIsNone(r.feed(a[1]))       # a lone second half starts a new one
        # A first half, then a different split: it starts again.
        r = cap.Reassembler()
        self.assertIsNone(r.feed(a[0]))
        self.assertIsNone(r.feed(b[0]))
        self.assertEqual(r.feed(b[1]), b"B" * 254 + b"b" * 10)
        self.assertIsNone(r.feed(b"\x00"))    # header only


class Numbers(unittest.TestCase):
    def test_rnode_numbers(self):
        self.assertEqual(cap.bitrate(125000, 8, 5), 3125)
        self.assertEqual(cap.bitrate(250000, 7, 5), 10937)
        self.assertEqual(cap.preamble_symbols(125000, 8, 5), 18)
        self.assertEqual(cap.preamble_symbols(7800, 7, 5), 18)
        self.assertTrue(cap.low_data_rate(125000, 12))
        self.assertFalse(cap.low_data_rate(125000, 10))
        self.assertEqual(cap.bw_code(125000), 0x04)
        self.assertEqual(cap.bw_code(500000), 0x06)
        self.assertEqual(cap.bw_code(41700), 0x0A)
        # SF8, 125 kHz, CR 4/5, 18 symbols, a full frame: about 0.73 s.
        self.assertAlmostEqual(cap.airtime_ms(255, 125000, 8, 5, 18), 727.6, delta=1)


class Chip(unittest.TestCase):
    def test_begin_sets_up_like_rnode(self):
        chip, r = radio()
        r.begin(**EU)
        self.assertEqual(chip.regs[0x0740], 0x14)
        self.assertEqual(chip.regs[0x0741], 0x24)
        self.assertEqual(chip.tcxo, [cap.TCXO_3_0V, 0, 0, 0xFF])
        self.assertEqual(chip.rfswitch, 1)
        self.assertEqual(chip.freq, int(867200000 * 2 ** 25 / 32e6))
        self.assertEqual(chip.mod, [8, 0x04, 1, 0])
        self.assertEqual(chip.pkt, [0, 18, 0, 0xFF, 1, 0])       # explicit header, CRC on, standard IQ
        self.assertTrue(chip.regs[0x0736] & 0x04)                # errata 15.4
        self.assertTrue(chip.regs[0x0889] & 0x04)                # errata 15.1, not 500 kHz
        self.assertEqual(chip.regs[0x08E7], 0x38)
        self.assertIn(cap.OP_CALIBRATE_IMAGE, chip.ops)
        self.assertEqual(chip.mode, "rx")
        self.assertEqual(r.pins.levels, [0, 1])

    def test_no_chip(self):
        chip, r = radio()
        chip.answer = False
        with self.assertRaises(cap.RadioError):
            r.begin(**EU)

    def test_power_and_wide_band(self):
        chip, r = radio()
        r.begin(frequency=915000000, bw=500000, sf=7, cr=5, txp=30)
        self.assertFalse(chip.regs[0x0889] & 0x04)
        self.assertEqual(chip.txp, [22, 0x02])                    # capped at +22 dBm
        chip2, r2 = radio()
        r2.begin(frequency=915000000, bw=125000, sf=12, cr=8, txp=-20)
        self.assertEqual(chip2.mod, [12, 0x04, 4, 1])            # low data rate on
        self.assertEqual(chip2.txp, [(-9) & 0xFF, 0x02])

    def test_send_and_receive(self):
        air = Air()
        ca, a = radio(air)
        cb, b = radio(air)
        a.begin(**EU)
        b.begin(**EU)
        a.transmit(b"\x40hello")
        self.assertEqual(ca.sent, [b"\x40hello"])
        self.assertEqual(ca.mode, "rx")
        got = b.poll()
        self.assertEqual(got, (b"\x40hello", -90.0, -5.5))
        self.assertIsNone(b.poll())

    def test_different_settings_dont_hear(self):
        air = Air()
        ca, a = radio(air)
        cb, b = radio(air)
        a.begin(**EU)
        b.begin(**dict(EU, sf=9))
        a.transmit(b"\x40hello")
        self.assertIsNone(b.poll())

    def test_crc_error_dropped(self):
        chip, r = radio()
        r.begin(**EU)
        chip.hear(b"\x10bad")
        chip.irq |= cap.IRQ_CRC_ERR
        self.assertIsNone(r.poll())
        self.assertEqual(chip.irq & cap.IRQ_RX_DONE, 0)

    def test_busy_air_lets_a_false_preamble_go(self):
        chip, r = radio()
        t = [0.0]
        r.clock = lambda: t[0]
        r.begin(**EU)
        chip.irq |= cap.IRQ_PREAMBLE
        self.assertTrue(r.busy_air())
        t[0] += 0.05
        self.assertTrue(r.busy_air())
        t[0] += 1.0
        self.assertFalse(r.busy_air())
        self.assertEqual(chip.irq & cap.IRQ_PREAMBLE, 0)


class Owner:
    def __init__(self):
        self.got = []

    def inbound(self, data, iface):
        self.got.append(data)


class Interfaces(unittest.TestCase):
    def make(self, air, name, mesh=False):
        owner = Owner()
        conf = {"name": name, "frequency": 867200000, "bandwidth": 125000, "spreadingfactor": 8,
                "codingrate": 5, "txpower": 14,
                "_make_radio": lambda: cap.SX1262(FakeChip(air), Pins(), sleep=lambda s: None),
                "_mesh_has_radio": lambda: mesh}
        return owner, cap.Cap1262Interface(owner, conf)

    def wait(self, check, timeout=5):
        end = time.time() + timeout
        while time.time() < end:
            if check():
                return True
            time.sleep(0.01)
        return False

    def test_packets_both_ways(self):
        air = Air()
        oa, a = self.make(air, "A")
        ob, b = self.make(air, "B")
        try:
            self.assertTrue(self.wait(lambda: a.online and b.online))
            self.assertEqual(a.HW_MTU, 508)
            self.assertEqual(a.bitrate, 3125)
            big = bytes(random.Random(4).randrange(256) for _ in range(500))
            a.process_outgoing(b"small one")
            a.process_outgoing(big)
            b.process_outgoing(b"reply")
            self.assertTrue(self.wait(lambda: len(ob.got) == 2 and len(oa.got) == 1))
            self.assertEqual(ob.got, [b"small one", big])
            self.assertEqual(oa.got, [b"reply"])
            self.assertEqual(a.txb, 509)
            self.assertEqual(b.rxb, 509)
            self.assertEqual(b.r_stat_rssi, -90.0)
            self.assertEqual(str(a), "Cap1262Interface[A]")
        finally:
            a.detach()
            b.detach()

    def test_mesh_has_the_radio(self):
        owner, i = self.make(Air(), "C", mesh=True)
        try:
            self.assertTrue(self.wait(lambda: i.status_note == "Mesh has the radio"))
            self.assertFalse(i.online)
            i.process_outgoing(b"dropped")
            self.assertEqual(len(i.queue), 0)
        finally:
            i.detach()


if __name__ == "__main__":
    unittest.main(verbosity=2)
