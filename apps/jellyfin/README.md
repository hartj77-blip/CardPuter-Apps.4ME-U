# Jellyfin

The **Jellyfin** app plays music and video (movies, shows, home videos...)
from every library on your [Jellyfin](https://jellyfin.org) server, and looks
and works like Jellyfin's own apps: the near-black dark theme, the
purple-to-blue logo, **cover art everywhere**, a home screen of card rows
(My Media, Continue Watching, Next Up, what is new in each library), poster
grids, a page for each album, film and episode, a search that finds as you
type, a now-playing bar along the bottom, and a full player for music.

Nothing waits on the server with the screen frozen: lists, searches and
covers are fetched in the background and the screen fills in as they arrive.

It used to be the Jellyfin tab of [Media](../media/README.md). Media is now
for your own files (the SD card, USB drives, server shares). If you signed in
there, you're still signed in here.

## Sign in

There are two ways: with a code you approve on your phone (no password typed
on the Cardputer), or with your user name and password.

### With a code (Quick Connect)

Open **Jellyfin** and press **Enter** on **Sign in**, as you would on
Jellyfin's TV apps:

1. **Pick your server.** The Cardputer asks the network for Jellyfin servers
   (Jellyfin's own discovery, which every server answers on its local
   network) and lists the ones that answer, by name, with the last one you
   used. **Type an address** is there for a server that isn't on this network,
   such as one over Tailscale; an address is looked for as described under
   *With a password*.
2. **Approve the code.** The Cardputer shows a six-digit code and a QR code.
   Scan the QR code with your phone to open your server's Quick Connect page,
   or open Jellyfin on your phone (or any browser where you are signed in) and
   go to **Settings > Quick Connect**; enter the code and approve it.
3. The Cardputer notices within two seconds and signs in as you.

```
 [=] jellyfin
 +-----------+  Approve this code
 | ▓▓ ▓ ▓▓▓▓ |  726 296
 | ▓ QR ▓▓ ▓ |  Scan it with your phone, or enter
 | ▓▓▓ ▓ ▓▓▓ |  it in Jellyfin: Settings > Quick
 +-----------+  Connect
                Waiting... Living room (http)
 Esc Cancel   R New code   P Password
```

- Quick Connect must be on in the server's Dashboard (**General**, *Enable
  Quick Connect*); it is on in a new server. When it is off, the Cardputer
  says so, and **P** signs in with a password instead.
- A code lasts a few minutes. When it has expired, **R** asks for a new one.
- The code is all the server shows; the secret the Cardputer asks with never
  leaves it, and like the token it is handed to curl in a file only you can
  read, never on a command line.
- Your phone's web browser can open the QR code's page only on a network that
  reaches the server (at home, or over Tailscale); the code typed into
  Jellyfin's app works from anywhere you are signed in.
- The QR code opens the Quick Connect page with the code in its address; if
  your server's web app doesn't fill it in, type the six digits there.

### With a password

On the sign-in screen, press **P** (or pick **Sign in with a password** in the
server list). Three questions, as in Jellyfin's own apps:

