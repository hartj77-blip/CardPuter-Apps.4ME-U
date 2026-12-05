# DigiCam

**DigiCam** is the camera app on the full Cardputer Zero (the Lite has no
camera). It turns the Cardputer into a silver point-and-shoot digital camera from
the 2000s: a wide live LCD with on-screen icons, mode keys, the
blinking self-timer lamp, the orange date stamp, the menu with REC, MOVIE and
SETUP tabs, and the `DCIM/100DIGIC/IMG_0001.JPG` files cameras wrote. It shoots
photos up to 8 megapixels and movies with sound, plays them back, and still reads
QR codes (that is how a phone's hotspot joins in one key press).

It is ZeroShell's own code, open source like the rest of ZeroOS, built and
tested in public CI, and it arrives as a signed update through the **Apps** app.
It replaces M5Stack's CameraApp, which earlier versions of the Camera app
launched.

## Using it

Pick **DigiCam** on the home screen. The live view opens straight away, in the
mode you used last.

![DigiCam: the live view, a movie, the QR reader and the playback index](../../docs/digicam.png)

The screen is the back of the camera: the LCD on the left, and on the right the
ready lamp (green ready, orange while it writes the photo, red for the
self-timer and while recording) and the eight mode keys, kept to a slim column
so the LCD can be as wide as the screen allows. The picture is 16:9 and fills
the LCD; set **Aspect** to 4:3 in the menu for the taller frame, with black
sides.

| Key | Does |
| --- | --- |
| Enter or Space | Shutter (in MOVIE: start or stop recording) |
| W / T | Zoom out / in (digital zoom, up to 4x) |
| 1 to 8 | Pick a mode: 1 AUTO, 2 PORTRAIT, 3 LANDSCAPE, 4 NIGHT, 5 SPORTS, 6 MOVIE, 7 QR, 8 PLAYBACK (on the keys: AUTO, PORT, LAND, NITE, SPRT, CLIP, QR, PLAY) |
| D or / | Next mode (Shift + D or , the one before) |
| ; and . | Exposure compensation up and down, in thirds of a stop |
| F | Flash: Auto, On, Off |
| S | Self-timer: Off, 2 s, 10 s |
| I | On-screen icons on or off |
| M | Menu |
| P | Playback (P again goes back to shooting) |
| Q | QR codes |
| H | The quick guide card: every key |
| Esc | Back (cancel the self-timer, stop recording, leave DigiCam) |

The arrow keys (Fn + F, Z, X, C) work too: left and right change mode, up and
down change the exposure, and they move through the menu.

Pressing the shutter goes the way it did on those cameras: the focus brackets
turn green with a double beep, the shutter clicks, the LCD blinks dark (white
when the flash fires), the lamp blinks orange while the picture is processed and
written, and then the photo is shown for two seconds (the **Review** setting).

### Modes

| Mode | What it does |
| --- | --- |
| AUTO | Everything automatic |
| PORTRAIT | The background goes soft: the middle stays sharp and the picture blurs toward its edges, as a portrait lens does. Warmer, brighter skin, softer contrast |
| LANDSCAPE | Sharpened, with much more contrast and colour; the flash stays off |
| NIGHT | A stop brighter with the shadows lifted, the grain smoothed, and the sensor's long exposures; the flash stays off. Hold still |
| SPORTS | The sensor's short exposures, to freeze movement, with punchier contrast and some sharpening |

What each mode does to the picture shows in the live view too; the exposure
modes (NIGHT, SPORTS) only change the full-size photo, which `rpicam-still`
takes with them.
| MOVIE | Motion JPEG movies with sound: `MVI_0001.AVI` |
| QR | The QR code reader (below) |
| PLAYBACK | Your photos and movies |

### The menu (M)

Up and down (; and .) pick a line, left and right (, and /) change it, 1 to 3
jump to a tab, M or Esc closes the menu. The settings are kept in
`~/.config/zeroos/digicam.conf`.

| Tab | Setting | Choices |
| --- | --- | --- |
| REC | Image size | 16:9: 6M 3264 x 1836, **4M 2560 x 1440**, 2M 1920 x 1080, 1M 1280 x 720, 0.2M 640 x 360. 4:3: 8M 3264 x 2448, 5M 2560 x 1920, 3M 2048 x 1536, 1M 1280 x 960, VGA 640 x 480 |
| | Aspect | **16:9** (the sensor's full width, a strip off the top and bottom), 4:3 (the whole sensor) |
| | Quality | **Fine**, Normal |
| | White balance | **Auto**, Daylight, Cloudy, Tungsten, Fluorescent |
| | My colours | **Off**, Vivid, Neutral, Sepia, B&W, Retro |
| | Exposure | -2 to +2 in thirds of a stop (**0**) |
| | Flash | **Auto**, On, Off |
| | Self-timer | **Off**, 2 s, 10 s |
| | Date stamp | **Off**, Date, Date & time: burned into the photo in orange, bottom right |
| | Review | Off, **2 s**, 5 s |
| MOVIE | Movie size | 16:9: **320 x 180**, 640 x 360. 4:3: 320 x 240, 640 x 480 |
| | Sound | **On**, Off |
| SETUP | Beeps | **On**, Off |
| | Grid lines | **Off**, On |
| | Reset settings | Back to the ones in bold |

The Cardputer has no flash lamp, and its screen faces you, not the subject, so
the white flash on the LCD is only for fun. DigiCam's flash is a fill flash done
in processing: it lifts the shadows of the photo, as a small built-in flash did. On
Auto it fires when the scene is dark. The flash icon shows **!** when it will.

The top of the LCD shows the size, the quality and the number of photos that
still fit (`4M F [312]`), or in MOVIE the recording time left. The self-timer
blinks the keyboard's status lamp, once a second and then fast for the last two
seconds.

### Movies

Pick MOVIE (6), press Enter to start and Enter again to stop. The LCD shows
`REC` and the time; W and T zoom while it records. A movie is at most 30
minutes (or 1 GB). Movies are Motion JPEG in AVI with 16 kHz mono sound, the
format those cameras recorded, at about ten frames a second: they play in VLC,
mpv, QuickTime, Windows and most phones. While a movie records with sound,
music from Media stops (the microphone and the speaker are shared).

### Playback (8 or P)

The newest photo first.

| Key | Does |
| --- | --- |
| , and / (or the arrows) | The previous and next photo or movie |
| T | Magnify 2x, then 4x; the arrows move around; W goes back out |
| W | The index: nine at a time; T or Enter opens the one in the orange frame |
| Enter | Play a movie, with its sound; Enter pauses |
| Del or Backspace | Erase (it asks first) |
| Esc | Back out one step, then back to shooting |

Playback shows every JPEG and AVI under `~/Pictures/DCIM`, so the photos M5's
camera app took (in `DCIM/Camera`) are there too, unless they are progressive
JPEGs, which DigiCam can't show.

## Where the files go

Photos and movies are saved in `~/Pictures/DCIM/100DIGIC/` as `IMG_0001.JPG`,
`MVI_0002.AVI` and on, one count for both, a new folder (`101DIGIC`) after
9999: the layout cameras use (DCF), so a computer or phone that imports from
cameras knows it. The **Files** app sees them, and **Sync** can copy
`~/Pictures` to your other devices. Each photo carries Exif with the date and
time, the size, and "ZeroOS DigiCam" as the camera.

## QR codes

Pick QR (7) or press **Q**. (Tether's "scan its QR code" opens DigiCam here.) A
code in view is read at once, with a beep, and the picture freezes with the code
outlined in green.

The bar along the bottom then says what Enter does for that code; the menu on
**Tab** has the same actions, and **O** (Open on monitor) for a link.

| The code holds | **Enter** | **S** |
| --- | --- | --- |
| A Wi-Fi network (a phone's hotspot code, the label on a router) | Joins it. No typing the password on 46 keys. | Saves the text |
| A link | Opens it in the browser on the monitor, when Dock mode is running | Saves the link |
| A Syncthing device ID (Syncthing on a phone shows its own as a QR code) | Adds that device to Sync | Saves the ID |
| Anything else | Saves the text | Saves the text |

**Esc** scans again. Saved text goes to `~/Notes/scans.txt`, one line each with
the date, so Sync copies it to your other devices.

To share a phone's hotspot this way: on Android, open the hotspot's settings and
tap the QR icon; then point the Cardputer at the phone.

## How it works

| Piece | What |
| --- | --- |
| Live view | `rpicam-vid` writes raw 640 x 480 frames to a pipe, ten a second (ZeroShell's camera stream, `hal().scan_frame`). DigiCam processes each one the way the photo will be and draws it on the 264 x 148 LCD. |
| Photos | The stream lets go of the sensor and `rpicam-still` takes one raw YUV frame at the size picked, with the digital zoom as its crop (`--roi`) and the scene's exposure mode. DigiCam then processes it on a worker thread and writes the JPEG. If `rpicam-still` fails, the photo is saved from the live view at 640 x 480 and DigiCam says so. |
| Processing (`develop.cpp`) | Exposure compensation, white balance, scene and colour looks, fill flash, digital zoom and the date stamp, with tables, on YUV, then the scene's work on the whole picture (a radial blur for PORTRAIT, an unsharp mask for LANDSCAPE and SPORTS, smoothing for NIGHT). The live view and the photo go through the same code. |
| Which way up | The Cardputer Zero's camera is mounted upside down. A newer ZeroOS turns its camera stream 180 degrees for every app and sets `ZEROOS_CAMERA_ROTATION`; DigiCam passes that to `rpicam-still` as `--rotation`. On ZeroOS 0.9.9 and older, which don't, DigiCam turns the live view and movies itself and asks `rpicam-still` for `--rotation 180`. |
| JPEG (`jpeg.cpp`) | DigiCam's own baseline encoder (4:2:0, the example tables of the JPEG standard scaled by quality, an Exif block) and decoder, which can shrink by 2, 4 or 8 as it decodes, so an 8 MP photo shows quickly. |
| Movies (`avi.cpp`) | Each frame is processed and encoded as a JPEG as it arrives and written straight into the AVI. The sound comes from ZeroShell's recorder (`rec`, 16 kHz WAV in `~/Recordings`), read as it grows, interleaved with the frames, and the WAV is deleted when the movie stops. |
| QR codes | Every third frame's brightness plane goes to [quirc](https://github.com/dlbeer/quirc) (ISC licence, built into ZeroShell). |
| Power | The sensor is off while the screen is off, and when you leave. The screen stays on while a movie records or plays. |
| Simulator | ZeroShell's pretend camera (a desk with a card carrying a real QR code), so CI takes photos and movies and reads codes end to end. |

`apps/camera/tests/camera_test.cpp` checks the JPEG encoder and decoder (and
that Pillow reads the files and their Exif), the AVI writer and reader (and that
ffprobe counts the frames), and the processing.

## If it says...

- **No camera found**: no sensor answered at boot. That is normal on the Lite.
  On the full model, check the camera's ribbon cable. Playback still works.
- **Saved at 640 x 360 (or 640 x 480): the full-size shot failed**: `rpicam-still` couldn't
  take the photo; the live view's frame was saved instead.
- **CARD FULL**: under 64 MB is free. Erase something in playback or in Files.

## Limits

- First tried on a device in 2.0.0's testing: the picture was upside down, now turned. Still to confirm there: that `rpicam-still --encoding
  yuv420` writes unpadded frames at each size (DigiCam also accepts padded rows),
  how long a photo takes at 8M on the Cardputer's processor (PORTRAIT's blur
  adds to it), that full-size photos come out the right way up, the frame rate of 640 x 480
  movies, and how well the sound lines up with the picture (the recorder starts a
  moment after the first frame).
- Focus is fixed (the lens is fixed-focus); the brackets and beeps are the
  ritual, not autofocus.
- No real flash: the flash is done in processing (above).
