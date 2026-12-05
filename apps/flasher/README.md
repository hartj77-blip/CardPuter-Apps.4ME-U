# ESP Flasher

ESP Flasher puts firmware on an ESP32 board plugged into the Cardputer Zero's USB-C port: an
original Cardputer or Cardputer ADV, an M5StickC, a Core2, a Cheap Yellow Display, or any other
ESP32 board. No PC needed. It can flash:

- **A `.bin` file you have**, from `~/Firmware` or `~/Downloads` (copy one over, or download it
  with Browser).
- **Firmware from LauncherHub**, the community catalog that
  [M5Launcher](https://github.com/bmorcelli/Launcher) uses: about 400 firmwares for the
  Cardputer alone (Bruce, NEMO, UIFlow 2, MicroHydra, games, tools), most downloaded first, with
  every version.
- **M5Launcher itself**, the newest release from
  [its GitHub page](https://github.com/bmorcelli/Launcher/releases). With M5Launcher on a board,
  the board can then install firmware from its SD card or over Wi-Fi by itself.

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
| Flash a file | The `.bin` files in `~/Firmware` and `~/Downloads`, newest first |
| Board info | Chip, flash size and MAC address, from esptool |
| Back up the board's flash | All of it, to `~/Firmware/backup-<chip>-<date>.bin` |
| Erase the board's flash | Empties it (asks first) |
| Speed (baud) | 115200 to 921600 (460800 to start). Lower it if flashing fails half-way |

| Key | Where | What it does |
| --- | --- | --- |
| Ctrl + R | First screen | Look for boards again |
| Ctrl + I, B, E | First screen | Board info, back up, erase |
| Typing | Firmware list | Filter what's shown |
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

### If it doesn't work

| It says | Do this |
| --- | --- |
| The board didn't answer | Put it in download mode: hold its BOOT button (**G0** on a Cardputer) while you plug it in, then try again |
| The port is in use | Close the board in Serial (Dev Tools), or any other program using it |
| No permission to use the port | Your user needs to be in the `dialout` group (it is on ZeroOS) |
| It stops half-way | Lower the speed to 115200 and try again. The board starts again once a flash finishes |
| No board found | Try another cable: some USB-C cables only charge |

## Is the firmware safe?

ESP Flasher itself is open source and built in public CI, like every app here. **The firmware in
LauncherHub's catalog is not ours.** It's made by other people and listed by LauncherHub and
M5Stack's M5Burner, and ESP Flasher downloads it unchanged from where they keep it
(M5Stack's M5Burner storage, or the author's GitHub releases). Flash what you trust, and read
the firmware's own page first. Some tools in the catalog are for testing your own devices and
networks only.

A firmware only changes the board you flash. It can't reach the Cardputer Zero. And a board can
always be flashed again: if something goes wrong, put it in download mode and flash something
else, or the back-up you made.

## Where it keeps things

| Folder or file | What's in it |
| --- | --- |
| `~/Firmware/` | Downloaded firmware (`<name>-<version>.bin`, `Launcher-<board>.bin`) and back-ups. A download goes to `<file>.part` first, so a cut-off download never looks like firmware |
| `~/.config/zeroos/flasher` | The kind of board you picked last, and the speed |
| `~/.cache/zeroos/flasher/` | LauncherHub's last answers. Safe to delete |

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
  versions with the address of its file. Requests and downloads go through curl.
- **What a file is** comes from its first 36 KB: an ESP32 image header (`0xE9`) gives the chip
  and flash size, and a partition table at `0x8000` means a full image. `esp.cpp` has this, the
  catalog parsing and the reading of esptool's output, with no screen; `tests/flasher_test.cpp`
  tests it.
- In the simulator and the [browser emulator](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/)
  there's a pretend ESP32-S3 board and a short pretend catalog: nothing is downloaded or flashed.

## To confirm on hardware

ESP Flasher has been built, tested and run in the simulator, not yet with a board plugged into a
Cardputer Zero. Still to check:

- Flashing an original Cardputer and a Cardputer ADV (ESP32-S3 over native USB, `ttyACM0`)
  without pressing G0: esptool resets them into download mode itself.
- An M5StickC Plus2 or a CYD (a USB-serial chip, `ttyUSB0`) at 460800 and 921600 baud.
- A full back-up and erase of an ESP32-S3 with the bundled esptool.
- That the Cardputer Zero's USB-C port powers a board on its own.