- **Server address**: its name or address. For a bare name such as `nas` or
  `192.168.1.20`, the Cardputer looks for the server over **https** first
  (`https://nas`, then `https://nas:8920`, Jellyfin's https port) and only
  then over plain **http** on Jellyfin's usual port, `http://nas:8096`. Type
  the whole address, such as `https://music.example.com`, for anything else;
  an address you type with `http://` is used as it is. Before the password is
  sent, the Cardputer asks the server for its public info (nothing secret), so
  a server that moves http to https on the same host is signed in to over https.
- **User** and **Password**: the ones you use in Jellyfin's own apps.

**Unencrypted servers.** Over plain http, the password, the sign-in token and
what you play cross the network as they are, readable by anyone on it. The
password question says *sent unencrypted* when you typed `http://`, and
signing in says *not encrypted (http)* when the server only answered over
http. That is fine on your own home network or over Tailscale (which encrypts
everything, see below); on other networks, give the server https (a reverse
proxy, or Jellyfin's own https setting) and type its `https://` address. A
server whose https certificate isn't trusted (self-signed) is refused over
https: use its http address on a network you trust instead.

Requests don't follow redirects to other addresses, so the token and password
only ever go to the server you signed in to; a sign-in the server redirects
says *The server moved; type its full address*. The token is handed to curl
and mpv in files only you can read, never on a command line other programs
can see, and never in an address.

The password is used once and not kept. The server gives back a sign-in token,
which is saved in `~/.config/zeroos/settings.conf` (readable only by you).
**Sign out** (in the menu, **Tab**) forgets it, and with it the covers and the
searches the Cardputer kept, and stops music that is playing from the server;
you can also remove "Cardputer Zero" under Devices in Jellyfin's dashboard. If the server stops taking the token (you
removed the device there, or changed your password), the app says so and
shows the sign-in screen again.

## Home

```
 [=] jellyfin                                    Q (J)
 My Media
 +---------+ +---------+ +---------+ +----
 | (cover) | | (cover) | | (cover) | | (co
 +---------+ +---------+ +---------+ +----
    Music       Movies      Shows      Ho
 Continue Watching            38m left · S2E2 Reading
 +---------+ +---------+
 | (still) | | (still) |
 |====-----| |=======--|
 +---------+ +---------+
  Bench Talk    Sintel
 > Low Battery Blues - Bench Tapes           0:42 / 4:03
```

The rows, top to bottom, each scrolling sideways:

- **My Media**: every library on your server, by the names you gave them,
  each with its own picture.
- **Continue Watching**: what you started on any device, with a blue line
  for how far you got. Enter carries on from there.
- **Next Up**: the next episode of each show you are watching. Enter plays it.
- **Latest in ...**: the newest films, shows, albums or videos of a library,
  for the first six libraries of those kinds.
- **Browse**: Albums, Artists, Playlists, Songs and Favourites, across all
  your libraries.

The title line says what the card in focus is: a name, a year, how long is
left. After you stop a video, Continue Watching and Next Up are asked for
again, so they follow what you just watched.

| A library of | Opens as |
| --- | --- |
| Music | a grid of its albums |
| Movies | a grid of its posters |
| Shows | a grid of its shows; a show opens its seasons, a season its episodes (a show with one season goes straight to the episodes) |
| Anything else (home videos, music videos, books, mixed, collections) | its folders and files, folders first |

Live TV libraries aren't listed: there's no tuner support.

## Cover art

Every card shows the picture Jellyfin's own apps would: an album's cover, a
film's poster, an episode's still, a library's picture, an artist's photo. A
track shows its album's cover. In lists of mixed things the picture is
cropped to the card's shape, evenly from both sides.

- **Watched** films and episodes have a blue tick in the corner; a show or
  season with episodes left shows how many; something you stopped part-way
  has a blue line along the bottom.
- Something with **no picture** on the server gets Jellyfin's coloured card
  with its name on it.
- The server scales each picture down to the size of the card before sending
  it (a poster is 46 x 69 pixels, a few kilobytes), so covers cost little
  data, and they are fetched several at a time.
- Covers are **kept** in `~/.cache/zeroos/jellyfin` (readable only by you),
  so the second look at a screen shows them at once and asks the server for
  nothing. The folder is kept under 24 MB (the oldest go first), a cover that
  changes on the server is fetched again, and signing out empties it.

## Search

**F** on the home screen (or **Search** in any menu) opens the search page.
Type, and the results arrive as you type, a row for each kind of thing, in
the order of Jellyfin's own search page: Movies, Shows, Episodes, Videos,
Collections, Playlists, Artists, Albums, Songs, Audiobooks.

- The server is asked once for each kind, so 300 songs with "love" in the
  name can't crowd out the one film. It is asked when you pause typing, not
  for every letter.
- What matches is the server's decision, as in Jellyfin's own apps.
- If several words find nothing, the longest is tried on its own: `sintel
  2010` finds *Sintel*, and the row's title says what it searched for.
- With nothing typed, the page lists your **recent searches** (Enter on one
  types it again) and **suggestions** from the server.

| Key | Does |
| --- | --- |
| Letters, digits, Space | Type |
| Up / Down | Move between the rows of results |
| Left / Right | Move along a row (in the text, while there are no results) |
| Enter | Open the card in focus; with no results yet, search now |
| Backspace | Take a letter off; with the box empty, back |
| Esc | Clear the box; with the box empty, back |

In a library you don't need the search page: **type** and the grid narrows
to what matches (name, artist, album or year), as every ZeroOS list does.

## Keys

The soft-key bar along the bottom shows the keys for the screen you're on;
**Tab** opens the menu with everything (Ctrl + a letter runs one straight
away), **0** the key sheet.

On the **home screen**, letters are shortcuts:

| Key | Does |
| --- | --- |
| Arrows | Move between cards and rows |
| Enter | Open; play, on Continue Watching and Next Up |
| F | Search |
| Y | The player (Now playing), while music plays |
| Space | Pause / resume the music |
| N / P | Next / previous track |
| + / - | Volume |

A **library** (a grid of covers):

| Key | Does |
| --- | --- |
| Arrows | Move; the line above the grid names the card in focus |
| Enter | Open |
| Letters | Narrow the grid to what matches (Backspace takes a letter off, Esc all of them) |
| Space | Pause / resume the music (while nothing is typed) |
| Backspace or Esc | Back |
| Tab | The menu: Pause (U), Sort (S), Search (F), Next track (N), Previous track (P), Now playing (Y), Stop music (T), Home (H), Refresh (R), Sign out (O) |

**Sort** steps through by name, newest first, by year and shuffled. A long
library loads 100 at a time on its own, to the end (up to 5 000), while you
look at the start of it; the header says how many there are.

An **album or playlist** (its cover beside its tracks) is a ZeroOS list:

| Key | Does |
| --- | --- |
| Up / Down | Move |
| Enter | Play from this track |
| 1 to 9 | Play the row with that number |
| Letters | Narrow the list to the rows that match |
| Space | Pause / resume (while nothing is typed) |
| Backspace or Esc | Back |
| Tab | The menu, with also: Play all (A), Shuffle (S), Favourite (V) |

Everywhere: Fn + Q pauses or resumes, Fn + E / Fn + W skip to the next or
previous track.

## Playing music

Playing a track queues the rest of the album or playlist after it and opens
the **player**, as Jellyfin's own apps do (Esc goes back to the list you
played from). The playing track is marked with a speaker in its list, and
while you look round the rest of the app the bar along the bottom shows it
with its cover, its time and a blue progress line. **Y** on the home screen
(or **Now playing** in any menu, Tab then Y) opens the player again.

