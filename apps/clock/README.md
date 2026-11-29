# Clock

A watch dial with the time and date, a stopwatch with laps, and a timer that rings. Three tabs;
**Left** and **Right** switch between them.

The look is a museum-style watch: a black dial with no numerals, one gold dot at 12, slim silver
hands and a fine gold seconds hand. Gold is the only colour on the screen.

The time comes from the Cardputer Zero's battery-backed clock chip (RX8130CE), so it is right even
with no network; when the device is online, the system keeps it in step with internet time. The
time zone is the system's (Settings > Date & time, or `sudo timedatectl set-timezone Europe/London`).

The keys are in the soft-key bar along the bottom (a Control screen: letters are shortcuts), and
in the menu on **Tab**.

## Clock

The dial, and beside it the day, the time (seconds smaller), the date, the week of the year
(ISO 8601) and the time zone.

| Key | Does |
| --- | --- |
| H | 12-hour or 24-hour time. Remembered |

## Stopwatch

A ring that a silver arc sweeps once a minute, with the time inside it in minutes, seconds and
tenths (hours too, past an hour). Beside it, the laps, newest first: the lap's time, then the total.
While it runs, the lap under way is on top. The fastest lap is marked • in gold, the slowest –.

| Key | Does |
| --- | --- |
| Space or Enter | Start / stop |
| L | Lap |
| R | Reset the stopwatch and its laps |
| Up / Down | Scroll the laps |

It keeps running when you leave the app (▶ by its tab name), until you reset it or ZeroShell
restarts.

## Timer

Type the time, and the digits fill from the right as on a microwave: 5 0 0 is 5 minutes, 9 0 is
90 seconds, up to 99 h 59 m 59 s. Space starts it; with nothing typed, Space starts the last time
again (5 minutes at first). The ring empties as it runs, and the big type says when it will ring.

| Key | Does |
| --- | --- |
| 0 to 9 | Type the time (while setting it) |
| Backspace | Delete the last digit |
| Space or Enter | Start / pause / resume |
| + | Add a minute |
| R | Reset |

When it ends it beeps twice a second and says "Time's up": Space or Esc stops it, Enter runs the
same timer again. It keeps counting when you leave the app; if it ends while another app is open,
a message says so and it beeps for 10 seconds. With Clock open it beeps for a minute.

On the Timer tab, while you set the time, the number keys type digits, so **0** doesn't open the
key sheet there; Tab still opens the menu.

## Settings it keeps

In ZeroOS's settings file, `~/.config/zeroos/settings.conf`:

| Key | What |
| --- | --- |
| `clock.24h` | 1 for 24-hour time (the default), 0 for 12-hour |
| `clock.timer_s` | The last timer's length in seconds |

## How it works

`clock.cpp`. The dial is drawn with LVGL: circles for the bezel and face, a scale for the marks,
lines for the hands; the stopwatch and timer rings are LVGL arcs. The time is read with
`localtime_r()` ten times a second. The stopwatch and timer count LVGL's millisecond tick and live
outside the screen, so they carry on while the app is closed. A running timer has an LVGL timer of
its own that notices the end and rings, with `hal().beep()`. That plays through SoX's `play`, so
the package depends on `sox` (and `libsox-fmt-alsa`, its sound output).
