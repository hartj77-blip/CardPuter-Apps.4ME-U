# Grove

The **Grove** app is for things plugged into a Grove port. Its first page lists them:

- **LED strip (NeoPixel)**: a WS2812 or SK6812 strip, such as M5Stack's Grove RGB LED strip: 10
  effects, any colour you mix, LEDs painted one by one, saved scenes, and timers.
- **Scroll unit**: M5Stack's [Unit Scroll](https://docs.m5stack.com/en/unit/UNIT-Scroll), a
  wheel you turn and push, as keys: Up/Down (or Left/Right, or the volume) and Enter. Its light
  shows the battery level.
- **Dual Button unit**: M5Stack's [Unit Dual Button](https://docs.m5stack.com/en/unit/dual_button),
  a red and a blue button, as keys: Esc (back) and Space, or any of a few others.

Power the Cardputer off before you plug anything into a Grove port. The ports aren't hot-swap.
The Cardputer Zero's own Grove port takes one of these at a time.

## LED strip

Install **Grove** from the Apps app, open it and choose **LED strip (NeoPixel)**.

| Key | What it does |
| --- | --- |
| Up / Down | Choose a row |
| Left / Right (or Enter) | Change it |
| Space (or Tab, then L) | Lights on or off |
| Esc | Back to the device list |

The bar along the bottom of the screen shows these keys, and Tab opens the menu.

- **Effect**: Solid, Breathe, Rainbow, Chase, Sparkle, Colour wipe, Theatre chase, Fire,
  Police lights, Gradient or Painted (see below).
- **Colour**: one of ten, or **Your colour** (mix it below). Every effect uses it except
  Rainbow, Fire and Painted.
- **Second colour**: Off, one of ten, or **Your colour 2**. Colour wipe fills the strip with
  the colour, then with this one. Police lights flash the first half in the colour and the
  second half in this one. Gradient blends from the colour at the first LED to this one at the
  last.
- **Brightness**: starts at 10%. NeoPixels are bright, and the Grove port's 5 V can't power a
  long strip at full white. The service also limits the whole strip to about 500 mA by dimming it.
- **Speed**: how fast the animations run.
- **LEDs**: how many LEDs the strip has, 1 to 144. M5Stack's Grove strips have 10, 15 or 20.
- **Mix your colours**, **Paint the LEDs**, **Scenes** and **Timers** open their own pages,
  described below. Esc comes back.

The row of dots at the top previews the effect. Changing any setting turns the lights on, so you
see what you picked. The strip **stays lit after you leave the app**. Open the app again and
press Space to turn it off. Your settings are kept for next time.

### Your colours

**Mix your colours** sets **Your colour** and **Your colour 2**. Each has a red, a green and a
blue row (0 to 255, in steps of 5), and **type a code** for six hex digits, like `ff8000` for
orange. Changing one makes the strip use it.

### Painting LEDs one by one

**Paint the LEDs** shows the strip as squares, starting from what it shows now. The one with the
white border is the LED you're painting.

| Key | What it does |
| --- | --- |
| Left / Right (or `,` and `.`) | Choose an LED |
| 1 to 9, 0 | Paint it one of the ten colours (the numbered swatches) and move to the next |
| C | Paint it your colour |
| X (or Backspace) | Turn it off |
| F | Fill the whole strip with this LED's colour |
| Space | Lights on or off |

The Effect row then says **Painted**, and the strip keeps your picture.

### Scenes

A scene is a whole look saved under a name: the effect, both colours, brightness, speed, the
number of LEDs and any painted LEDs. In **Scenes**, **Save this look as a scene** asks for a
name. Saving with a name that's already there replaces that scene. Enter on a scene lights it,
and Del deletes it. Scenes are kept in `~/.config/zeroos/grove-scenes.txt`.

### Timers

The service keeps the timers, so they work with the app closed.

- **Turn off after**: 5 minutes to 12 hours, then the strip goes off. It turns the strip on if
  it was off.
- **Turn on every day at** and **Turn off every day at**: a time of day, in steps of 15 minutes.
  It turns on with the look it had when it was last lit.

The status line says how long is left. The daily times are kept across restarts. If you set a
daily on time, the service keeps running in the background (a small program that sleeps most of
the time), and it starts at boot to keep the time.

### From a script or the Terminal

The service listens on `/run/zeroos-grove-ledd.sock`. Users in the `gpio` group, which includes
`pi`, can use it. Send it one line at a time, and each line gets a one-line reply:

```bash
echo "set effect=rainbow brightness=20 count=15" | socat - UNIX-CONNECT:/run/zeroos-grove-ledd.sock
```

