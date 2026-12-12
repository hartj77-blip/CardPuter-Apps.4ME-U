# ESP Flasher

ESP Flasher puts firmware on an ESP32 board plugged into the Cardputer Zero's USB-C port: an
original Cardputer or Cardputer ADV, an M5StickC, a Core2, a LilyGO T-Deck, T-Beam or LoRa32, a
Heltec LoRa32, a Cheap Yellow Display, or any other ESP32 board. No PC needed. It can flash:

- **A `.bin` file you have**, from `~/Firmware` or `~/Downloads` (copy one over, or download it
  with Browser).
- **Firmware from LauncherHub**, the community catalog that
  [M5Launcher](https://github.com/bmorcelli/Launcher) uses: about 400 firmwares for the
  Cardputer alone (Bruce, NEMO, UIFlow 2, MicroHydra, games, tools), most downloaded first, with
  every version.
- **M5Launcher itself**, the newest release from
  [its GitHub page](https://github.com/bmorcelli/Launcher/releases). With M5Launcher on a board,
  the board can then install firmware from its SD card or over Wi-Fi by itself.
- **Meshtastic**, for any of the 75 or so ESP32 boards [Meshtastic](https://meshtastic.org)
  builds for (Heltec, LilyGO, RAK, Seeed, M5Stack's Cardputer Mesh Kit and more), stable or
  alpha, straight from Meshtastic's own release server. It's written the way Meshtastic's
  [web flasher](https://flasher.meshtastic.org) does a fresh install.
- **RNode firmware for [Reticulum](https://reticulum.network)**, for the 11 ESP32 boards its
  installer knows (Heltec LoRa32 v2, v3 and v4, LilyGO T-Beam, T-Beam Supreme, T-Deck, T3S3 and
  LoRa32, Seeed XIAO ESP32S3). ESP Flasher writes it, then sets the board up as an RNode for its
  radio band, as `rnodeconf --autoinstall` does. The board is then a LoRa radio for the
  [Reticulum](../reticulum/README.md) app (USB RNode), Sideband or NomadNet.

It also tells you what a board is (chip, flash size, MAC address), backs up a board's whole flash
to a file, and erases it.

## Using it

Plug the board in with a USB-C cable (or a USB-A cable and an OTG adapter), then open
**ESP Flasher**. The first row shows the board it found. Every screen is a list: arrow keys or
**1** to **9** pick a row, **Enter** opens it, **Esc** goes back. **Tab** opens the menu, and
**Ctrl** + the letter does a menu item straight away.

| Row on the first screen | What it does |
| --- | --- |
| The board (its USB name and port) | Board info. With more than one board plugged in, Left / Right picks which |
| Get firmware (LauncherHub) | Pick the kind of board, then a firmware, then a version. It's downloaded to `~/Firmware` and the Flash screen opens |
| Get M5Launcher (GitHub) | Pick the kind of board; M5Launcher's newest release for it is downloaded to `~/Firmware` |
| Get Meshtastic | Pick the board (type to filter), then a release. Its files are downloaded to `~/Firmware/Meshtastic-<board>-<version>/`, checked, and the Flash screen opens |
| Get RNode for Reticulum | Pick the board, then its radio band. The newest RNode firmware is downloaded to `~/Firmware/RNode-<board>-<version>/`, checked, and the Flash screen opens |
| Flash a file | The `.bin` files in `~/Firmware` and `~/Downloads`, newest first |
| Board info | Chip, flash size and MAC address, from esptool |
| Back up the board's flash | All of it, to `~/Firmware/backup-<chip>-<date>.bin` |
| Erase the board's flash | Empties it (asks first) |
| Speed (baud) | 115200 to 921600 (460800 to start). Lower it if flashing fails half-way |

| Key | Where | What it does |
| --- | --- | --- |
| Ctrl + R | First screen | Look for boards again |
| Ctrl + I, B, E | First screen | Board info, back up, erase |
| Typing | Firmware list, Meshtastic's boards | Filter what's shown |
| Ctrl + S | Firmware list | Search all of LauncherHub's firmware for that board |
| Ctrl + D | Flash a file | Delete the file (asks first) |
| Esc | While it works | Stop (flashing, erasing and backing up ask first: a board stopped half-way through flashing won't start until it's flashed again) |

### The Flash screen

Before anything is written, ESP Flasher reads the file and shows what it is:

- **Made for**: the chip the file was built for and the flash size it expects (from the
  firmware's own header), or "not an ESP32 image".
- **Write at**: where it goes. A full image (bootloader, partition table and app in one file,
  as LauncherHub, M5Burner and M5Launcher give them) goes at `0x0`. An app on its own (PlatformIO's
  `firmware.bin`) goes at `0x10000`. ESP Flasher picks it; Left / Right changes it.
- **Erase the board first**: off to start. Turn it on if the new firmware trips over what the old
  one saved.
- **Board**: what the board said, once you've asked for Board info. In red if the file is for
  another chip, or needs more flash than the board has.

**Flash it** asks once more, then writes the file, checks it and restarts the board.

### Meshtastic and RNode

These come in several files, so their Flash screen lists each file and where it's written, with
the chip they're for and how much flash they need. **Erase the board first** starts on here: it's a
fresh install, as Meshtastic's and RNode's own installers do it.

- **Meshtastic**: the factory image at `0x0`, then Meshtastic's OTA app and its file system at the
  offsets its manifest gives, after checking each file against the MD5 in that manifest. The
  board restarts into Meshtastic: set it up with the Meshtastic app on a phone. Boards marked
  "older" are ones Meshtastic no longer tests, at the end of the list.
- **RNode**: pick the band your board's radio is for (it's printed on the board or its box: 433
  MHz, or 868 / 915 / 923 MHz). The release's zip is checked against its SHA-256 and unpacked, the
  five files are written as `rnodeconf` writes them, then, once the board has started,
  `rnodeconf` writes its EEPROM (which board and band it is) and the firmware's checksum, without
  which an RNode won't run. When it says **Done**, plug the board into the Cardputer Zero and turn
  on **USB RNode** in [Reticulum](../reticulum/README.md).

### If it doesn't work

| It says | Do this |
| --- | --- |
| The board didn't answer | Put it in download mode: hold its BOOT button (**G0** on a Cardputer) while you plug it in, then try again |
| The port is in use | Close the board in Serial (Dev Tools), or any other program using it |
| No permission to use the port | Your user needs to be in the `dialout` group (it is on ZeroOS) |
| It stops half-way | Lower the speed to 115200 and try again. The board starts again once a flash finishes |
| No board found | Try another cable: some USB-C cables only charge |
| The board has its RNode firmware, but didn't answer rnodeconf | Unplug it, plug it in again, then flash it again |
| Meshtastic has no build of that version for the board | Pick another release: not every board is in every release |

## Is the firmware safe?

ESP Flasher itself is open source and built in public CI, like every app here, and installed from
this repository's signed releases. **The firmware in LauncherHub's catalog is not ours.** It's made by other people and listed by LauncherHub and
M5Stack's M5Burner, and ESP Flasher downloads it unchanged from where they keep it
(M5Stack's M5Burner storage, or the author's GitHub releases). Flash what you trust, and read
the firmware's own page first. Some tools in the catalog are for testing your own devices and
networks only.

Meshtastic and RNode firmware isn't ours either, but it comes from the projects themselves:
Meshtastic from its release server (`release.meshtastic.org`, the files its web flasher uses),
checked against the MD5s in Meshtastic's manifest; RNode firmware from
[Mark Qvist's GitHub releases](https://github.com/markqvist/RNode_Firmware/releases), checked
against the SHA-256 in that release's `release.json`, as `rnodeconf` checks it. Both are open
source. Use the band and power that are legal where you are.

A firmware only changes the board you flash. It can't reach the Cardputer Zero. And a board can
always be flashed again: if something goes wrong, put it in download mode and flash something
else, or the back-up you made.

## Where it keeps things

| Folder or file | What's in it |
| --- | --- |
| `~/Firmware/` | Downloaded firmware (`<name>-<version>.bin`, `Launcher-<board>.bin`) and back-ups. A download goes to `<file>.part` first, so a cut-off download never looks like firmware |
| `~/Firmware/Meshtastic-<board>-<version>/` | A Meshtastic release's files for one board, and its manifest. Delete the folder in Files to download it again |
| `~/Firmware/RNode-<board>-<version>/` | An RNode release's zip for one board, unpacked |
| `~/.config/zeroos/flasher` | The kinds of board you picked last (for LauncherHub, Meshtastic and RNode), and the speed |
| `~/.cache/zeroos/flasher/` | LauncherHub's, Meshtastic's and RNode's last answers. Safe to delete |

## How it works

- **esptool** does the flashing: Espressif's own tool, version 4.7.0. The package carries
  upstream's copy (`/usr/lib/zeroos/flasher/esptool`, fetched from PyPI and checked against its
  SHA-256 by `prepare.sh`) and runs it with Debian's `python3-serial` and `python3-intelhex`.
  Debian's own esptool package is built without the "flasher stub" for the ESP32, ESP32-S2 and
  ESP32-S3 (its README.Debian says why), and without it erasing, reading back and fast writes
  don't work on those chips. If the bundled copy is missing, an `esptool` on your `PATH` is used.
- The commands are esptool's own, so you can run the same in the Terminal:
  `flash_id` (Board info), `write_flash [--erase-all] <offset> <file>`, `read_flash 0 ALL <file>`
  and `erase_flash`, each with `--port` and `--baud`.
- **The catalog** comes from LauncherHub's API (`api.launcherhub.net/firmwares`), the same one
  M5Launcher reads on the board: a list per kind of board, 100 at a time, and each firmware's
  versions with the address of its file. Requests and downloads go through curl. LilyGO boards
  with no LauncherHub category of their own (the T-Display S3s, the T-Deck Plus, the T-Dongle C5)
  are only offered for M5Launcher.
- **Meshtastic**: its boards from `api.meshtastic.org/resource/deviceHardware` (the ESP32 ones),
  its releases from `api.meshtastic.org/github/firmware/list`, and each board's manifest,
  `firmware-<board>-<version>.mt.json`, from `release.meshtastic.org/<version>/`. The manifest
  names the files and the partition table; what's written where follows Meshtastic's web flasher
  (its "clean install"), found by partition name or type, since the first ESP32's tables call the
  second app partition `flashApp`. One `esptool write_flash` writes them all.
- **RNode**: the boards, their product and model codes per band, the esptool options and the
  offsets are rnodeconf's (`RNS/Utilities/rnodeconf.py` in Reticulum 1.6.2). The firmware is
  `rnode_firmware_<board>.zip` from the newest release, found through its `release.json`. After
  flashing, ESP Flasher waits 7 seconds for the board to start (as rnodeconf does), then runs
  `rnodeconf <port> -r --product <code> --model <code> --hwrev 1` and
  `rnodeconf <port> -H <checksum>`, the checksum being the SHA-256 the app image carries at its
  end. rnodeconf exits with 0 even when it fails, so ESP Flasher reads what it says. The package
  carries Reticulum's `RNS` package for rnodeconf (the same pinned wheel as the Reticulum app,
  checked by `prepare.sh`); it needs Debian's `python3-cryptography` too.
- **What a file is** comes from its first 36 KB: an ESP32 image header (`0xE9`) gives the chip
  and flash size, and a partition table at `0x8000` means a full image. esptool names the first
  ESP32 by its package (`ESP32-D0WD-V3`, `ESP32-PICO-D4`); ESP Flasher compares chip families.
  `esp.cpp` has this, the catalog, Meshtastic and RNode parsing and the reading of esptool's and
  rnodeconf's output, with no screen; `tests/flasher_test.cpp` tests it, with answers taken from
  each service.
- In the simulator and the [browser emulator](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/)
  there's a pretend ESP32-S3 board and short pretend catalogs (LauncherHub, Meshtastic, RNode):
  nothing is downloaded or flashed.

## To confirm on hardware

ESP Flasher has been built, tested and run in the simulator, not yet with a board plugged into a
Cardputer Zero. Still to check:

- Flashing an original Cardputer and a Cardputer ADV (ESP32-S3 over native USB, `ttyACM0`)
  without pressing G0: esptool resets them into download mode itself.
- An M5StickC Plus2 or a CYD (a USB-serial chip, `ttyUSB0`) at 460800 and 921600 baud.
- A full back-up and erase of an ESP32-S3 with the bundled esptool.
- That the Cardputer Zero's USB-C port powers a board on its own.
- Meshtastic on a Heltec V3 (ESP32-S3) and a T-Beam (ESP32, the `flashApp` layout), then paired
  with the Meshtastic app.
- RNode on a Heltec V3 and a LilyGO LoRa32 v2.1: flashed, set up by rnodeconf, and used by
  Reticulum as a USB RNode.