```
 < Now playing                                   Q (J)
 +----------+  Tunnel Lights
 |          |  Synthwave Demos
 |  cover   |  Night Drive · 2019
 |          |  =====-----------------------
 +----------+  0:42 / 2:52          |<  (||)  >|
 Up next: Last Petrol Station - Synthwave Demos   2 of 4
```

The page takes the colour of the cover, fading to black, as Jellyfin's player
stands on its blurred cover.

| Key, in the player | Does |
| --- | --- |
| Space or Enter | Pause / resume |
| Left / Right, or P / N | Previous / next track. Previous past the first few seconds goes back to the start of the track, as in Jellyfin |
| Up / Down, or + / - | Volume |
| Q | The queue: every track in order, the playing one marked. Enter plays from the one you pick and goes back to the player |
| V | Add the track to your favourites, or take it off |
| A | Open the track's album |
| Backspace or Esc | Back |
| Tab | The menu, with also: Shuffle the queue (S), Search (F), Stop music (T) |

**Shuffle the queue** keeps the playing track first and shuffles the rest
after it. ZeroShell's player takes a new queue only by starting it, so the
playing track starts again from its beginning.

The queue belongs to ZeroShell, not the app, so music carries on to the next
track after you leave the app and while the screen is off; come back and **Y**
opens the player where it is, with its cover and what is up next. Wi-Fi stays on
while something is playing. The media keys (Fn + Q, W, E) and a Bluetooth
headset's or car's buttons work everywhere.

Tracks in mp3, flac, ogg, opus, m4a or wav play as they are; the server
converts anything else to mp3.

## Watching video

