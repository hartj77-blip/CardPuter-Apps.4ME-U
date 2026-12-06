# Reticulum (README.md): the Cap LoRa-1262 as a Reticulum interface.
#
# Reticulum usually reaches LoRa through an RNode: a radio board with its own
# microcontroller, on a serial port. The Cap LoRa-1262 is a bare SX1262 wired
# straight to the Cardputer Zero's SPI bus, so this file is the RNode's radio
# half, in Python, on the Pi:
#
#   SX1262       the chip: its commands over /dev/spidev0.1, reset and busy
#                on GPIO 26 and 22 (the same wiring Meshtastic's config for
#                the board uses). DIO2 drives the antenna switch, DIO3 the
#                3.0 V TCXO. The cap's 5 V and its own antenna switch (an IO
#                expander) are turned on before the daemon starts
#                (files/zeroos-reticulum-cap-power).
#   Framing      RNode's over-the-air format, so the Cap talks to real RNodes
#                (RNode_Firmware: transmit() and receive_callback()): one
#                header byte (a random sequence number in the top nibble, bit
#                0 set when a packet is split), then up to 254 bytes of the
#                Reticulum packet. A packet of up to 508 bytes goes as two
#                frames with the same header. The LoRa settings match too:
#                sync word 0x1424, explicit header, CRC on, standard IQ, and
#                the preamble RNode works out from the symbol time.
#   Cap1262Interface   the Reticulum interface (Reticulum loads it as an
#                external interface: interface_class at the end). One thread
#                owns the radio: it sends what Reticulum queued and reads
#                what came in.
#
# Reticulum runs this file with exec(), giving it Interface and RNS; the
# tests (tests/test_cap1262.py) do the same with stand-ins, and drive the
# SX1262 class with a simulated chip.
import os
import random
import struct
import subprocess
import threading
import time
from collections import deque

# ---- Over-the-air framing (RNode compatible) -------------------------------

HEADER_L = 1
SINGLE_MTU = 255            # one LoRa frame: header + 254 bytes
HW_MTU = 508                # two frames' worth
FLAG_SPLIT = 0x01
SEQ_UNSET = 0xFF


def split_packet(data, rnd=None):
    """The LoRa frames that carry one Reticulum packet, as RNode sends them."""
    if len(data) > HW_MTU:
        raise ValueError("packet of %d bytes is over the %d-byte MTU" % (len(data), HW_MTU))
    rnd = rnd or random
    header = rnd.randrange(256) & 0xF0
    room = SINGLE_MTU - HEADER_L
    if len(data) <= room:
        return [bytes([header]) + data]
    header |= FLAG_SPLIT
    return [bytes([header]) + data[:room], bytes([header]) + data[room:]]


class Reassembler:
    """Frames in, packets out: receive_callback() in RNode_Firmware."""

    def __init__(self):
        self.seq = SEQ_UNSET
        self.buf = b""

    def feed(self, frame):
        if len(frame) < HEADER_L + 1:
            return None
        header, body = frame[0], frame[1:]
        sequence = header >> 4
        split = bool(header & FLAG_SPLIT)
        if split and self.seq == SEQ_UNSET:
            self.seq, self.buf = sequence, body           # first half
            return None
        if split and self.seq == sequence:
            data = self.buf + body                        # second half
            self.seq, self.buf = SEQ_UNSET, b""
            return data
        if split:
            self.seq, self.buf = sequence, body           # a new first half
            return None
        self.seq, self.buf = SEQ_UNSET, b""               # a whole packet
        return body


# ---- LoRa numbers ----------------------------------------------------------

BANDWIDTHS = {  # Hz: the SX126x code
    7800: 0x00, 10400: 0x08, 15600: 0x01, 20800: 0x09, 31250: 0x02,
    41700: 0x0A, 62500: 0x03, 125000: 0x04, 250000: 0x05, 500000: 0x06,
}


