# Reticulum

Encrypted messages over [Reticulum](https://reticulum.network), with anyone on
[Sideband](https://github.com/markqvist/Sideband), [NomadNet](https://github.com/markqvist/NomadNet),
[MeshChat](https://github.com/liamcottle/reticulum-meshchat) or another Cardputer. Reticulum is a
network that needs no servers and no accounts: your address is a key made on the Cardputer, and
messages ([LXMF](https://github.com/markqvist/LXMF)) are encrypted end to end to the other
person's key. It runs over whatever links you have, at the same time:

- **Local network**: other Reticulum devices on your Wi-Fi or Ethernet find each other by themselves.
- **Internet hub**: a Reticulum TCP hub, to reach people anywhere.
- **Cap LoRa-1262**: M5Stack's LoRa cap on the expansion port, for kilometres with no network at
  all. Its radio speaks the same over-the-air format as an [RNode](https://unsigned.io/rnode/), so
  it talks to Sideband and NomadNet users with an RNode, and to RNodes on their own.
- **USB RNode**: an RNode (any board with RNode firmware) on the USB port.
  [ESP Flasher](../flasher/README.md) can make one from a Heltec LoRa32, LilyGO T-Beam, T-Deck,
  T3S3 or LoRa32 board (Get RNode for Reticulum).

What it does, in short:

- **Chats** with everyone you've written to, unread counts, and messages that arrive and are kept
  while the app is closed.
- **Delivery marks** that say what really happened: on its way, sent, delivered (their device
  confirmed it), or not sent and why, with **Send again**.
- **Every message checked** against the sender's key: one whose signature isn't theirs (forged) is
  dropped, and one from someone whose key isn't known yet is marked **Unchecked**.
- **Pictures, voice messages, files and reactions** from Sideband, MeshChat and others are named in the chat
  ("Picture, 48 KB"), so nothing arrives as a blank message. The app can't show or play them.
- **Peers**: everyone whose announce was heard, how far (direct or hops) and on which link;
  favourites, your own names for them, finding a path.
- **Propagation nodes**: messages wait on one for you while you're away, and yours wait there for
  people who aren't reachable now.
- **Your address as a QR code**, for Sideband to scan.

It is open source like the rest of ZeroOS, built and tested in public CI (two real Reticulum
daemons swap messages in every run), and it arrives as a signed update through the **Apps** app.
It talks to no server of ours: only to the links you turn on.

## Using it

1. Install **Reticulum** from the **Apps** app, open it and choose **Turn on Reticulum**. The first
   start takes up to half a minute; your address is made then.
2. Choose **your name** and **Start**: the Cardputer announces itself, so others can write to you.
3. The app has three tabs, **Left** and **Right** between them: **Chats**, **Peers** and
   **Network**. The right of the tab line says how many of your links are up ("Zero | 2 of 2 links").

**Local network** is on from the start. For the others, go to **Network** and turn on the links you
have (below).

Reticulum keeps going when you leave the app, and starts again after a reboot: its icon is in the
status bar while it runs. To stop it, choose **Turn off Reticulum** in **Network**, or **Close App**
(Del on Reticulum in the Alt + Tab strip). Either way it stays off, after a reboot too, until you
turn it on again (since Reticulum 1.0.3, with ZeroOS 0.9.15 or newer; before, Close App only
closed the screen).

The keys are the ones every ZeroOS app uses: **Enter** does the main thing, **Esc** goes back one
step, **Tab** opens the menu of everything the screen can do (and **Ctrl + its letter** does it
straight away), **1** to **9** pick a row.

### Chats

Everyone you've written to or heard from, newest first, with how many are new. **Message
someone...** (or **Tab**, **New message**, N) lists the peers you've heard, or takes an address
typed or pasted: 32 letters and digits, as Sideband and MeshChat show it. Also in **Tab**: **Mark
all read** (M) and **Announce me** (A).

In a chat, type and press **Enter** to send. What you type is kept if you leave before sending.
Your messages carry a mark:

| Mark | Means |
| --- | --- |
| `...` | On its way: looking for them, or sending |
| one tick | Sent: it left, but no receipt comes back this way (left with a propagation node, or sent in one go without a link) |
| two ticks | Delivered: their device confirmed it |
| `Not sent: ...` in red | Why: not found (they need to announce first), no link, or failed |

A message to someone whose announce hasn't been heard waits: the app asks the network for a path
every 15 seconds for two minutes. With a propagation node set, a message that can't be delivered
directly is left there for them.

Messages from them can carry a line in blue: what came besides the text, which the app names but
can't show: a picture, a voice message or a file (with its size), their location, a reaction ("Reacted
👍 to ...") or the message they're replying to. Messages for the other program only, such as
Sideband asking for your location, aren't shown.

Every message's signature is checked against the sender's key. One that doesn't match was written
by someone else and is dropped (**Network**, **Log** says so). One from someone whose key isn't known
yet (they haven't announced where you could hear) can't be checked: it's kept, with
**Unchecked: may not be from them** in yellow, and the app asks the network for their key, so their
next messages are checked.

**Up** and **Down** (with nothing typed) pick a message, and **Enter** shows its details: when,
which way it went, whether it was checked, the signal it came with over LoRa. **Tab** in a chat has **About them** (I),
**Send again** (S, for one that wasn't sent), **Find them again** (F: ask for a new path) and
**Delete this chat** (D, asks first).

### Peers

Everyone whose announce was heard (up to 500, the oldest go first), favourites first, with how far
they are (**direct** or **3 hops**) and when. **Enter** opens a peer: their address, when and on
which link they were last heard, and **Message**, **Favourite**, **Rename** (your own name for
them; their next announce doesn't change it), **Find a path** and **Forget** (your chat stays).

### Network

| Row | What it does |
| --- | --- |
| **Your name** | What others see next to your address. Goes out with your next announce |
| **Your address** | Your address in full and as a QR code: in Sideband, **Add contact** and scan it |
| **Announce me** | Tells the network you're here now, and when you last did |
| **Local network** | On or off. Shows how many Reticulum devices are near on your network |
| **Internet hub** | A hub's address (`host:port`, port 4242 if you leave it out), then on or off. There is no default: find one on [directory.rns.recipes](https://directory.rns.recipes) or [rmap.world](https://rmap.world), or run your own |
| **Cap LoRa-1262** | On or off. **On the air** once the radio is going |
| **USB RNode** | On or off. Uses the first USB serial device; it starts by itself when you plug one in |
| **LoRa settings** | Frequency, bandwidth, spreading factor, coding rate and power, for the cap and a USB RNode |
| **Propagation node** | **Auto** (the nearest one heard in the last day, or the last one heard if none), **Off**, one you've heard, or an address |
| **Get messages from it** | Asks the propagation node for messages waiting for you. Done every hour by itself |
| **Auto announce** | Every 30 minutes to once a day, or only when you ask. Every 3 hours from the start |
| **Pass on others' traffic** | Makes the Cardputer a transport node, carrying traffic between other people's links. Off from the start: it costs battery and airtime |
| **Log**, **About** | Reticulum's own log, newest first; the version, each link's traffic, and the credits |
| **Turn off Reticulum** | Stops it until you turn it on again. While it's on, it starts again at boot. **Close App** (Del on Reticulum in the Alt + Tab strip) does the same |

Changing a link or a LoRa setting restarts Reticulum, which takes a few seconds.

### LoRa settings

Every radio that should hear each other needs the **same** frequency, bandwidth, spreading factor
and coding rate: ask the people near you, or look at their Sideband or RNode settings. **Start
from** offers four starting points:

| Start from | Frequency | Bandwidth | SF | CR | Power |
| --- | --- | --- | --- | --- | --- |
| Europe 868 MHz | 867.200 MHz | 125 kHz | 8 | 4/5 | 14 dBm (25 mW) |
| Americas, Australia 915 MHz | 914.875 MHz | 125 kHz | 8 | 4/5 | 17 dBm |
| Long range, slow (EU) | 867.200 MHz | 125 kHz | 10 | 4/5 | 14 dBm |
| Short range, fast (EU) | 867.200 MHz | 250 kHz | 7 | 4/5 | 14 dBm |

Use a frequency and power your country allows. A full message (about 500 bytes) takes about 1.5
seconds on the air at SF8 and 125 kHz, so keep **Auto announce** slow on LoRa.

### The Cap LoRa-1262 and Mesh

The cap has one radio, and Mesh (Meshtastic) and Reticulum can't share it: they don't understand
each other on the air. Turning on **Cap LoRa-1262** while Mesh is on asks first, then turns Mesh
off. While Mesh has the radio, the row says **Mesh has the radio**; Reticulum takes it as soon as
Mesh lets go. To go back to Mesh, turn **Cap LoRa-1262** off here, then turn Mesh on in Mesh.

Power the Cardputer off before you plug the cap in: the expansion port isn't hot-swap.

### Where it keeps things

| Where | What |
| --- | --- |
| `~/.local/share/zeroos/reticulum/identity` | Your Reticulum identity: your address and its private key (mode 600). Keep a copy to keep your address; anyone with it can read your messages |
| `~/.local/share/zeroos/reticulum/messages.db` | Messages, peers and propagation nodes (SQLite) |
| `~/.local/share/zeroos/reticulum/settings.json` | Your name, links and LoRa settings |
| `~/.local/share/zeroos/reticulum/rns/`, `lxmf/` | Reticulum's and LXMF's own storage. `rns/config` is written afresh at every start |

Removing the app keeps them. Delete the folder to start again with a new address.

## How it compares

| | Reticulum | Mesh (Meshtastic) |
| --- | --- | --- |
| Links | LoRa, local network, internet, USB RNode, all at once | LoRa (and Meshtastic's MQTT server over Wi-Fi) |
| Who you talk to | Sideband, NomadNet, MeshChat, RNodes | Meshtastic radios and phones |
| Addresses | Your key, 32 letters and digits | A node number |
| Messages | Up to about 2,000 letters here, delivery confirmed, kept for you on propagation nodes | About 200 letters, channels and private messages |
| Channels | No: person to person | Yes |

## How it works

```
 Reticulum app ── /run/zeroos-reticulum/ctl.sock ── zeroos-rnsd ─┬─ Local network (AutoInterface)
                  (one JSON object per line)       (Reticulum,   ├─ Internet hub (TCPClientInterface)
                                                     LXMF,       ├─ Cap LoRa-1262 (Cap1262Interface: SX1262 on SPI)
                                                     SQLite)     └─ USB RNode (RNodeInterface)
```

- **zeroos-rnsd** (`daemon/zeroos_rnsd.py`) runs Reticulum and an LXMF router as you
  (`files/zeroos-reticulum.service`, `User=1000`). It keeps every message and peer
  (`daemon/store.py`), checks each message's signature and names what it carries besides text,
  announces, syncs with the propagation node, restarts Reticulum when a link
  or radio setting changes (exit 75: systemd starts it again), and answers the app. The service is
  enabled at install but only starts once the app has turned Reticulum on (the `on` file in your
  data folder).
- **Close App** in ZeroShell's Alt + Tab strip: `files/background` (as
  `/usr/lib/zeroos/background/reticulum`) tells ZeroShell that Reticulum works in the background,
  so the status bar shows its icon while the service runs, and Close App stops the service and
  then runs `files/reticulum.off`, which removes the `on` file: closed means off, after a reboot
  too. The polkit rule (`files/93-zeroos-reticulum.rules`) lets the UI user (uid 1000, whatever
  its name) start, stop and restart the service.
- **Reticulum 1.6.2 and LXMF 1.3.2** aren't packaged by Debian, so the package brings them:
  `prepare.sh` downloads the wheels from PyPI and checks each against its pinned SHA-256, and the
  package unpacks them into `/usr/lib/zeroos/reticulum/vendor`. Debian provides the rest
  (python3-cryptography, python3-serial, python3-spidev, python3-libgpiod).
- **The Cap LoRa-1262 driver** (`daemon/cap1262.py`) is this app's own: a Reticulum interface
  that drives the SX1262 over `/dev/spidev0.1` (reset on GPIO 26, busy on GPIO 22, DIO2 as the RF
  switch, a 3.0 V TCXO on DIO3) and speaks RNode's format on the air: one header byte, packets over
  254 bytes split in two frames, sync word 0x1424, the same preamble length and low data rate
  rule, and listen-before-talk. It was written from RNode's firmware and Semtech's datasheet;
  no code is copied.
- **The cap's power and antenna switch**: `files/zeroos-reticulum-cap-power` runs as root before
  every start while the cap is on (the `cap-on` file). It turns on the expansion port's 5 V and
  drives P0 of the cap's IO expander (PI4IOE5V6408, I2C 0x43 on `/dev/i2c-1`) high, as Mesh does.
- **The app** (`reticulum.cpp`, `chats.cpp`, `peers.cpp`, `network.cpp`) talks to the daemon from
  a worker thread (`core/client.cpp`) and never blocks the screen. `files/93-zeroos-reticulum.rules`
  lets it start, stop and restart the service, and stop Mesh's `meshtasticd`.
- Reticulum's shared instance is on, so Reticulum programs you install yourself (`rnstatus`,
  NomadNet) use the app's links while its daemon runs, instead of opening their own.

### In the simulator

With no daemon, the app runs against `core/fake.cpp`: five made-up peers, four chats (one with a
picture in it, one unchecked from someone not heard yet), the links and settings, and Ada, who
answers what you send her.

## How it is tested

| Test | What it checks |
| --- | --- |
| `tests/client_test.cpp` (ctest) | The JSON reader against what Python writes (escapes, emoji, malformed input); the client against the pretend daemon: chats, peers, sending and delivery, settings and restarts, notices; and over a real Unix socket to a stand-in daemon that hangs up once |
| `tests/test_cap1262.py` | The driver against a pretend SX1262: RNode's framing and reassembly, preamble, low data rate and airtime numbers, the registers set at start, power limits, CRC errors, a false preamble, and two interfaces swapping packets (one split in two) through a pretend air that only joins radios with the same settings |
| `tests/test_receive.py` | Real LXMF messages, packed and unpacked as they come off the air, handed to the daemon: a forged one (signed by someone else, claiming another's address) is dropped; one from an unknown sender is kept and marked unchecked; pictures, voice, files, reactions and replies are named, and a command for the program is dropped; which propagation node **Auto** picks; an older database gains the new columns |
| `tests/test_daemon.py` | Two real daemons, Alice and Bob, joined by TCP: they hear each other's announces, swap messages both ways with delivery confirmed, refuse bad requests, wait for an unknown address, keep favourites and names, and restart on a settings change (and with the cap on, load the driver and say there's no radio) |
| `tests/reticulum-test.sh` | Runs the three above with the pinned Reticulum and LXMF, unpacked as the package does |
| `tests/reticulum-live.sh` (CI, Debian trixie arm64) | Installs the package with the real apt, then runs the three Python tests against the installed daemon and driver on Debian's own Python, as the home-screen user, and removes the package |

## To confirm on hardware

- The Cap LoRa-1262 driver has only met a pretend radio. To check on a Cardputer:
  - the cap starts (**On the air**), and `journalctl -u zeroos-reticulum -b` shows
    `zeroos-reticulum: Cap LoRa-1262 antenna switch on`;
  - messages both ways with Sideband on a phone with an RNode, at the same LoRa settings;
  - two Cardputers with caps, and a message over 254 bytes (split in two frames);
  - signal figures (RSSI and SNR) in a received message's details.
- A USB RNode found on `/dev/serial/by-id`, and plugging one in while Reticulum runs.
- Local network: Sideband or MeshChat on the same Wi-Fi seen under **Peers**.
- Moving the cap from Mesh to Reticulum and back. M5's MeshZero, if its service is enabled, takes
  the radio when Mesh stops, and the two would talk over each other: turn MeshZero's service off.
- If the app says **No radio** or **Radio error**, `journalctl -u zeroos-reticulum -b` shows the
  power-up step's `zeroos-reticulum:` lines, then the daemon's; **Network**, **Log** shows
  Reticulum's own.

## Licence and credits

The app, its daemon and its driver are part of this repository, under its licence. It builds on:

| What | Used for | Licence |
| --- | --- | --- |
| [Reticulum](https://github.com/markqvist/Reticulum) 1.6.2 by Mark Qvist, from [PyPI](https://pypi.org/project/rns/1.6.2/) | The network: identities, links, interfaces (in the package, unchanged) | [Reticulum License](https://github.com/markqvist/Reticulum/blob/master/LICENSE): MIT-style, with two restrictions on use; text in `/usr/share/doc/zeroos-app-reticulum/` |
| [LXMF](https://github.com/markqvist/LXMF) 1.3.2 by Mark Qvist, from [PyPI](https://pypi.org/project/lxmf/1.3.2/) | Messages, delivery and propagation nodes (in the package, unchanged) | [Reticulum License](https://github.com/markqvist/LXMF/blob/master/LICENSE), text in `/usr/share/doc/zeroos-app-reticulum/` |
| [RNode firmware](https://github.com/markqvist/RNode_Firmware) by Mark Qvist | The reference for the over-the-air format the cap driver speaks (no code copied) | GPL-3.0 |
| Semtech's [SX1261/2 datasheet](https://www.semtech.com/products/wireless-rf/lora-connect/sx1262) | The radio's commands, registers and errata | Reference |
| [Meshtastic](https://github.com/meshtastic/firmware)'s board config for the Cardputer Zero (`lora-cardputer-zero.yaml`) | The cap's pins, TCXO voltage and antenna switch | GPL-3.0 (facts only) |