A film, an episode or a video opens its **page** first, as in Jellyfin's own
apps: the poster or still, the year, how long it is, its rating, whether you
have watched it, its description and, when it has more than one language or
any subtitles, which it will play with.

```
 < Sintel
 +------+  Sintel
 |      |  2010 · 15m · PG · 7.4 / 10
 |poster|  A lonely young woman, Sintel, helps and
 +------+  befriends a dragon, whom she calls...
 ♫ Japanese - AAC - Stereo    CC English - SUBRIP
 [> Resume 5:00] [Restart] [Watched] [Favourite]
```

| Key, on the page | Does |
| --- | --- |
| Enter | Press the button in focus: Play (or Resume, where you stopped) |
| Left / Right | Choose a button |
| Space | Play, or resume |
| R | From the start |
| A | Choose the audio language, from a list |
| C | Choose subtitles (or Off), from a list |
| W | Mark as watched, or not |
| V | Add to favourites, or take off |
| Backspace or Esc | Back |

### Languages and subtitles

The page lists the video's audio tracks and subtitles as the server names
them (*English - AAC - Stereo*, *Spanish - SUBRIP*); subtitles marked
*signs only* are the forced ones, for signs and foreign-language lines.

- **The server burns the subtitles into the picture.** Any kind of subtitle
  works this way (text or picture subtitles from a disc), on the Cardputer's
  screen and on a TV alike. It means the server converts the video while you
  watch, which a server that would otherwise pass the file through has to do
  then.
- **Your choice is kept, by language.** Pick Japanese audio and English
  subtitles once, and the next film or episode that has them starts with
  them, as Jellyfin's own apps remember a choice. Pick Off and subtitles stay
  off.
- A video started straight from Continue Watching or Next Up asks the server
  for its tracks first, so the same choice applies to it.
- **While it plays**, A steps to the next audio track and C to the next
  subtitles (Off, each one, Off again). The video starts again from where it
  was with the new choice, after a moment of loading, and the new choice is
  kept the same way.

The video has the **whole screen**, as a game does: the status bar and the
soft-key bar step aside, and a 16:9 picture fills 302 x 170 pixels, about
1.6 times what it had above the bars. The sound is on the speaker, the
headphone jack or Bluetooth, whichever music would use.

```
 +--------------------------------------------+--+
 |                                            |> |   play or pause
 |                                            || |
 |                  picture                   || |   how far it has got,
 |                 302 x 170                  || |   top to bottom
 |                                            |  |
 |                                            |<)|   the volume
 +--------------------------------------------+--+
```

The 18 pixels left on the right are a rail that is always there: play or
pause at the top, a blue line that fills downwards as the video plays, and
the volume at the bottom.