def bw_code(bw):
    for hz in sorted(BANDWIDTHS):
        if bw <= hz:
            return BANDWIDTHS[hz]
    return BANDWIDTHS[500000]


def symbol_time_ms(bw, sf):
    return (2 ** sf) / (bw / 1000.0)


def bitrate(bw, sf, cr):
    """Bits per second, as RNode works it out (updateBitrate())."""
    return int(sf * ((4.0 / cr) / ((2 ** sf) / (bw / 1000.0))) * 1000)


def preamble_symbols(bw, sf, cr):
    """RNode's preamble: about 24 ms, 6 ms on fast settings, 18 symbols at least."""
    target_ms = 24.0
    if bitrate(bw, sf, cr) > 3750:      # LORA_FAST_THRESHOLD_BPS
        target_ms -= 18
    n = target_ms / symbol_time_ms(bw, sf)
    return 18 if n < 18 else int(-(-n // 1))


def low_data_rate(bw, sf):
    return int((1 << sf) / (bw / 1000.0)) > 16


def airtime_ms(nbytes, bw, sf, cr, preamble):
    """Time on air of one frame (Semtech's formula, explicit header, CRC on)."""
    ts = symbol_time_ms(bw, sf)
    de = 1 if low_data_rate(bw, sf) else 0
    payload = 8 + max(-(-(8 * nbytes - 4 * sf + 28 + 16) // (4 * (sf - 2 * de))) * cr, 0)
    return (preamble + 4.25 + payload) * ts


# ---- The chip ---------------------------------------------------------------

OP_SET_STANDBY = 0x80
OP_SET_RX = 0x82
OP_SET_TX = 0x83
OP_SET_RF_FREQ = 0x86
OP_CALIBRATE = 0x89
OP_SET_PACKET_TYPE = 0x8A
OP_SET_MOD_PARAMS = 0x8B
OP_SET_PKT_PARAMS = 0x8C
OP_SET_TX_PARAMS = 0x8E
OP_SET_BUF_BASE = 0x8F
OP_SET_PA_CONFIG = 0x95
OP_SET_DIO3_TCXO = 0x97
OP_CALIBRATE_IMAGE = 0x98
OP_SET_DIO2_RF_SWITCH = 0x9D
OP_SET_DIO_IRQ = 0x08
OP_CLEAR_IRQ = 0x02
OP_GET_IRQ = 0x12
OP_GET_RX_BUF = 0x13
OP_GET_PKT_STATUS = 0x14
OP_WRITE_REG = 0x0D
OP_READ_REG = 0x1D
OP_WRITE_BUF = 0x0E
OP_READ_BUF = 0x1E

REG_SYNC_MSB = 0x0740
REG_SYNC_LSB = 0x0741
REG_IQ = 0x0736
REG_BW500 = 0x0889
REG_LNA = 0x08AC
REG_OCP = 0x08E7
REG_TX_CLAMP = 0x08D8

IRQ_TX_DONE = 0x0001
IRQ_RX_DONE = 0x0002
IRQ_PREAMBLE = 0x0004
IRQ_HEADER_VALID = 0x0010
IRQ_CRC_ERR = 0x0040
IRQ_TIMEOUT = 0x0200

STDBY_RC = 0x00
STDBY_XOSC = 0x01
TCXO_3_0V = 0x06


class RadioError(Exception):
    pass


class SX1262:
    """The SX1262's commands (datasheet DS_SX1261-2 chapter 13), as RNode's
    sx126x.cpp sets the chip up. spi has xfer2(list) -> list; pins has
    reset(level) and busy() -> bool."""

    def __init__(self, spi, pins, sleep=time.sleep, clock=time.monotonic):
        self.spi = spi
        self.pins = pins
        self.sleep = sleep
        self.clock = clock
        self.bw = 125000
        self.sf = 8
        self.cr = 5
        self.preamble = 18
        self.rx_on = False
        self.pre_at = None

    # ---- SPI
    def wait_busy(self, timeout=0.1):
        end = self.clock() + timeout
        while self.pins.busy():
            if self.clock() > end:
                raise RadioError("the radio stayed busy")
            self.sleep(0.0005)

    def cmd(self, op, args=()):
        self.wait_busy()
        self.spi.xfer2([op] + list(args))

    def cmd_read(self, op, n):
        self.wait_busy()
        return self.spi.xfer2([op, 0x00] + [0x00] * n)[2:]

    def write_reg(self, addr, values):
        self.cmd(OP_WRITE_REG, [addr >> 8, addr & 0xFF] + list(values))

    def read_reg(self, addr):
        self.wait_busy()
        return self.spi.xfer2([OP_READ_REG, addr >> 8, addr & 0xFF, 0x00, 0x00])[4]

    def write_buffer(self, data):
        self.cmd(OP_WRITE_BUF, [0x00] + list(data))

    def read_buffer(self, offset, n):
        self.wait_busy()
        return bytes(self.spi.xfer2([OP_READ_BUF, offset, 0x00] + [0x00] * n)[3:])

    # ---- Setup
    def reset(self):
        self.pins.reset(0)
        self.sleep(0.01)
        self.pins.reset(1)
        self.sleep(0.01)
        self.wait_busy(timeout=0.5)

    def begin(self, frequency, bw, sf, cr, txp):
        self.reset()
        self.cmd(OP_SET_STANDBY, [STDBY_RC])
        # The sync word reads back only if a chip answers (RNode's preInit()).
        self.write_reg(REG_SYNC_MSB, [0x14, 0x24])
        if (self.read_reg(REG_SYNC_MSB), self.read_reg(REG_SYNC_LSB)) != (0x14, 0x24):
            raise RadioError("no SX1262 answers on the SPI bus")
        # The cap's TCXO runs at 3.0 V, from DIO3; about 4 ms to settle.
        self.cmd(OP_SET_DIO3_TCXO, [TCXO_3_0V, 0x00, 0x00, 0xFF])
        self.cmd(OP_CALIBRATE, [0x7F])
        self.sleep(0.005)
        self.wait_busy(timeout=0.5)
        self.cmd(OP_SET_PACKET_TYPE, [0x01])                  # LoRa
        self.calibrate_image(frequency)
        self.cmd(OP_SET_STANDBY, [STDBY_XOSC])
        self.write_reg(REG_SYNC_MSB, [0x14, 0x24])            # SYNC_WORD_6X
        self.cmd(OP_SET_DIO2_RF_SWITCH, [0x01])
        self.set_frequency(frequency)
        self.set_tx_power(txp)
        self.write_reg(REG_LNA, [0x96])                       # LNA boost
        self.cmd(OP_SET_BUF_BASE, [0x00, 0x00])
        self.set_modem(bw, sf, cr)
        mask = IRQ_TX_DONE | IRQ_RX_DONE | IRQ_PREAMBLE | IRQ_HEADER_VALID | IRQ_CRC_ERR | IRQ_TIMEOUT
        dio1 = IRQ_TX_DONE | IRQ_RX_DONE | IRQ_TIMEOUT
        self.cmd(OP_SET_DIO_IRQ, [mask >> 8, mask & 0xFF, dio1 >> 8, dio1 & 0xFF, 0, 0, 0, 0])
        self.clear_irq()
        self.receive()

    def calibrate_image(self, f):
        bands = [(430e6, 440e6, 0x6B, 0x6F), (470e6, 510e6, 0x75, 0x81), (779e6, 787e6, 0xC1, 0xC5),
                 (863e6, 870e6, 0xD7, 0xDB), (902e6, 928e6, 0xE1, 0xE9)]
        for lo, hi, a, b in bands:
            if lo <= f <= hi:
                self.cmd(OP_CALIBRATE_IMAGE, [a, b])
                self.wait_busy(timeout=0.5)
                return

    def set_frequency(self, f):
        v = int(f * (2 ** 25) / 32e6)
        self.cmd(OP_SET_RF_FREQ, list(struct.pack(">I", v)))

    def set_tx_power(self, dbm):
        dbm = max(-9, min(22, int(dbm)))
        # Datasheet 15.2: better tolerance of a poor antenna match.
        self.write_reg(REG_TX_CLAMP, [self.read_reg(REG_TX_CLAMP) | 0x1E])
        self.cmd(OP_SET_PA_CONFIG, [0x04, 0x07, 0x00, 0x01])  # SX1262, up to +22 dBm
        self.write_reg(REG_OCP, [0x38])                       # 140 mA
        self.cmd(OP_SET_TX_PARAMS, [dbm & 0xFF, 0x02])        # 40 us ramp

    def set_modem(self, bw, sf, cr):
        self.bw, self.sf, self.cr = bw, sf, cr
        self.preamble = preamble_symbols(bw, sf, cr)
        ldro = 0x01 if low_data_rate(bw, sf) else 0x00
        code = bw_code(bw)
        self.cmd(OP_SET_MOD_PARAMS, [sf, code, cr - 4, ldro, 0, 0, 0, 0])
        # Errata 15.1: bit 2 clear at 500 kHz, set for every other bandwidth.
        reg = self.read_reg(REG_BW500)
        self.write_reg(REG_BW500, [reg & 0xFB if code == 0x06 else reg | 0x04])
        self.packet_params(0xFF)

    def packet_params(self, length):
        p = self.preamble
        self.cmd(OP_SET_PKT_PARAMS, [p >> 8, p & 0xFF, 0x00, length, 0x01, 0x00, 0, 0, 0])
        # Errata 15.4: standard IQ needs bit 2 of 0x0736 set after every
        # SetPacketParams, or reception fails while sending still works.
        self.write_reg(REG_IQ, [self.read_reg(REG_IQ) | 0x04])

    # ---- Running
    def irq(self):
        hi, lo = self.cmd_read(OP_GET_IRQ, 2)
        return (hi << 8) | lo

    def clear_irq(self, mask=0xFFFF):
        self.cmd(OP_CLEAR_IRQ, [mask >> 8, mask & 0xFF])

    def receive(self):
        self.packet_params(0xFF)
        self.cmd(OP_SET_RX, [0xFF, 0xFF, 0xFF])               # continuous
        self.rx_on = True

    def busy_air(self):
        """Something is on the air: a preamble or a header heard, not yet a
        packet. A preamble that never became a packet stops counting after
        the time a preamble and a header take (RNode's dcd())."""
        flags = self.irq()
        if flags & IRQ_RX_DONE or not flags & (IRQ_PREAMBLE | IRQ_HEADER_VALID):
            self.pre_at = None
            return False
        now = self.clock()
        if self.pre_at is None:
            self.pre_at = now
        if now - self.pre_at > (self.preamble + 20) * symbol_time_ms(self.bw, self.sf) / 1000.0 + 0.1:
            self.clear_irq(IRQ_PREAMBLE | IRQ_HEADER_VALID)
            self.pre_at = None
            return False
        return True

    def transmit(self, frame):
        if len(frame) > SINGLE_MTU:
            raise ValueError("frame over 255 bytes")
        self.cmd(OP_SET_STANDBY, [STDBY_XOSC])
        self.rx_on = False
        self.packet_params(len(frame))
        self.write_buffer(frame)
        self.clear_irq()
        self.cmd(OP_SET_TX, [0x00, 0x00, 0x00])
        limit = self.clock() + airtime_ms(len(frame), self.bw, self.sf, self.cr, self.preamble) / 1000.0 * 1.5 + 1.0
        ok = False
        while self.clock() < limit:
            if self.irq() & IRQ_TX_DONE:
                ok = True
                break
            self.sleep(0.002)
        self.clear_irq()
        self.receive()
        if not ok:
            raise RadioError("the radio didn't finish sending")

    def poll(self):
        """A frame that came in, as (bytes, rssi, snr), or None."""
        flags = self.irq()
        if not flags & IRQ_RX_DONE:
            return None
        if flags & IRQ_CRC_ERR:
            self.clear_irq()
            return None
        # Read it all, then clear: the next frame can't land on this one.
        length, start = self.cmd_read(OP_GET_RX_BUF, 2)
        data = self.read_buffer(start, length) if length else b""
        st = self.cmd_read(OP_GET_PKT_STATUS, 3)
        self.clear_irq()
        rssi = -st[0] / 2.0
        snr = struct.unpack("b", bytes([st[1]]))[0] / 4.0
        return data, rssi, snr

    def sleep_mode(self):
        try:
            self.cmd(OP_SET_STANDBY, [STDBY_RC])
        except Exception:
            pass


# ---- The Pi's side: SPI and GPIO ------------------------------------------

class PiPins:
    """Reset (out) and busy (in) through libgpiod (python3-libgpiod), v2 or v1."""

    def __init__(self, chip, reset_pin, busy_pin):
        import gpiod
        self.reset_pin, self.busy_pin = reset_pin, busy_pin
        self.v2 = hasattr(gpiod, "request_lines")
        if self.v2:
            from gpiod.line import Direction, Value
            self.Value = Value
            self.req = gpiod.request_lines(chip, consumer="zeroos-reticulum", config={
                reset_pin: gpiod.LineSettings(direction=Direction.OUTPUT, output_value=Value.ACTIVE),
                busy_pin: gpiod.LineSettings(direction=Direction.INPUT)})
        else:
            c = gpiod.Chip(os.path.basename(chip))
            self.rl = c.get_line(reset_pin)
            self.rl.request(consumer="zeroos-reticulum", type=gpiod.LINE_REQ_DIR_OUT, default_vals=[1])
            self.bl = c.get_line(busy_pin)
            self.bl.request(consumer="zeroos-reticulum", type=gpiod.LINE_REQ_DIR_IN)

    def reset(self, level):
        if self.v2:
            self.req.set_value(self.reset_pin, self.Value.ACTIVE if level else self.Value.INACTIVE)
        else:
            self.rl.set_value(1 if level else 0)

    def busy(self):
        if self.v2:
            return self.req.get_value(self.busy_pin) == self.Value.ACTIVE
        return self.bl.get_value() == 1

    def close(self):
        try:
            if self.v2:
                self.req.release()
            else:
                self.rl.release()
                self.bl.release()
        except Exception:
            pass


def open_spi(path, speed):
    import spidev
    bus, dev = os.path.basename(path).replace("spidev", "").split(".")
    spi = spidev.SpiDev()
    spi.open(int(bus), int(dev))
    spi.max_speed_hz = speed
    spi.mode = 0
    return spi


def mesh_has_radio():
    """meshtasticd (the Mesh app) is running and holds the same SX1262."""
    try:
        return subprocess.run(["systemctl", "is-active", "--quiet", "meshtasticd.service"],
                              timeout=5).returncode == 0
    except Exception:
        return False


def why(e):
    """What the app shows when the radio can't start."""
    if isinstance(e, RadioError):
        return "No radio: " + str(e)
    if isinstance(e, FileNotFoundError):
        return "No radio: no SPI bus or GPIO chip"
    if isinstance(e, PermissionError):
        return "No radio: not allowed to use SPI or GPIO"
    if isinstance(e, ImportError):
        return "Radio error: %s missing" % (getattr(e, "name", None) or "a module")
    return "Radio error: %s" % e


# ---- The Reticulum interface ----------------------------------------------

class Cap1262Interface(Interface):
    DEFAULT_IFAC_SIZE = 8       # as RNodeInterface
    RETRY_S = 10

    def __init__(self, owner, configuration):
        super().__init__()
        c = Interface.get_config_obj(configuration)
        self.owner = owner
        self.name = c["name"]
        self.frequency = int(c["frequency"])
        self.bandwidth = int(c["bandwidth"])
        self.sf = int(c["spreadingfactor"])
        self.cr = int(c["codingrate"])
        self.txpower = int(c["txpower"])
        self.spidev = c.get("spidev", "/dev/spidev0.1")
        self.gpiochip = c.get("gpiochip", "/dev/gpiochip0")
        self.reset_pin = int(c.get("reset_pin", 26))
        self.busy_pin = int(c.get("busy_pin", 22))
        self.HW_MTU = HW_MTU
        self.bitrate = bitrate(self.bandwidth, self.sf, self.cr)
        self.online = False
        self.status_note = "Starting"
        self.r_stat_rssi = None
        self.r_stat_snr = None
        self.queue = deque()
        self.wake = threading.Event()
        self.stopping = False
        # Tests hand in a radio of their own.
        self.make_radio = c.get("_make_radio") or self.open_radio
        self.has_mesh = c.get("_mesh_has_radio") or mesh_has_radio
        self.pins = None
        t = threading.Thread(target=self.run, daemon=True, name="cap1262")
        t.start()

    def __str__(self):
        return "Cap1262Interface[" + str(self.name) + "]"

    def open_radio(self):
        spi = open_spi(self.spidev, 2000000)
        self.pins = PiPins(self.gpiochip, self.reset_pin, self.busy_pin)
        return SX1262(spi, self.pins)

    def process_outgoing(self, data):
        if not self.online:
            return
        self.queue.append(bytes(data))
        self.wake.set()

    def detach(self):
        self.stopping = True
        self.wake.set()

    def run(self):
        while not self.stopping:
            radio = None
            try:
                if self.has_mesh():
                    self.status_note = "Mesh has the radio"
                    raise RadioError("Mesh (meshtasticd) is using the Cap LoRa-1262")
                radio = self.make_radio()
                radio.begin(self.frequency, self.bandwidth, self.sf, self.cr, self.txpower)
                RNS.log(str(self) + " is on the air at %.3f MHz" % (self.frequency / 1e6), RNS.LOG_NOTICE)
                self.status_note = ""
                self.online = True
                self.loop(radio)
            except Exception as e:
                if self.status_note in ("", "Starting"):
                    self.status_note = why(e)
                RNS.log(str(self) + ": " + str(e), RNS.LOG_ERROR)
            self.online = False
            if radio:
                radio.sleep_mode()
            if self.pins:
                self.pins.close()
                self.pins = None
            if self.stopping:
                break
            self.wake.wait(self.RETRY_S)
            self.wake.clear()

    def loop(self, radio):
        rx = Reassembler()
        while not self.stopping:
            got = radio.poll()
            if got:
                frame, rssi, snr = got
                packet = rx.feed(frame)
                self.r_stat_rssi, self.r_stat_snr = rssi, snr
                if packet:
                    self.rxb += len(packet)
                    self.owner.inbound(packet, self)
                continue
            if self.queue:
                data = self.queue.popleft()
                self.wait_clear(radio)
                for frame in split_packet(data):
                    radio.transmit(frame)
                self.txb += len(data)
                continue
            self.wake.wait(0.01)
            self.wake.clear()

    def wait_clear(self, radio):
        # Listen before talk: while a preamble or header is on the air, wait
        # a random slot or two (at most 2 s), as RNode's CSMA does.
        slot = max(0.024, symbol_time_ms(self.bandwidth, self.sf) * 12 / 1000.0)
        end = time.monotonic() + 2.0
        while time.monotonic() < end and radio.busy_air():
            time.sleep(slot * random.randint(1, 4))


interface_class = Cap1262Interface