```bash
echo "set effect=pixels pixels=ff0000,00ff00,0000ff" | socat - UNIX-CONNECT:/run/zeroos-grove-ledd.sock
```

```bash
echo "set effect=gradient color=ff0000 color2=0000ff" | socat - UNIX-CONNECT:/run/zeroos-grove-ledd.sock
```

```bash
echo "set timer=30m on_at=19:00 off_at=23:30" | socat - UNIX-CONNECT:/run/zeroos-grove-ledd.sock
```

```bash
echo off | socat - UNIX-CONNECT:/run/zeroos-grove-ledd.sock
```

| Command | What it does |
| --- | --- |
| `set key=value ...` | Change any of: `effect` (off, solid, breathe, rainbow, chase, sparkle, wipe, theater, fire, police, gradient, pixels), `color` and `color2` (hex, like `ff8000`), `brightness` (1 to 100), `speed` (1 to 10), `count` (1 to 144), `pixels` (hex colours separated by commas, for `effect=pixels`), `timer` (`90s`, `15m` or `2h`, up to a day; `off` cancels), `on_at` and `off_at` (a daily time like `19:30`; `off` cancels) |
| `on` | Light the strip with the last look it had |
| `off` | Turn the strip off (and cancel `timer`) |
| `status` | Show the settings and timers (`timer` is the seconds left), then `hardware=on`, `off` or `error`, with `error=<why>` |

`socat` isn't installed by default. Install it with `sudo apt install socat`, or use Python's
`socket` module.

### Using GPS and the LED strip

The LED strip and a Grove GPS use the same two pins, so only one can be plugged in at a time.
While the strip is lit, the Grove pins aren't a UART. Two seconds after the strip is turned off,
the service gives the pins back to the UART, so the GPS in Maps works again.

Maps and Mesh turn the 5 V supplies off when you leave them. While the strip is lit, the
service turns the Grove port's back on within two seconds, so the strip comes back by itself.

### With the Cap LoRa-1262

The strip can't go in the cap's own Grove port. That port is I2C, on GPIO 2 and 3, the bus the
keyboard, the audio chip, the clock and the 5 V switches share. Strip data there would upset
them all, and SMI can't drive those pins anyway. In that port the strip only gets power (when
the cap is on) and the I2C traffic, which lights a few LEDs at random. Plug the strip into the
Cardputer's own Grove port.

The cap's GPS sends on GPIO 15, the same pin as the strip's data wire. The service only turns on
the Grove port's 5 V, not the EXT header's that powers the cap. With Mesh or a GPS track
running, the cap is on, and its GPS and the strip both drive GPIO 15: the strip may glitch and
the GPS fixes stop while it's lit.

## Scroll unit

Plug the Scroll into the Cap LoRa-1262's Grove port (or into the Zero's own Grove port, see
below). Open **Grove**, choose **Scroll unit (wheel)** and set **Use the Scroll** to On. The
status line says **Found** when the service sees it. From then on, in every app:

| On the Scroll | Types (the default) | Or |
| --- | --- | --- |
| Turn the wheel | Up and Down (clockwise is Down, as a list scrolls) | Left and Right, or the volume (clockwise is louder) |
| Push the wheel | Enter | Esc, Space, Tab, Backspace or nothing |

| Row | What it does |
| --- | --- |
| **Use the Scroll** | On or off. Off by default, because in use it keeps the cap (or the port) powered |
| **Plugged into** | **LoRa cap's port** (the default) or **Zero's own port** |
| **Wheel turns** | Up / Down, Left / Right or Volume |
| **Direction** | Normal or Reversed |
| **Wheel push** | The key the push types |
| **Its light** | **Battery level**: green, yellow below 50%, orange below 25%, red below 10%, blue while charging. Or **Off** |

The settings are kept, and the Scroll works again after a restart without opening the app.

The cap's Grove port is I2C, on the same bus as the keyboard and the Zero's other parts; the
Scroll is made for that (address 0x40). The cap needs its 5 V on: while the Scroll is in use,
the service switches the EXT header's 5 V (`ext_5v_out`) on and keeps it on, even after Maps
or Mesh would turn it off. That also powers the cap's GPS and radio, which uses some battery.
Turn **Use the Scroll** off when you don't need it.

In the Zero's own Grove port, the service switches the port to I2C (`grove_fun`) and its 5 V on.
The LED strip and the Dual Button can't be in that port at the same time. While one of them
has the port, the Scroll's page says so and waits.

## Dual Button unit

Plug the Dual Button into the **Zero's own Grove port, never the LoRa cap's**: its buttons
would hold the cap's I2C wires down and stop the keyboard. Open **Grove**, choose **Dual Button
unit** and set **Use the Dual Button** to On. The status line says **Ready**.

