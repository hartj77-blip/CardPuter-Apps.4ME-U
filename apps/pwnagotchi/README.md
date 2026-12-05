# Pwnagotchi

[Pwnagotchi](https://pwnagotchi.org) ([jayofelony's fork](https://github.com/jayofelony/pwnagotchi))
on the Cardputer Zero: a little character that hunts WPA handshakes over the
air and learns, by reinforcement, how to catch more of them. It runs headless
as a background service; the ZeroShell **Pwnagotchi** app is a control panel
over it (on/off, open the dashboard, who may reach it) and mirrors its face
onto the LCD.

**Use it only on networks you own or are explicitly allowed to test.** Hunting
handshakes transmits (deauth) and is likely against the law on networks you
don't have permission for.

> **Scaffold — not yet run on hardware.** The ZeroShell app, the service, the
> firewall, the adapter detection and the config overlay are written and the
> app builds. Pwnagotchi's Python is vendored by `prepare.sh`, but it needs a
> monitor-mode USB adapter and **bettercap + pwngrid**, which aren't packaged
> yet. See [What's left](#whats-left).

## The adapter (required)

Pwnagotchi needs a Wi-Fi interface in **monitor mode**. The Cardputer's
built-in radio is a Broadcom `brcmfmac` chip, which **cannot** do monitor mode
(`iw phy phy0 info` lists no monitor mode). So Pwnagotchi here needs a **USB
Wi-Fi adapter** whose chipset does monitor mode and injection. ZeroOS already
ships the kernel drivers for the usual ones:

| Chipset | Driver (in ZeroOS) | Notes |
| --- | --- | --- |
| Atheros AR9271 | `ath9k_htc` | 2.4 GHz, the pwnagotchi classic (Alfa AWUS036NHA) |
| MediaTek MT7612U | `mt76x2u` | dual-band, Alfa AWUS036ACM — more power, use a powered hub |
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

## How it fits together

- `pwnagotchi.service` runs Pwnagotchi as root (monitor mode and bettercap need
  it — unlike Bjorn/Ragnar this is not a sandboxed `DynamicUser`).
  `ExecStartPre` writes the detected adapter into `main.iface`.
- The web face is on `:8080` with auth off; `files/zeroos-pwnagotchi.toml`
  turns the e-paper display off (the LCD shows the web face instead) and
  disables the account/internet plugins so a first run doesn't fail on them.
- The firewall (`files/zeroos-pwnagotchi-firewall`) keeps `:8080` to loopback +
  Tailscale until **Allow on this network**, like Bjorn.
- The app's **Show on screen** mirrors the face with `kit::EinkView`, fetching
  `http://127.0.0.1:8080/ui`. Pwnagotchi renders that frame landscape already,
  so EinkView shows it as-is.

## What's left

1. **bettercap** — Pwnagotchi drives bettercap's REST API to touch the radio.
   It's a Go binary, not in Debian at a pwnagotchi-compatible version. Needs a
   `bettercap.service` + `bettercap-launcher` (fetch a release binary, or build
   it) before Pwnagotchi can actually hunt. The service already `Requires=` it.
2. **pwngrid** — the peer grid / handshake upload. Another Go binary; the
   `grid` plugin is off until it's packaged.
3. **Pin the commit** — `prepare.sh` tracks `master`; pin it once a known-good
   version is tested on hardware.
4. **Test on a device with an adapter** — bring-up order (bettercap up, adapter
   to monitor, pwnagotchi launches, `/ui` serves a face), the restore-iface
   path on stop, and whether the Cardputer's RAM holds Pwnagotchi + bettercap.
5. **Python closure** — Pwnagotchi normally installs into a venv with pip; the
   Debian packages in `DEPENDS` cover the common ones, but a device run may turn
   up more imports to add.
