# Car v2

**Car v2** gets your music into a car stereo, with whatever the car has, and
writes down what your navigation app says:

| Your car has | Use | What plays | Song names | Skip with |
| --- | --- | --- | --- | --- |
| An aux input (3.5 mm) | [Music from your phone](#music-from-your-phone) | Anything your phone plays: Spotify, Apple Music, the Jellyfin app, podcasts | On the Cardputer | Enter and the menu in Car v2, Fn + Q/W/E, or the phone |
| A USB socket | [USB stick mode](#usb-stick-mode) | Music files in `~/Music` on the Cardputer | On the car's screen | The car's own buttons |
| A USB socket that takes an iPod | [iPod mode](#ipod-mode) | Whatever plays on the Cardputer now: your phone's music passed on, Media, Jellyfin. Not every stereo accepts it | On the car's screen and the Cardputer | The car's play, pause and skip buttons |
| Bluetooth music | [Bluetooth](#bluetooth-to-a-car-speaker-or-headphones) | Anything Media or Jellyfin plays on the Cardputer, or your phone's music passed on | No | The car's buttons |

And with any of them: [Directions as text](#directions-as-text). When Waze,
Google Maps or Apple Maps on your phone speaks a direction ("In 500 feet,
turn left onto Main Street"), Car v2 writes it at the top of its screen, and
in iPod mode on the car's screen too, in the song's place for a few seconds.

![Car v2 showing a spoken direction at the top](../../docs/screens/car2.png)

**Car v2 and Car.** Car v2 is a second app beside **Car**, which stays as it
is: install either or both. Car v2 has what Car has except USB live sound
(iPod mode does the same without its delay, and shows the song names on the
car), and adds Directions as text. They share the one USB port, so only one
of them can have a USB mode on: see [Car v2 beside Car](#car-v2-beside-car).

The USB ways need **one cable**: it carries the music and charges the
Cardputer, with nothing in the aux socket, so there is no hum from the car's
wiring ([One cable](#one-cable-music-and-power)). Other apps carry on
meanwhile: open Maps and the music plays on.

None of this is CarPlay or Android Auto: those only accept a phone certified
by Apple or Google, and the Cardputer can't stand in for one.

## Contents

1. [Quick start](#quick-start)
2. [The screen](#the-screen)
3. [Keys](#keys)
4. [Music from your phone](#music-from-your-phone)
5. [Directions as text](#directions-as-text)
6. [One cable: music and power](#one-cable-music-and-power)
7. [USB stick mode](#usb-stick-mode)
8. [iPod mode](#ipod-mode)
9. [Bluetooth to a car, speaker or headphones](#bluetooth-to-a-car-speaker-or-headphones)
10. [Car v2 beside Car](#car-v2-beside-car)
11. [Power in the car](#power-in-the-car)
12. [Troubleshooting](#troubleshooting)
13. [How it works](#how-it-works)
14. [What has been checked on a device](#what-has-been-checked-on-a-device)
15. [Limits](#limits)

## Quick start

**Phone to aux** (the usual one):

1. Once: in **Car v2**, press Enter on **Add a phone**, then on the phone open
   Bluetooth, pick **cardputer** and accept.
2. In the car: a 3.5 mm cable from the Cardputer's headphone jack to the
   car's aux. Pick AUX on the stereo.
3. Play music on the phone. The song shows at the top of **Car v2**; Enter
   pauses, Fn + E skips.

**USB stick:**

1. Put your music in `~/Music` (Files, Sync, or over SSH).
2. Switch on the Cardputer's left side to **Slave**. In **Car v2**, Enter on
   **USB stick** and wait for **On**.
3. Cable from the right-hand USB-C port to the car's USB socket; pick USB
   on the stereo.

**USB iPod** (your phone's music, Media or Jellyfin, over the USB cable,
if the stereo takes an iPod):

1. Switch on the left side to **Slave**. In **Car v2**, Enter on **USB
   iPod** and wait for **On**.
2. Cable from the right-hand USB-C port to the car's USB socket; pick iPod
   (or USB) on the stereo.
3. Play something on the Cardputer, or on a phone paired with **Add a
   phone**. The song's name shows on the car.

**Directions as text:** in **Car v2**, Enter on **Directions** (it says
**On**). Then navigate with Waze or Google Maps on the phone, its voice
coming through the Cardputer (aux, iPod mode or a Bluetooth car).

## The screen

With your phone connected and playing:

```
 Car v2                                            06:15   * wifi 78%
+------------------------------------------------------------------+
| >  Cafe del Mar (Energy 52 Remix)                     1:01 / 3:35 |
|    Energy 52  .  John's iPhone                                    |
|====================------------------------------------------------|
 +------------------------------+  +-------------------------+
 | 1 [] John's iPhone        >  |  | John's iPhone           |
 | 2 <> USB stick          Off  |  | Enter  play, pause      |
 | 3 <> USB iPod           Off  |  | Ctrl+N  next            |
 | 4 /> Directions          On  |  | Ctrl+B  back            |
 +------------------------------+  +-------------------------+
 Enter Pause                                             Tab Menu
```

- **The now playing card** runs across the top while a phone is connected:
  - left: a green play mark while the music plays, a grey pause mark when it
    doesn't;
  - the song (cut short with "..." when it doesn't fit), and on the right
    how far in it is and how long it is;
  - under it the artist, the phone's name, and an arrow with where the
    music goes if that isn't the headphone jack: **USB** while iPod mode
    is on, or the Bluetooth car or speaker;
  - a thin green line along the bottom for how far in the song is. The
    clock and the line keep running between the phone's updates (every 2
    seconds). Phones that don't say how long a song is get no clock or
    line.
  - Connected but nothing playing: the phone's name and "Connected. Play
    music on the phone."
  - A direction just spoken (with [Directions as text](#directions-as-text)
    on): the direction across the whole card, on two lines if it needs
    them, for 12 seconds. Then the song again.
- **The list:**
  - the connected phone comes first, with a play or pause mark on the right
    (short, so its name has the room);
  - **USB stick** and **USB iPod**, each with Off, On, or In use (and USB
    stick a percentage while it copies). One is on at a time: turning one
    on turns the other off;
  - **Directions**, On or Off;
  - paired cars, speakers, headphones and phones (phones with a phone icon;
    connected ones say On in green), and devices the last scan found (new).
    Game controllers, keyboards and mice are left out: they are paired for
    other apps;
  - **Add a phone**, **Scan for devices** and **Let the car find me**.
- **The panel** on the right says what the row in focus is and what Enter
  does to it. The bar at the bottom names Enter's action too.

Without a phone the card is hidden and the list starts at the top (but
for a direction, which brings it back while it shows).

## Keys

| Key | What it does |
| --- | --- |
| Up, Down | Move through the list |
| Enter | On the phone: play or pause. On USB stick, USB iPod or Directions: on or off. On a device: connect, disconnect, or pair a new one. On the last three rows: what they say |
| Tab | The menu for the row in focus |
| Tab > N, or Ctrl + N | Next song on the phone |
| Tab > B, or Ctrl + B | Previous song (or the start of this one; the phone decides) |
| Tab > X | Disconnect the phone |
| Tab > D, or Del | Forget a paired device (asks first) |
| Typing | Narrows the list to rows with those letters |
| Fn + Q, W, E | Play/pause, previous, next, from anywhere, with Car v2 closed or the screen off (ZeroOS 0.8.0 or newer). They go to the phone while the Cardputer plays nothing of its own |
| Volume keys | The Cardputer's volume. The phone's volume and the car's knob work too |
| Esc | Back home. The music carries on, and so does Directions as text (shown again when you open Car v2, and on the car in iPod mode) |

## Music from your phone

For a car with an aux input but no Bluetooth music: the phone sends its
music to the Cardputer over Bluetooth, and the Cardputer plays it out of its
headphone jack into the aux, like a Bluetooth aux adapter, with the song on
its screen.

### Pair the phone once

1. In **Car v2**, press Enter on **Add a phone**. The Cardputer can be found as
   `cardputer` for 2 minutes.
2. On the phone, open the Bluetooth settings and pick **cardputer**. If both
   show a number, check it's the same and accept on the phone.
3. The phone appears in Car v2's list with a phone icon, and comes back by
   itself next time (the Cardputer trusts it).

If the phone doesn't list `cardputer` (some iPhones only list some kinds of
device): open the phone's Bluetooth settings so the phone can be found, and
use **Scan for devices** in Car v2 instead, then Enter on the phone.

### In the car

1. Plug a 3.5 mm cable from the Cardputer's headphone jack into the car's
   aux, and pick AUX on the stereo.
2. Turn the Cardputer's Bluetooth on if it's off (Ctrl + Space). The phone
   usually connects by itself; if not, Enter on its row in Car v2 connects it.
3. Play music on the phone, in any app. It comes out of the car's speakers.
4. Set the volume: the phone near full, then the car's knob. If it sounds
   quiet or distorted, try the Cardputer's volume keys.

### Calls

Calls stay on the phone. The Cardputer takes the phone's music but doesn't
offer to be its hands-free kit, so the phone rings and you talk on it as
usual (or on the car's own hands-free system, if it has one). The phone
pauses the music for the call and carries on after.

### Wi-Fi and Bluetooth

The Cardputer has one radio chip for both, and they take turns. Each time
Wi-Fi takes the radio, pieces of the music are lost and it skips: while
Wi-Fi searches for known networks, as it does every few seconds in a car,
and while it is connected too. So while the phone's music plays, Car v2 turns
Wi-Fi off, and turns it on again about half a minute after the music stops
or the phone goes. This works with Car v2 closed and the screen off.

- Connected Wi-Fi goes off too: the Cardputer is offline while the
  phone plays, and an SSH session to it ends.
- Turn Wi-Fi on yourself while the music plays and it stays on until the
  music stops.
- If the Cardputer restarts while Wi-Fi is off because of this, Wi-Fi comes
  back on.
- It runs only while a phone is connected (since Car v2 2.0.4). It starts
  when something connects over Bluetooth and ends about a minute after the
  phone goes, or if what connected wasn't a phone.
- **Close App** (Del on Car v2 in the Alt + Tab strip) stops it, and turns
  Wi-Fi back on if it was off for the music, until something connects over
  Bluetooth again. It turns **Directions** off too. Car v2's icon is in the
  status bar while Directions is on and, with ZeroOS 0.9.18 or newer, while
  this runs.
- To switch this off for good: `sudo systemctl disable --now zeroos-car2-wifi`.
- With Car installed too, only Car's own `zeroos-car-wifi` runs: two of them
  would undo each other when you turn Wi-Fi back on.

### A buffer for the music

While the phone's music plays, the Cardputer keeps about four times as much
of it in hand as it does for other sound (about 43 ms instead of 10), so a
moment's stall of the radio or the CPU doesn't make it skip. It means the
music starts a fraction of a second after you press play on the phone, which
you won't notice. Other sound (key clicks, games) isn't affected.

### Also

- If a Bluetooth car, speaker or headphones is connected as well, the
  phone's music goes there instead of the headphone jack (the card shows
  where), and that device's play and skip buttons reach the phone too
  (ZeroOS 0.8.0 or newer).
- The phone's music and the Cardputer's own (Media, Jellyfin, a video)
  never play at once (ZeroOS 0.8.4 or newer): whichever you start last
  plays, and the other pauses. Start music on the Cardputer and the phone
  pauses; press play on the phone and the Cardputer's music pauses, with
  "Paused: your phone is playing".
- While the Cardputer plays something of its own, Fn + Q/W/E and a car's
  buttons are for that, not the phone.
- A connected phone counts as connected for **Settings > Bluetooth
  auto-off**, so Bluetooth stays on while it is.
- With ZeroOS 0.7.2 or older, Fn + Q, W, E start the Cardputer's own music
  over the phone's; use Enter and the menu in Car v2, or the phone.

## Directions as text

Navigating with the phone, its voice comes through the Cardputer with the
music. With **Directions** on, Car v2 listens to that voice, and when it
hears a direction it writes it down:

- **At the top of Car v2**, across the now playing card, on two lines if it
  needs them, for 12 seconds: "In 500 feet, turn left onto Main Street",
  "Take exit 42 towards Springfield", "Police reported ahead". The text
  grows while the voice speaks, and is whole when it stops.
- **On the car's screen**, in [iPod mode](#ipod-mode): in the song's place
  for 10 seconds, made short for a stereo's narrow screen ("500ft: turn
  left onto Main St"). The artist and album stay. The stereo sees it as a
  new song, which is what makes it show it, so its clock starts again from
  0:00 for those 10 seconds, and again when the song comes back.

It works with any app that speaks its directions: Waze, Google Maps, Apple
Maps, and the Cardputer's own Maps app too. It hears what comes through the
Cardputer, whichever way the sound goes on to the car: the headphone jack
into the aux, iPod mode, or a Bluetooth car.

To use it:

1. In **Car v2**, Enter on **Directions**: it says **On**. It stays on
   until you turn it off, with Car v2 closed and after a restart. While
   it's off, nothing of it runs (since Car v2 2.0.3; before, its helper
   ran from boot and checked the switch every 2 seconds).
2. On the phone, let the navigation app speak through Bluetooth: Waze's
   sound settings, Google Maps' "Play voice over Bluetooth"; on an iPhone
   the voice follows the music.
3. Navigate as usual.

What to know:

- **Nothing leaves the Cardputer.** The speech recognizer
  ([Vosk](https://alphacephei.com/vosk/), with its small US English model)
  runs on the Cardputer itself, with no internet, which is just as well:
  Car v2 turns Wi-Fi off while the phone's music plays. Only the directions
  are kept, in `/run/zeroos-car2/direction`, which goes at a restart, and
  are written to the journal (`journalctl -u zeroos-car2-voice`). Nothing
  else it hears is kept or written anywhere.
- **English only**, and it is a guess: it can mishear a street name
  ("Oak Avenue" as "Okada You", with music loud under the voice), and it
  shows only what looks like a direction: a manoeuvre (turn, keep, exit,
  merge, continue...) with where (left, onto, 300 feet...), or a warning
  ("reported ahead"). Song lyrics and talk are left out.
- **The screen is the app's own, not the voice.** Keep an eye on the
  phone's map for anything that matters.
- **It costs battery and memory while sound plays.** The recognizer takes
  about 130 MB and one of the four processor cores while there is sound. It
  is loaded once sound has kept on for a moment (a click or a beep doesn't
  count) and let go after five minutes of quiet. With nothing playing, and
  Bluetooth off, nothing of it runs: not even the sound system. The
  music always comes first: if the Cardputer falls behind, the recognizer
  skips ahead, and a direction may be missed but is never shown late. When
  it starts (after a quiet spell), the first direction shows a few seconds
  after it is spoken; after that, as it is spoken.
- **Turning it off** stops it at once and clears the last direction.
- With Directions on, the sound system doesn't stop after a quiet minute as
  ZeroOS otherwise has it do (0.9.1 and newer): the recognizer keeps a
  stream open to listen.

## One cable: music and power

Charging from the car's USB socket while the sound goes through the aux
lead joins the car's wiring to itself in two places, and the stereo plays
the difference: a hum, or a whine that follows the engine. With the sound
on the USB cable too there is only one connection, and nothing to hum.

- **The cable** goes from the car's USB socket (the one the stereo plays
  sticks from, not a charge-only one) to the Cardputer's **right-hand USB-C
  port** (USB-C2). M5 says charging is through that port, "with the device on or off and
  in either USB Switch position", so the one cable also charges. How much a
  car's socket gives is another matter: see [Power in the car](#power-in-the-car).
- **The switch** on the left side must be on **Slave**. In Slave the USB-A
  port, the other USB-C port and Ethernet are off; that is how the board is
  wired. Set it back to **Host** to use them again.
- **Pick what plays:** [USB stick mode](#usb-stick-mode) for the files in
  `~/Music`, with the car as the player; or [iPod mode](#ipod-mode) for
  anything the Cardputer plays, on a stereo that takes an iPod.
- **Other apps carry on.** The modes run outside Car v2: press Esc and
  open Maps (or anything else), and the music plays on, also with
  the screen off. Maps' spoken directions come out of the car as well. The GPS on a Cap LoRa-1262 or the Grove port works in Slave; a USB
  GPS dongle doesn't, because the USB-A port is off.

Two other ways to be rid of the hum, with the aux lead kept: a ground loop
isolator in the lead (a small transformer, about the price of the lead), or
a car with Bluetooth music, which needs no lead at all.

## USB stick mode

The Cardputer shows up in the car as a USB stick holding a copy of
`~/Music`. The car is the player, so its screen shows the song names and all
its buttons work.

1. Set the **Host / Slave switch** on the left side of the Cardputer to
   **Slave**. In Slave the USB-A port, the other USB-C port and Ethernet are
   off; that is how the board is wired.
2. Open **Car v2** and press Enter on **USB stick**. The first time (and
   whenever `~/Music` has changed) it copies the music into a disk image:
   **Copying 43%**. Then it says **On**.
3. Plug the **right-hand USB-C port** into the car's USB socket. When the car
   has taken it up, the row says **In use**. Pick USB on the stereo and use
   the car's buttons.

Enter on the row again turns it off. Set the switch back to **Host** to use
USB devices and Ethernet again.

What the car sees is a read-only FAT32 stick called `MUSIC` with the same
folders as `~/Music`, files in name order. It is a copy
(`/var/lib/zeroos/car/music.img`), so it needs as much free space again as
the music takes, and the car can't change your files. Only music files are
copied: mp3, m4a, aac, wma, wav, flac, ogg, opus. An older stereo may only
play mp3 (and perhaps wma or aac) and skip the rest.

## iPod mode

Many stereos made before CarPlay took over have a USB socket that plays an
iPod: the iPod sends its sound down the cable as it plays, and the stereo's
buttons drive it. In iPod mode the Cardputer answers as an iPod would, so
whatever it plays reaches the car over the one cable as it plays, with its
name on the car's screen.

1. Set the switch on the left side to **Slave**.
2. Open **Car v2** and press Enter on **USB iPod**. It says **On**.
3. Plug the right-hand USB-C port into the car's USB socket and pick iPod
   (or USB) on the stereo. The row says **In use** when the car has taken
   the cable up.
4. Play music on the Cardputer, or on a phone paired with
   [Add a phone](#music-from-your-phone), or press play on the stereo:
   with nothing playing, that starts `~/Music` from the top. Everything
   the Cardputer plays goes to the car while the mode is on: the speaker,
   the headphone jack and a Bluetooth speaker are quiet until it is off.

Enter on the row again turns it off.

**What the stereo sees** is an iPod called Cardputer holding one song:
whatever the Cardputer is playing now, under its real title, artist and
album. Browse the stereo's music lists and that is the one song in each;
pick it and it plays. When the song changes, the stereo's screen changes
with it, and its clock runs.

**Not every stereo accepts it.** The Cardputer isn't an iPod and can't
prove it is one. Stereos that only check that an iPod answers play it;
stereos that ask the iPod to prove itself, and some that are simply
particular, say "unsupported" or show nothing. The project this mode is
built on keeps [reports of which stereos work](https://github.com/oandrew/ipod-gadget/issues).
If yours doesn't, the first **Car** app's USB live sound plays anything the
Cardputer plays on any stereo that plays a stick, a few seconds late; or
use [USB stick mode](#usb-stick-mode) for your files.

What to expect:

- **The car's buttons work:** play, pause, next and previous reach whatever
  is playing, like a Bluetooth car's buttons.
- **The car's screen** shows the song, its artist and album, and the time:
  from the phone, all of them as the phone sends them; from the Cardputer's
  own player, the file's name (Jellyfin shows "Cardputer"). Some stereos
  only ask once per song, which is all they need. With
  [Directions as text](#directions-as-text) on, a direction takes the
  song's place for 10 seconds.
- **Volume:** the Cardputer's volume keys set how loud the sound is sent.
  Leave it at 100% and use the car's knob.
- **It needs the kernel ZeroOS shipped with** (6.18.39): the driver in the
  package is built for that one. ZeroOS keeps its kernel, so this only
  matters if you changed it; the row then says **Failed**, "iPod mode isn't
  built for this kernel".

For a stereo that doesn't see the iPod at all, there are three things
to try, as lines in `/etc/zeroos/car2-ipod.conf` (turn the mode off and on
after a change; without that file Car v2 uses Car's
`/etc/zeroos/car-ipod.conf`, if you made one):

```
SWAP_CONFIGS=1
ONLY_IPOD=1
PRODUCT_ID=0x1261
```

A real iPod offers the car two faces, a plain storage one first and the
iPod one second. `SWAP_CONFIGS=1` puts the iPod one first, for a stereo that
only looks at the first; `ONLY_IPOD=1` leaves the storage one out.
`PRODUCT_ID` says which iPod or iPhone to be (four hex digits; the driver's
[list](https://github.com/oandrew/ipod-gadget/blob/master/doc/apple-usb.ids)
has them), for a stereo that only knows some.

## Bluetooth to a car, speaker or headphones

For a car with Bluetooth music, or a speaker or headphones: the Cardputer is
the player and sends the sound to it.

- **Scan for devices**: put the car, speaker or headphones in pairing mode,
  then scan (8 seconds). Press Enter on it in the list to pair and connect.
- **Let the car find me**: for cars that search for a phone from their own
  screen. The Cardputer is visible as `cardputer` for 2 minutes; pick it on
  the car's screen. Only the first device that pairs is kept (and trusted to
  reconnect by itself); the Cardputer then hides again at once.
- Enter on a paired device connects or disconnects it. **Tab > D** (or
  **Del**) forgets it, after asking.

Pairing is only possible while you pair: when you pick a device to pair, the
Cardputer accepts pairing for that device alone until it has connected, and
unpairs anything else that pairs in that time. It is never visible to others
except during **Let the car find me** and **Add a phone**.

Once connected, sound from Media and Jellyfin goes to that device, and its
play, pause, next and previous buttons drive the play queue, also with the
screen off. Pressing play with nothing queued starts `~/Music` from the top.

A paired car reconnects by itself when it starts, as long as the Cardputer's
Bluetooth is on. **Settings > Bluetooth auto-off** turns Bluetooth off after
a while with nothing connected, so set it to **Never** if the Cardputer lives
in the car.

## Car v2 beside Car

Car v2 installs beside the first **Car** app and changes nothing of it:
each has its own programs, services and settings (Car v2's have `car2` in
their names). Car stays as it is, USB live sound included.

- **One USB port.** Only one of them can have a USB mode on. Turning one
  on in Car v2 turns Car's off first. Car doesn't know about Car v2, so
  turn Car v2's off before you use Car's (Enter on its row in Car v2): Car
  then says "the USB device port is busy", or its iPod mode fails.
- **The phone and Bluetooth** are the system's, not the app's: a phone
  paired in one is paired in both, and both show it.
- **Wi-Fi off while the phone plays:** Car's helper does it while it runs,
  and Car v2's stands aside.
- **USB stick mode** makes its own copy of `~/Music`
  (`/var/lib/zeroos/car2/music.img`), as Car does (`/var/lib/zeroos/car`):
  with both used, the music takes the space three times over. Remove the
  one you don't use, or delete its image.
- **Directions as text** is Car v2's only, and works whichever app plays
  the music, except Car's iPod mode and USB live sound, whose sound Car v2
  can't hear.

## Power in the car

A car's USB socket often gives only 0.5 A (2.5 W), about what the Cardputer
uses when idle, so on the car's own socket it may hold its charge rather
than gain any, and with the screen on and Directions as text listening it
may slowly lose some. M5 recommends 5 V at 2 A, which a 12 V socket charger
gives; but a charger carries no music, so with one of those the sound has to
go by aux (and may hum) or Bluetooth.

M5 says charging is through USB-C2, the right-hand port, which is also the
port the USB modes use, and that it works in either switch position. That
the battery really gains charge with the switch on Slave and a car on the
other end is still to check on a device: watch **Settings > Battery &
power**, which shows the current going in or out.

## Troubleshooting

| What happens | Try |
| --- | --- |
| The phone is connected and its song shows, but nothing plays | BlueALSA, a second Bluetooth audio program in the base system, may have taken the music. Car 1.2.2 and ZeroOS 0.8.1 turn it off; on an older one, in the Terminal: `sudo systemctl disable --now bluealsa-aplay bluealsa`, then `systemctl --user restart wireplumber`, then disconnect and connect the phone. |
| Still nothing | Restart the Cardputer once (it loads Car's sound settings), and check the phone's audio output is set to cardputer (iPhone: Control Center; Android: Bluetooth > cardputer > Media audio on). |
| The music skips | Check Wi-Fi is off (Ctrl + Space): Car turns it off by itself while the phone's music plays (before Car 1.5.1, only when Wi-Fi wasn't connected), and it stays on if you turned it on yourself during the music. Keep the phone near the Cardputer. |
| The phone doesn't list `cardputer` | Use **Scan for devices** in Car v2 with the phone's Bluetooth settings open. |
| The phone doesn't reconnect | Enter on its row in Car v2. Check Bluetooth is on (Ctrl + Space). |
| "It has forgotten this Cardputer. Pair it again" | The phone or car no longer has the pairing (it was forgotten there, or the phone was reset), so it refuses every connection. ZeroOS 0.9.12 and newer say so and forget it on the Cardputer too. On the phone, forget `cardputer` if it is still listed, then pair again with **Add a phone**. On an older ZeroOS it shows as "Paired, but it didn't connect": forget it in Car (Tab > D), then pair again. |
| "Can't reach it. Is its Bluetooth on, and is it nearby?" | The phone or car didn't answer. Turn its Bluetooth on, bring it closer, and press Enter on its row again. |
| No song name, or no clock | Some apps and phones don't send them. The music still plays and the keys still work. |
| Fn + Q, W, E start other music | Update ZeroOS to 0.8.0 or newer. Until then, use Enter and the menu in Car v2. |
| The car doesn't see the USB stick | The switch must be on **Slave** and the cable in the right-hand USB-C port. Older stereos may want mp3 only, or a smaller stick. |
| It hums or buzzes on aux | A ground loop from charging off the car. Use [one cable](#one-cable-music-and-power) for both (USB stick mode or iPod mode), or put a ground loop isolator in the aux lead. |
| No sound from the Cardputer's speaker | iPod mode is on: everything goes to the car. Turn it off in Car v2. |
| USB iPod: the car says "unsupported", or nothing happens | Try the three settings in [iPod mode](#ipod-mode), one at a time. If none helps, this stereo wants a real iPod: use USB stick mode, or the aux. `journalctl -u zeroos-car2-ipod` shows what the car asked and where it stopped; it helps a report. |
| USB iPod: **In use**, the car shows an iPod, but no sound | Update Car v2 to 2.0.1 or later: before it the sound could stop for good moments after it started, with the song still showing and its clock running (the driver gave up each sound packet the car was late to collect, and had four). Then check something is playing and the volume isn't at 0, and turn the mode off and on with the cable in. If it is still silent, `journalctl -u zeroos-car2-ipod -b` says what the sound did (its lines start with `sound:`) and what the stereo asked. |
| USB iPod: **Failed** | The panel says why. "isn't built for this kernel": the kernel was changed from the one ZeroOS shipped. "no USB device port": the switch isn't on Slave. |
| Directions: nothing shows | Check **Directions** says On, and that the navigation app speaks through the Cardputer: its voice must come with the music (in Google Maps and Waze, voice on, and the sound over Bluetooth, not the phone's speaker). Only English, and only spoken directions; a phone call or a song's words are left out. `journalctl -u zeroos-car2-voice` shows what it is listening to and every direction it wrote. |
| Directions: a word is wrong | The recognizer hears it under the music, so street names in particular can come out wrong. Turning the music down helps. |
| Directions: On, but nothing is ever heard | `systemctl status zeroos-car2-voice` should say running; `journalctl -u zeroos-car2-voice` says why not ("the recognizer isn't installed": install Car v2 again). |
| Car and Car v2 both installed, and one of them stopped working | Only one of them can use the USB port at a time: turning a USB mode on in Car v2 stops Car's. Turn it on again in the one you want. |

To see what the Cardputer's sound system is doing, in the Terminal:
`wpctl status` lists the phone under **Sources** when it is connected for
music, and a stream while music plays.

## How it works

| Piece | What it does |
| --- | --- |
| The Car v2 app (`car2.cpp`) | The screen: a ZeroOS List with the panel on the right and, while a phone is connected or a direction is showing, the now playing card. It polls the phone every 2 seconds while open, the USB stick every second, and the device list every 5 seconds. |
| A phone's music | PipeWire receives it (the A2DP sink role) and plays it on the default output, as any other sound: the headphone jack, or a connected Bluetooth car. The phone's player (AVRCP) is an `org.bluez.MediaPlayer1` object under its device; Car reads the song, its length and position, and sends play, pause and skip with `busctl` (`phone_player.h`, tested by `tests/phone_player_test.cpp`). A device counts as a phone when `bluetoothctl info` lists an Audio Source or the phone icon. On ZeroOS 0.8.0 and newer, ZeroShell sends Fn + Q, W, E and a Bluetooth car's buttons to that player too, while it plays nothing itself. |
| `60-zeroos-car2.conf` (WirePlumber) | Bluetooth audio without a login: ZeroShell runs as a service, and WirePlumber otherwise only starts Bluetooth audio for an active login (`monitor.bluez.seat-monitoring`). The Bluetooth roles without `hfp_hf`, so a phone isn't offered a hands-free kit and calls stay on it. And the bigger buffer: while a phone's music plays, PipeWire runs in 2048-sample steps instead of 512 (`node.force-quantum` on `bluez_input.*` nodes). Car v2 restarts WirePlumber once when it opens after an install or update, so the settings apply without a restart. |
| BlueALSA off | The base system also runs BlueALSA (`bluealsa`, `bluealsa-aplay`). It took a phone's music before PipeWire could and then couldn't play it (`bluealsa-aplay` runs as root and can't reach the user's PipeWire: "Host is down"). Installing Car turns both services off; ZeroOS 0.8.1 and newer do too. |
| `zeroos-car2-wifi.service` | Started by udev when a Bluetooth connection opens (`files/90-zeroos-car2-wifi.rules`: the kernel adds `hci0:<number>` under `/sys/class/bluetooth`), and skipped with nothing connected, after `systemctl disable`, or where Car's own `zeroos-car-wifi.service` is enabled (`ExecCondition=`, `car2-wifi wanted`). It ends by itself after 12 checks without a phone connected, and with `bluetooth.service` (`PartOf=`). Runs `/usr/lib/zeroos/car2-wifi` as root: every 5 seconds it asks BlueZ whether a phone's player is playing (`busctl`) and NetworkManager whether Wi-Fi is on (`nmcli`), and turns Wi-Fi off or on again as described above. With Bluetooth off or nothing connected it only reads `/sys` and doesn't ask BlueZ: ZeroOS stops bluetoothd while Bluetooth is off, and a question would start it again. What it turned off is noted in `/var/lib/zeroos/car2`, so it is put back after a restart and when the service stops. If it finds Car's own running, it puts back anything it turned off and ends. `files/background` (as `/usr/lib/zeroos/background/car2`) names this service and Directions' to ZeroShell, for the status bar icon and Close App, which then runs `files/car2.off` to turn Directions off; the polkit rule `files/91-zeroos-car2.rules` lets the UI user stop them. Tested by `tests/car2-wifi-test.sh`. |
| `zeroos-car2-usb.service` | Runs `/usr/lib/zeroos/car2-usb` as root, for whichever USB mode Car v2 named in `~/.config/zeroos/car2-usb` (`files` or `ipod`; the app writes it, then starts the service; `live`, left from Car, means `files`). It first stops Car's `zeroos-usb-stick.service` if that is on: there is one USB port. For USB stick mode it builds the image with `sfdisk`, `mkfs.vfat` and mtools, then sets up a read-only USB mass-storage gadget (configfs) on the `dwc2` controller. Progress goes to `/run/zeroos/car2-usb.state`, the mode that is on to `/run/zeroos/car2-usb.mode`. A polkit rule (`91-zeroos-car2.rules`) lets the UI user start and stop it. Tested, with stand-ins for the kernel's side, by `tests/car2-usb-test.sh`. |
| iPod mode | `zeroos-car2-usb.service` loads three kernel modules from `/usr/lib/zeroos/car2-ipod/<kernel>/`, built from [ipod-gadget](https://github.com/oandrew/ipod-gadget) with one change (`ipod/driver.patch`, since Car v2 2.0.1: a sound packet the car didn't collect in time is queued again; the Cardputer's USB controller, `dwc2`, hands such packets back with an error, the driver dropped each one it got back, and after four there was nothing left to send): they give the USB port an iPod's two interfaces, a sound interface (which appears here as a sound card, `iPodUSB`, taking 44.1 kHz stereo) and one that carries the iPod's protocol (which appears as `/dev/iap0`). It then starts `zeroos-car2-ipod.service`, which runs three things. The iPod itself (`ipod/client/`, in Go, on the [ipod](https://github.com/oandrew/ipod) protocol library) answers the car on `/dev/iap0`: a library of one song, the play state, the song's title, artist, album and time, and the updates a stereo asks for (the time twice a second, a new song as the next place in a 100-song list, so the stereo asks for its name). What plays it learns once a second: ZeroShell's player from `/proc` (sox's file, and whether it is stopped for a pause; mpv for a stream) and a phone's from BlueZ (`busctl --auto-start=no`, so it never starts bluetoothd). It prints the stereo's buttons for `zeroos-car2-keys` (`live/keys.cpp`) to press on a keyboard it makes with `uinput`, which ZeroShell reads like a Bluetooth car's buttons, and logs every command to and from the stereo. Upstream's own example program, which this replaces, answered with placeholders: no music, always paused. Third, the sound: `pw-record` runs as the UI user with `media.class=Audio/Sink`, so PipeWire shows it as an output, "Car v2 (USB)", with a higher priority than the speaker, the jack or Bluetooth (WirePlumber makes it the default while it runs, and everything goes back when it stops); it is piped through `zeroos-car2-voice --tee` (a copy for [Directions](#directions-as-text), which never holds the car up) into `aplay` on the driver's sound card. A WirePlumber rule keeps PipeWire itself off that card, which takes one player. Turning the mode off stops the client first, then takes the modules out. `apps/car2/prepare.sh` builds the modules and the client when the package is made, after the client's tests (`go test`: the library, play status, buttons, notifications, a phone's song from BlueZ, the local player from a made-up `/proc`); `tests/car2-keys-test.sh` checks the buttons. If a direction was heard in the last 10 seconds, the client sends it as the song's title (`-direction`, `/run/zeroos-car2/direction`), so the stereo shows it as a new song; the song comes back after. |
| Directions as text | `zeroos-car2-voice.service` runs `/usr/lib/zeroos/car2-voice/run` as the UI user, at low priority (`Nice=15`, batch scheduling), so music comes first. It runs only while **Directions** is On (`~/.config/zeroos/car2-directions`): its `ExecCondition=` (`run wanted`) skips it at boot otherwise, Car v2 starts it when you turn Directions on (the polkit rule `files/91-zeroos-car2.rules` lets the UI user), and it ends by itself within 2 seconds of being turned off. While on, it starts the listener, `/usr/lib/zeroos/car2-voice/listen` (`voice/main.cpp`), on the sound: in iPod mode the copy of what goes to the car, through `/run/zeroos-car2/voice.fifo`; otherwise PipeWire's monitor of the sound output (`pw-record` with `stream.capture.sink` and `node.passive`, so it doesn't keep the output awake), at 16 kHz mono. That recording is only made while something plays (a playing sound device in `/proc/asound`) or Bluetooth is on (a Bluetooth car's sound isn't there), and for 10 minutes after: an open stream keeps PipeWire and WirePlumber running, and ZeroShell only stops them once there is none. The listener loads [Vosk](https://alphacephei.com/vosk/) (`libvosk.so`, with `dlopen`) and its small English model (`/usr/share/zeroos/car2-voice/model`) once there has been sound for 0.3 s in a row (`Wake`, in `voice/directions.h`: a click, a beep or the bump as sound starts doesn't load 130 MB), hears those 0.3 s first, and lets them go after five minutes of quiet. It brings 44.1 kHz stereo down to 16 kHz mono itself (`voice/directions.h`, a low-pass filter and then interpolation), and skips ahead rather than fall behind. What it hears is kept only if it reads as a direction (`is_direction`: a turn, keep, merge, exit, continue or arrive with a place or distance, or a hazard reported ahead; 2 to 20 words), then written tidily (numbers as digits, road names in capitals) and short for a car's screen ("500ft: turn left onto Main St"), with the time, to `/run/zeroos-car2/direction`. Nothing else is written or kept. Car v2 shows a direction for 12 seconds. Tested by `tests/car2_directions_test.cpp` and `tests/car2-voice-test.sh`; `prepare.sh` downloads Vosk and the model, checking their SHA-256. |
| Bluetooth out | `bluetoothctl` pairs, trusts and connects; PipeWire's Bluetooth module (`libspa-0.2-bluetooth`) carries the sound; `pipewire-alsa` routes sox's playback of local files through PipeWire as well. |
| Car buttons | BlueZ presents a connected device's buttons as a Linux input device (via `uinput`). ZeroShell reads any input device that has media keys but no letters, so a USB multimedia remote works too. |

## What has been checked on a device

- USB stick mode in a car: the stereo took the stick, showed the song names,
  and its buttons played, paused and skipped.
- iPod mode in a car, in part: with Car v2 2.0.0 the stereo showed a
  phone's song as playing, with no sound.
- Music from an iPhone to the aux: it paired with **Add a phone**, the song
  controls worked, and the music played once BlueALSA was off. With Wi-Fi
  on it skipped; with Wi-Fi off it was better.

Not yet:

- **iPod mode's sound in a car.** Car v2 2.0.1 changes the driver so the
  sound doesn't stop after four late packets (see
  [How it works](#how-it-works)). The driver builds with the change, and on
  a PC with the Cardputer's sound system (PipeWire 1.4, WirePlumber 0.5)
  music that was already playing moved to "Car v2 (USB)" and came out of
  the pipe to the driver's sound card. That it now reaches a stereo isn't
  checked;
- the now playing card's clock on a real phone, and that an iPhone reports
  "playing" for its player (the Wi-Fi helper goes by that);
- that the bigger buffer and Wi-Fi off while the music plays stop the
  skips;
- the rest of Car v2 on a device. It is Car with USB live sound taken out
  and Directions added; the parts that came from Car are the ones checked
  above.
- **Directions, at all.** They have run on a PC only: Vosk with its small
  English model caught all four directions in a made-up 44-second drive
  with music under them ("In 500 feet, turn left onto Main Street", "Police
  reported ahead"...), left out the song's words, and the iPod mode copy
  gave the same. Not yet: that the Cardputer's processor keeps up (on the
  PC it used a fifth of one core; it may be several times slower here),
  how much memory it takes there (about 130 MB on the PC), that PipeWire's
  monitor of the output works for the aux and Bluetooth, and that a stereo
  shows the direction as a song title in iPod mode;
- that one cable charges the battery while it carries the music (M5 says
  the port charges in either switch position);
- an Android phone; that the phone keeps its calls (and whether it plays its
  ringtone over the aux too); that turning BlueALSA off at install is enough
  without a restart;
- whether other cars accept the stick (old stereos can be picky about size,
  folder depth and file types);
- pairing with a real Bluetooth car, that sound moves to it when it
  connects, and that its buttons arrive as media keys;
- how far behind the phone the sound runs (Bluetooth adds a fraction of a
  second; it doesn't matter for music).

## Limits

- One phone at a time, and no calls through the Cardputer.
- The car's own screen shows no song names over Bluetooth or aux, only with
  USB stick mode and iPod mode.
- Directions are English only, a second or two behind the voice, and can get
  a word wrong under loud music. They come from what the Cardputer plays,
  so a navigation app speaking through the phone's own speaker isn't heard.
  Over the aux and Bluetooth they show only on the Cardputer; in iPod mode
  on the stereo too.
- Directions make the package bigger (about 45 MB to download, 75 MB
  installed) and use about 130 MB of memory while listening.
- iPod mode can't prove it is an iPod, so stereos that check refuse it; and
  it is not CarPlay.
- Song names with letters outside Western European ones (Japanese, Greek,
  emoji...) show as gaps: the Cardputer's font doesn't have them.
- Pairing and scanning freeze the screen while they run (up to 40 seconds for
  a first pairing).