| Button | Types (the default) | Or |
| --- | --- | --- |
| Red (yellow wire, GPIO 14) | Esc (back) | Enter, Space, Tab, Backspace or nothing |
| Blue (white wire, GPIO 15) | Space | Enter, Esc, Tab (the menu), Backspace or nothing |

The buttons use the Grove port's UART pins, so they're off by default, and while they're on,
a Grove GPS or the LED strip can't use the port. Turn **Use the Dual Button** off and the pins
go back to the UART.

With the Cap LoRa-1262 on (Maps, Mesh, or the Scroll in the cap's port), the cap's GPS also
sends on GPIO 15, the blue button's wire. The service sees a wire that keeps changing, ignores
it, and the page says so. Use the Dual Button with the cap off or taken off.

### Controls from a script or the Terminal

The service listens on `/run/zeroos-grove-inputd.sock`, for users in the `gpio` group, like the
strip's:

```bash
echo "set scroll=on scroll_port=cap wheel=volume" | socat - UNIX-CONNECT:/run/zeroos-grove-inputd.sock
```

```bash
echo "set buttons=on red=esc blue=tab" | socat - UNIX-CONNECT:/run/zeroos-grove-inputd.sock
```

| Command | What it does |
| --- | --- |
| `set key=value ...` | Change any of: `scroll` and `buttons` (on, off), `scroll_port` (cap, grove), `wheel` (updown, leftright, volume), `flip` (on, off), `push`, `red` and `blue` (enter, esc, space, tab, backspace, none), `light` (battery, off) |
| `status` | Show the settings, then `scroll_unit=` (off, found, missing, error), `buttons_unit=` (off, ready, noisy, busy, error), `keyboard=` (on, off), the Scroll's `firmware=` when found, and `error=<why>` |

## How it works

The Grove port's signal pins are GPIO 14 and 15 (in its default UART mode; see
[the expansion guide](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/EXPANSION.md)). NeoPixels need exact timing: a 0 bit and a 1 bit differ by about
300 ns. The usual Raspberry Pi NeoPixel library only works on a PWM, PCM or SPI pin, and none of
those reach the Grove port. Timing the pin from a program doesn't work either, because Linux
interrupts it and the colours glitch.

GPIO 14 and 15 are also data lines 6 and 7 of the SoC's **SMI** (secondary memory interface), a
parallel bus that sends bytes at a fixed rate, fed by DMA. So:

| Piece | What |
| --- | --- |
| `zeroos-grove-ledd` | A small root service (`ledd/`). It maps the SMI, DMA, clock and GPIO registers through `/dev/mem`, and gets uncached memory for DMA from the VideoCore through `/dev/vcio`. Effects are drawn by the same code as the app's preview (`leds.h`). |
| Timing | SMI clock 125 MHz (PLLD / 4), 39 clocks = 312.5 ns per byte, 4 bytes per LED bit (1.25 µs). A 0 is high for 312 ns, a 1 for 625 ns. 300 µs low before and after each frame latches every WS2812 revision. Colours are sent green, red, blue. |
| Pins | Both GPIO 14 and 15 carry the signal, so the strip works whichever Grove wire its data is on. The pins' old function (the UART) is saved and restored when the strip turns off. `--pins 14` or `--pins 15` drives only one of them. |
| DMA | A channel nobody else is using, picked each time the strip lights: from 14 down, one of the channels Linux shares out (the device tree's `brcm,dma-channel-mask`; the others are the VideoCore firmware's) that is idle and either still untouched since boot or the one the service used last. The journal says which (`lit, on DMA channel N`). If another driver starts using it, the service lets it go and picks again. `--dma N` makes it use channel N. Before Grove 1.2.1 it always used channel 10, as rpi_ws281x does, and on the Cardputer Zero that one can be busy ("DMA channel 10 is busy"). |
| Start and stop | `zeroos-grove-ledd.socket` starts the service when someone connects, and it also starts at boot. With the strip off, it releases the pins after 2 s, and exits after a minute with no one connected, unless a daily on time is set. |
| State | The last look and the daily times, in `/var/lib/zeroos-grove-ledd/state` (one settings line), so `on` and `on_at` know what to show after a restart. |
| UART or I2C | GPIO 4 switches the Grove port between GPIO 14/15 (low, the default) and I2C1 (high). M5's device tree makes it an LED, `grove_fun`. The service sets it low while the strip is lit and puts it back afterwards. |
| 5 V | The Grove port's 5 V is `grove_5v_out` (on M5's IO expander) and the EXT header's is `ext_5v_out`. The service switches only `grove_5v_out` on when the strip lights (every `/sys/class/leds/*5v*` on an image without it), and checks every two seconds that it's still on. Before Grove 1.2.1 it, and the app, also switched on `ext_5v_out`, powering a Cap LoRa-1262 for nothing. |
| Memory | The DMA buffer is VideoCore memory mapped from `/dev/mem`. On the 64-bit OS that is device memory, where `memset` and unaligned writes stop the program with a bus error, so each frame is built in ordinary memory and copied in 32-bit words. Before Grove 1.2.0 the service wrote it with `memset`. |
| Without hardware | `zeroos-grove-ledd --dry-run --socket /tmp/s --state /tmp/state` prints frames instead of lighting a strip. `ZEROOS_LEDD_TIME=06:59:57` starts its clock at that time. `tests/ledd_check.sh` uses both in CI (ctest), to check the timers and daily times. |