| Key, while it plays | Does |
| --- | --- |
| Space, Enter or Fn + Q | Pause / resume |
| Left / Right | Back / forward 10 seconds |
| Fn + W / Fn + E | Back 10 / forward 30 seconds |
| Down / Up | Back / forward a minute |
| R | From the start |
| A | The next audio track |
| C | The next subtitles (Off, each one, Off again) |
| + / - | Volume |
| M | Play it on the TV, or back on this screen ([On a TV](#on-a-tv)); in Dock mode, on the monitor's desktop |
| Esc or S | Stop |

Any key shows the title, time and progress along the bottom of the picture
for three seconds; they stay up while paused or loading. Paused, a line under
them says what the keys do, since the soft-key bar is out of sight. Tab still
opens the menu, and 0 the key sheet; messages such as *Resuming at 12:34*
show on the picture.

- **Continue Watching** on the home screen picks up where you stopped, on
  whichever device that was.
- The Cardputer tells the server what it is playing: it shows in Jellyfin's
  dashboard, and the place you stopped is saved for every device.
- An episode that plays to the end goes on to the next one in the season.
- **Watched** and **Favourite** are the server's: they show in Jellyfin's
  other apps too, and **Favourites** on the home screen lists what you marked.
- A Bluetooth headset's or car's play and skip buttons pause and skip the
  video too (ZeroOS newer than 0.4.0), instead of starting your music over it.
- The screen stays on while a video plays (not while paused). Turning the
  Cardputer face down, or the screen turning off, pauses it.
- Video belongs to the Jellyfin app, unlike music: leaving the app stops it.
- **M** moves the video to a TV on the HDMI port and back, from the same
  place. In Dock mode it hands the video to the Dock's player instead.

### On a TV

Plug a TV or monitor into the HDMI port, play a film or an episode, and it
plays on the TV. Dock mode isn't needed. The Cardputer stays the remote, with
the same keys. Its screen says "Playing on the TV" and shows the title, the
time and the volume; the TV shows mpv's progress bar when you pause or seek.

- Plugging the TV in while a video plays moves the video to it. Unplugging
  brings it back to the built-in screen. Either way it carries on from the same
  place.
- **Play on TV: On / Off** in the menu (Tab, on any screen but the video)
  chooses whether a video goes to a plugged-in TV by itself. With it off, M
  still sends one there.
- If the TV can't be used (Dock mode has the port, mpv can't start on it), the
  video plays on the built-in screen and a note says why. It doesn't try the
  TV by itself again until it is plugged in again.
- If the TV stays blank (mpv runs, but no picture has come after 45 seconds,
  which is long enough for a server to start converting a film), the app
  gives up on the TV the same way, with what went wrong.
- The Cardputer's screen may go off while the TV plays. Turning it face down
  doesn't pause a video on the TV.
- Sound stays on the Cardputer's speaker, headphones or Bluetooth, like the
  rest of its sound. It doesn't go to the TV.
- Leaving the app stops the video, as on the built-in screen.

How it works: the app runs mpv on the HDMI output alone (kernel modesetting,
scaled by the GPU, H.264 decoded in hardware), at 720p (or the TV's mode up
to 1080p), and works it through mpv's IPC socket ([kit/tv.h](../kit/tv.h)).
The built-in screen is a different output, so ZeroShell carries on drawing
there. While a video is open the app says the HDMI port is its own
(`$XDG_RUNTIME_DIR/zeroos-hdmi-app`), so ZeroShell doesn't open Dock when the
TV is plugged in. That needs a ZeroOS newer than 0.5.1. On an older one,
plugging in during a video opens Dock; with the TV plugged in first, any
ZeroOS works. mpv is told the HDMI connector by name (`HDMI-A-1`): the same
card has a composite TV-out, which mpv would otherwise take when it looks
connected.

**If the TV stays blank**, mpv's messages for the last video on the TV (its
warnings and errors, and which output, mode and decoder it used) are in
`$XDG_RUNTIME_DIR/zeroos-tv-video.log`. On the Cardputer, in **Terminal**:

```sh
cat /run/user/$(id -u)/zeroos-tv-video.log
```

**To confirm on a device:** the picture on a real TV (720p and 1080p-only
ones), that mpv's GPU output starts on the vc4 card while ZeroShell holds the
LCD, how smooth 720p is, and plugging in and out during a video. One report so
far (2.4.0): the TV found a signal but stayed blank while the Cardputer said
"Playing on the TV"; 2.5.1 names the connector, gives up after 45 s and keeps
a fuller log, to find out why.

### What the server sends

The server converts each video to fit the Cardputer: H.264 and AAC, at most
427 x 240 and about 700 kbit/s (720p and 4 Mbit/s for a TV or the monitor), in short
HLS segments, so seeking works. A file that already fits is passed through.
The server needs transcoding enabled for the user (on by default), and a
server that has to convert a 4K film may need a moment before it starts.

On the Cardputer, mpv decodes the stream (libmpv, which comes with mpv) and
draws each picture into ZeroShell's own screen. The sign-in token travels in
the Authorization header of every request (lists, covers, music, video),
never in an address: Jellyfin 12 refuses tokens in addresses unless "legacy
authorization" is turned on. For a TV or the monitor, the header goes to the
player in a file only you can read, `~/.config/zeroos/jellyfin-mpv.conf`.

Covers come as JPEG, scaled by the server to the card they are for.

## Away from home

With Tailscale on both the Cardputer and the server (see [Remote](../remote/README.md)),
sign in with the server's Tailscale name, e.g. `homelab`, and it works from any
network. Set **Settings > Tailscale** to **Always on** so it stays connected.

