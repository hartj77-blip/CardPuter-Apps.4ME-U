# Pwnagotchi

[Pwnagotchi](https://pwnagotchi.org) ([jayofelony's fork](https://github.com/jayofelony/pwnagotchi))
on the Cardputer Zero: a little character that hunts WPA handshakes over the
air and shows how it feels about it on its face. It runs headless as a
background service; the ZeroShell **Pwnagotchi** app is a control panel over it
(on/off, open the dashboard, who may reach it) and mirrors its face onto the
LCD.

This is jayofelony's `noai` branch, now the fork's main line: the old learning
model is gone (upstream found it destabilised the Wi-Fi firmware), and the face,
moods and hunt are the same.

**Use it only on networks you own or are explicitly allowed to test.** Hunting
handshakes transmits (deauth) and is likely against the law on networks you
don't have permission for.

> **Not yet run on hardware.** The ZeroShell app, the service, the firewall, the
> adapter detection and the config overlay are written, the app builds, and the
> whole stack is bundled: Pwnagotchi's Python, plus **bettercap** and
> **pwngrid** built from source. Pwnagotchi starts and serves its face and
> dashboard (tested in CI's way, below). What hasn't been done is a run on a
> real Cardputer with a monitor-mode USB adapter. See [What's left](#whats-left).

## The adapter (required)

Pwnagotchi needs a Wi-Fi interface in **monitor mode**. The Cardputer's
built-in radio is a Broadcom `brcmfmac` chip, which **cannot** do monitor mode
(`iw phy phy0 info` lists no monitor mode). So Pwnagotchi here needs a **USB
Wi-Fi adapter** whose chipset does monitor mode and injection. ZeroOS already
ships the kernel drivers for the usual ones:

| Chipset | Driver (in ZeroOS) | Notes |
| --- | --- | --- |
| Atheros AR9271 | `ath9k_htc` | 2.4 GHz, the pwnagotchi classic (Alfa AWUS036NHA) |
| MediaTek MT7612U | `mt76x2u` | dual-band, Alfa AWUS036ACM: more power, use a powered hub |
| MediaTek MT7601U | `mt7601u` | 2.4 GHz, tiny and low-power |
| Ralink RT2800 (RT5372…) | `rt2800usb` | 2.4 GHz, low-power (Panda PAU05) |

Avoid Realtek-only adapters (RTL8812AU…): their driver isn't shipped and
monitor mode is unreliable. The adapter attaches over USB (you may need a
USB-OTG adapter), and a 5 GHz adapter may need a powered hub on the Cardputer's
limited USB power.

The app and service find the adapter automatically: any wireless interface
other than the built-in `wlan0` that sits on the USB bus
(`files/zeroos-pwnagotchi-iface`). While none is attached, the app shows "No
Wi-Fi adapter" and won't start the service.

## Using it

Plug in the adapter, open **Pwnagotchi** and press **Enter** on **Turn on**. It
asks first, because turning it on transmits. Then:

| Row | What it does |
| --- | --- |
| Turn on / Turn off | Start or stop the background service |
| Show on screen | Its face on the LCD, refreshed a few times a second. **Esc** goes back |
| Dashboard | Open its web dashboard in the **Browser** app, on this device |
| On monitor | Open it full size on an HDMI monitor (Dock mode) |
| Allow network / Block network | Let other devices on this network reach the dashboard, or not |

While it is on, the dashboard is at **http://localhost:8080** on the device, and
on your **Tailscale** network if Remote is set up. It is **not** open to the
rest of the local network until you choose **Allow network**: Pwnagotchi's web
UI runs here without a login, so the firewall keeps it to this device and
Tailscale. **Block network**, turning it off, or removing the app closes it
again.

It runs in the background at a low priority, and its icon shows in the status
bar while it does (ZeroOS 0.9.13 and later). **Turn off** in the app, or
**Close App** in the Alt + Tab strip (Alt + Tab to it, **Del**), stops it.

## How it fits together

- `pwnagotchi.service` runs Pwnagotchi as root (monitor mode and bettercap need
  it; unlike Bjorn/Ragnar this is not a sandboxed `DynamicUser`).
  `ExecStartPre` writes the detected adapter's monitor name into `main.iface`.
- `bettercap.service` is pulled in by `pwnagotchi.service` (`Requires=`). Its
  launcher puts the USB adapter into monitor mode (`<adapter>mon`, via
  `pwnagotchi-monitor`) and runs **bettercap** with the Pwnagotchi caplet.
  bettercap's REST API stays on `127.0.0.1:8081`; Pwnagotchi drives it there.
- **pwngrid** (the peer grid) is installed but its service is off: the grid
  plugin is off by default, and the unit's key pair is made with openssl, so a
  first hunt needs neither pwngrid nor an account.
- The web face is on `:8080`; `files/zeroos-pwnagotchi.toml` is the ZeroOS
  overlay on Pwnagotchi's defaults, copied to `/etc/pwnagotchi/config.toml` on
  the first start (your later edits there are kept).
- The firewall (`files/zeroos-pwnagotchi-firewall`) keeps `:8080` to loopback +
  Tailscale until **Allow network**, like Bjorn.
- The app's **Show on screen** mirrors the face with `kit::EinkView`, fetching
  `http://127.0.0.1:8080/ui`. Pwnagotchi renders that frame landscape
  (250 × 122), so EinkView shows it whole instead of cutting it into regions as
  it does for Bjorn's and Ragnar's portrait panels.

## What ZeroOS changes in Pwnagotchi

Pwnagotchi is written for its own Raspberry Pi image, where it owns the whole
device. On ZeroOS it is one app among many, so `prepare.sh` and the config
overlay change these, and nothing else:

| Upstream | Here | Why |
| --- | --- | --- |
| Sets the device's hostname to the unit's name, and reboots, if they differ | The name is only shown on the face; the hostname is never touched | It would rename and reboot the Cardputer on the first start |
| Makes its key pair with `pwngrid` | The launch script makes the same RSA pair with `openssl` if there is none | pwngrid isn't packaged yet; without it the first start stops |
| Imports `Crypto` (pip's pycryptodome) and `distutils` | `Cryptodome` (Debian's python3-pycryptodome) and `shutil` | Runs on Debian trixie's Python 3.13 with Debian's packages, no pip |
| RAM disks (zram) over its log and data folders | Off (`fs.memory.enabled = false`) | They are for SD cards on Pi images, and stayed mounted after it stopped |
| e-paper display on | Off | No e-paper HAT: the LCD shows the web face instead |
| Web UI with a login | No login, behind the firewall | As Bjorn: the firewall decides who can reach it |
| Plugins on: grid, auto-update, fix_services, auto_backup | Off | grid needs pwngrid; auto-update would replace the packaged code; fix_services reloads the built-in Wi-Fi driver and can reboot; auto_backup needs a place set up first |

The vendored code is upstream commit `43fc990` (2.9.5.8). Upstream's Raspberry Pi
image build (pi-gen, stages) is left out of the package.

## How it is tested

What CI checks for every app (it builds, opens, installs and removes with the
real apt on Debian trixie arm64) covers this one too. On top of that, while
writing this, Pwnagotchi was started from what `prepare.sh` makes, on Python
3.13 with the same modules Debian provides and no bettercap: the face at
`/ui` (a 250 × 122 PNG) and the dashboard answer within a few seconds, the
hostname and mounts stay as they were, and it then waits for bettercap, as
expected.

## What's left

1. **Test on a device with a monitor-mode adapter.** Everything is bundled and
   builds, but the whole chain has only been exercised piece by piece, never on
   hardware. What to check: the monitor interface comes up on the USB adapter
   (`pwnagotchi-monitor`), bettercap starts on it and its REST answers, the face
   at `/ui` and the dashboard serve, handshakes land in
   `/etc/pwnagotchi/handshakes`, and the restore-iface path hands the adapter
   back on stop. Then whether the Cardputer's RAM holds Pwnagotchi + bettercap.
2. **Bump the pins** once it's confirmed on hardware: Pwnagotchi `43fc990`,
   bettercap `16a9918` (pcapng), pwngrid `913a03f`, caplets `3c90f78`.
3. **The grid**, if you want it: turn the `grid` plugin back on and enable
   `pwngrid-peer.service`. It can use the key pair the launch script makes.
4. **Plugins** beyond the defaults haven't been looked at; ones that need GPIO,
   a UPS HAT or Bluetooth tethering won't do anything here.

## Licence

Pwnagotchi is GPL-3.0, by evilsocket, jayofelony and contributors; see
[files/THIRD_PARTY.md](files/THIRD_PARTY.md), installed at
`/usr/share/doc/zeroos-app-pwnagotchi/THIRD_PARTY.md` with upstream's
`LICENSE.md` in `/usr/lib/zeroos/pwnagotchi/`.