### The controls service

| Piece | What |
| --- | --- |
| `zeroos-grove-inputd` | A small root service (`inputd/`). It types through a virtual keyboard, **ZeroOS Grove controls**, made with `/dev/uinput`. ZeroShell picks it up within two seconds, like a USB keyboard. It only exists while a unit is found. |
| Scroll | Read on I2C bus 1 (`/dev/i2c-1`), address 0x40, 50 times a second: the wheel's count (register 0x10, 16 bits), the button (0x20, 0 is pressed), and its light (0x30: index, red, green, blue). The registers are from M5Stack's [M5Unit-Scroll](https://github.com/m5stack/M5Unit-Scroll) library. It is looked for every two seconds until it answers, and again if it stops answering. Each step of the count is one key. |
| Dual Button | GPIO 14 and 15, read from the GPIO registers (`/dev/gpiomem`) 200 times a second, as inputs with pull-ups. M5's docs don't say whether a press pulls a wire high or low, so the level the wire has when the buttons are first read counts as up. A change counts after 20 ms; a wire that changes more than 40 times a second is ignored until it has been quiet for two seconds. When the buttons are turned off, the pins get their old function (the UART) back; the pull-ups stay, as a UART's wires idle high. If the LED strip lights, the buttons let the pins go and wait. |
| Start and stop | `zeroos-grove-inputd.socket` starts the service when someone connects, and it starts at boot. With both units off, it exits a minute after the last client goes. |
| State | The settings, in `/var/lib/zeroos-grove-inputd/state` (one line). |
| Without hardware | `zeroos-grove-inputd --dry-run --socket /tmp/s --state /tmp/state` only takes settings. `tests/inputd_check.sh` uses it in CI, and `tests/controls_test.cpp` checks the keys, the wheel's count and the buttons' debouncing. |

## To confirm on hardware

Tried on a real Cardputer Zero (December 2026), with M5Stack's Grove RGB LED strip in the Cap
LoRa-1262's Grove port: Grove 1.2.0 stopped at "DMA channel 10 is busy", because another driver
(probably the screen's) had that channel. 1.2.1 picks a free one by itself. Started with
`--dma 14`, the service ran without errors, but the strip was in the wrong port for it (see
"With the Cap LoRa-1262"): only a few LEDs lit, at random, from the I2C traffic on its wires. A
strip in the Cardputer's own Grove port hasn't been tried yet.

Still to check:

- **If the strip doesn't light**, check `journalctl -u zeroos-grove-ledd` and the
  `error=` part of `status`. A timeout means SMI or DMA didn't move data. A mailbox error means
  the VideoCore didn't hand out memory (`gpu_mem` is 32 MB on ZeroOS).
- **Which Grove wire is data:** M5's docs put GPIO 14 (UART TX) on the yellow wire and GPIO 15
  (RX) on the white one, and the service drives both, so either works. Which one M5Stack's
  strip uses is still to see.
- **3.3 V data into a 5 V strip.** Most WS2812B and SK6812 strips accept it. If the first LED
  flickers, lower the strip's supply or add a level shifter.
- **The DMA channel it picks** stays free. If the SD card or screen misbehaves while the
  strip runs, see which channel the journal names and try another with `--dma N`.
- **The 5 V budget** of the Grove port. The 500 mA limit is a guess (`--max-ma` changes it).

The Scroll and the Dual Button (Grove 1.3.0) haven't been tried on a Cardputer Zero yet. To see:

- **The Scroll is found** in the cap's port, with the cap's 5 V on. If not,
  `sudo i2cdetect -y 1` should show `40`, and `journalctl -u zeroos-grove-inputd` says more.
- **One click of the wheel is one key.** If each click types two, the wheel counts two steps
  per click; that will need a setting.
- **The Dual Button's idle level**, and that a press reads as one key down and up.