## Which servers

Jellyfin 10.9 and newer, up to 12.4, use the paths in Jellyfin's published
API description (12.4). A few lists moved in 10.9; for a server older than
that the app tries the old place when the new one isn't there (the
libraries, Continue Watching, what is new in a library).

## Limits

- Subtitles are burned in by the server, not drawn by the Cardputer, so
  changing them restarts the stream from where it was.
- Music can't be fast-forwarded or rewound within a track (ZeroShell's player
  has no seek for streams yet); video can.
- No photos, e-books or Live TV; people and genres aren't in the search.
- Video needs Wi-Fi that keeps up with about 1 Mbit/s.
- Names in scripts the built-in font lacks (Chinese, Japanese, Cyrillic...)
  show as boxes.
- Signing in with a password still waits for the server with the screen
  still (up to about 12 seconds if it doesn't answer). Quick Connect, and
  everything after signing in, is fetched in the background.
- Finding servers on the network uses a broadcast, which doesn't cross
  Tailscale or a VPN: type the address there.
- Favourite artists aren't in **Favourites** (albums, tracks, films, shows,
  episodes, playlists and collections are).
- **Not yet tried against a real Jellyfin server or on the device.** The
  requests follow Jellyfin's published API description (12.4), and are tested
  end to end against a stand-in server that answers in those shapes (see
  below). Video playback is tested with the real player (libmpv) against a
  stand-in that serves an HLS stream and checks every request's sign-in
  header. If something is wrong with your server, please
  [open an issue](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/issues)
  with the server's version.

## How it is built, and tested

| File | Is |
| --- | --- |
| `jellyfin.cpp` | The screens: home, a library's grid, an album, a film's page, search, the player, video |
| `ui.cpp`, `ui.h` | Cards with their covers, rows of cards, the grid; the covers kept in memory and on the card |
| `api.cpp`, `api.h` | What is asked of the server and how its replies are read; the requests themselves (curl) |
| `art.cpp`, `art.h` | A JPEG or PNG made into a card's pixels ([stb_image](https://github.com/nothings/stb)); the cover files |
| `work.h` | The three background threads that requests and covers run on |
| `../kit/tv.cpp`, `../kit/tv.h` | A video on a TV on the HDMI port, shared with other apps ([kit](../kit/README.md#tvh)) |

ZeroOS still signs in, builds the addresses music and video stream from, and
reports playback (`hal/jellyfin.h` in the OS); the lists, the search and the
pictures are the app's own, so they are the same on every ZeroOS the app
installs on.

Tests, all run in CI:

- `jellyfin_api_test`: the addresses asked for and the replies read, with
  replies that are cut short, not JSON, or carry ids and tags that could
  break an address.
- `jellyfin_art_test`: decoding, cropping to a card, the cover files.
- `kit_tv_test`: the TV helper. It picks the mode, builds mpv's arguments and
  reads mpv's messages, and plays a whole video on a stand-in TV (a fake sysfs
  and a fake mpv on its socket): starting from a place, pause, seeks, stopping,
  the end, mpv failing, and mpv missing.
- `tests/server-test.sh`: the app in the headless ZeroShell, with the
  device's own hardware layer, against `tests/fake_jellyfin.py`, a stand-in
  server. It signs in over real HTTP and checks what the app asked for and
  what it drew: the token in every request's header and in no address, the
  covers on the screen and kept for the next visit, a library of 230 in three
  pages, one search request for each kind of thing, playing a track opening
  the player with its cover and the queue picking another, a film's languages
  and subtitles listed and the choice kept, a favourite reaching the
  server, signing out, a refused token, a server from before 10.9, and signing
  in with Quick Connect (the server found on the network, a code approved, and
  no secret ever on curl's command line).

To try the app on a PC without a server, run the stand-in and sign in to it
from the simulator (any user, password `secret`):

```sh
python3 apps/jellyfin/tests/fake_jellyfin.py --port 8096 &
build/sim/zeroshell --real-hal        # server address: http://127.0.0.1:8096
```

Without `--real-hal`, the simulator (and the browser one) has no network: it
signs in to a pretend server and draws its covers from each item's name.
