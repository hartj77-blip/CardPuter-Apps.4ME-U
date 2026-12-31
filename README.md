# Apps for the M5Stack Cardputer Zero (ZeroOS)

The apps for [ZeroOS](https://github.com/hartj77-blip/CardPuter-OS.4ME-U), the open-source Linux
operating system for the M5Stack Cardputer Zero (also written CardputerZero).

ZeroOS itself ships with just three apps: **Apps**, **Settings** (which includes Wi-Fi,
Bluetooth, and Battery & power) and **Update**. That's
enough to get online, keep the OS up to date and install things. Everything else is in this
repository, one folder per app: 34 apps, from a clock to a software-defined radio, including a
**Jellyfin client** for your own music, movies and shows and a **Tailscale and Headscale client**
to reach your devices from anywhere (plus Battery, kept only for ZeroOS older than 0.9.1, where it
isn't yet part of Settings). You install
them from the **Apps** app on the device, and each one is versioned and released on its own, so
updating one app never touches another.

This is a community project. It isn't made, endorsed or supported by M5Stack.

**Is it safe to install?** Every app is open source, in this repository. Every pull request is built
and tested by GitHub Actions, in public: every app is built, opened, installed and removed again
([what is tested](#status-what-is-tested-and-what-isnt)). The packages your device
downloads are built from `main` by the same workflows, and each download is checked against the
SHA-256 in the index before it's installed. [Security and what you are trusting](#security-and-what-you-are-trusting)
says exactly what you rely on, and [the credits](#licence-and-third-party-code) list every project the
apps build on.

- [Newest release of the apps](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/releases/latest) ([beta apps](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/releases/tag/beta), for devices on the beta channel)
- [Report a problem](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/issues)
- [The OS repository](https://github.com/hartj77-blip/CardPuter-OS.4ME-U)
- [Try every app in your browser](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/) ([the emulator's repository](https://github.com/hartj77-blip/emu-cardputer-os.4me-u))
- [M5Stack's app store on ZeroOS: compatibility checklist](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/M5-APPS.md)

| Repository | What's in it |
| --- | --- |
| [CardPuter-OS.4ME-U](https://github.com/hartj77-blip/CardPuter-OS.4ME-U) | The OS: the home screen (ZeroShell), the three built-in apps, the hardware layer, the SD card image, OS updates |
| This one | Every other ZeroOS app, the packages the Apps app downloads, and the index that lists them |
| [emu-cardputer-os.4me-u](https://github.com/hartj77-blip/emu-cardputer-os.4me-u) | The browser emulator: the real home screen and apps compiled to WebAssembly, [running here](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/) |
| [M5Stack's app store](https://github.com/CardputerZero/packages) | Not ours: about 190 community apps made for M5's own launcher, which ZeroOS can install too. [Which ones work on ZeroOS](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/M5-APPS.md) |

## A look at the apps

Twenty-seven of the 34, as they look on the Cardputer's 320 x 170 screen. Click one for its guide, or
[try them all in your browser](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/). Maps,
Libretro, Jellyfin, DigiCam and Media were taken on a real Cardputer Zero. The rest were taken in
that browser simulator, so the hardware (battery, Wi-Fi, sensors, the server and network numbers) is
made up. [The apps](#the-apps) lists every one.

<table>
<tr>
<td align="center"><a href="apps/clock/README.md"><img src="docs/screens/clock.png" width="300" alt="Clock: Watch dial, stopwatch and timer"></a><br><b>Clock</b><br>Watch dial, stopwatch and timer</td>
<td align="center"><a href="apps/files/README.md"><img src="docs/screens/files.png" width="300" alt="Files: Browse, copy and move files"></a><br><b>Files</b><br>Browse, copy and move files</td>
<td align="center"><a href="apps/notes/README.md"><img src="docs/screens/notes.png" width="300" alt="Notes: Plain-text notes that save as you type"></a><br><b>Notes</b><br>Plain-text notes that save as you type</td>
</tr>
<tr>
<td align="center"><a href="apps/browser/README.md"><img src="docs/screens/browser.png" width="300" alt="Browser: The web as text, or in full with Chromium"></a><br><b>Browser</b><br>The web as text, or in full with Chromium</td>
<td align="center"><a href="apps/sysmon/README.md"><img src="docs/screens/sysmon.png" width="300" alt="System: CPU, memory, storage, temperature"></a><br><b>System</b><br>CPU, memory, storage, temperature</td>
<td align="center"><a href="apps/compass/README.md"><img src="docs/screens/compass.png" width="300" alt="Compass: Compass and spirit level"></a><br><b>Compass</b><br>Compass and spirit level</td>
</tr>
<tr>
<td align="center"><a href="apps/media/README.md"><img src="docs/screens/media.png" width="300" alt="Media: A classic MP3 player look, with skins"></a><br><b>Media</b><br>A classic MP3 player look, with skins</td>
<td align="center"><a href="apps/jellyfin/README.md"><img src="docs/screens/jellyfin.png" width="300" alt="Jellyfin: Jellyfin client: your music, movies and shows"></a><br><b>Jellyfin</b><br>Jellyfin client: your music, movies and shows</td>
<td align="center"><a href="apps/recorder/README.md"><img src="docs/screens/recorder.png" width="300" alt="Recorder: Voice notes from the microphone"></a><br><b>Recorder</b><br>Voice notes from the microphone</td>
</tr>
<tr>
<td align="center"><a href="apps/camera/README.md"><img src="docs/screens/camera.png" width="300" alt="DigiCam: A 2000s point-and-shoot camera"></a><br><b>DigiCam</b><br>A 2000s point-and-shoot camera</td>
<td align="center"><a href="apps/car/README.md"><img src="docs/screens/car.png" width="300" alt="Car: Your music in the car, over one cable"></a><br><b>Car</b><br>Your music in the car, over one cable</td>
<td align="center"><a href="apps/car2/README.md"><img src="docs/screens/car2.png" width="300" alt="Car v2: Car, with spoken directions as text"></a><br><b>Car v2</b><br>Car, with spoken directions as text</td>
</tr>
<tr>
<td align="center"><a href="apps/remote/README.md"><img src="docs/screens/remote.png" width="300" alt="Remote: Tailscale and Headscale client: SSH, remote desktop"></a><br><b>Remote</b><br>Tailscale and Headscale client: SSH, remote desktop</td>
<td align="center"><a href="apps/desktop/README.md"><img src="docs/screens/desktop.png" width="300" alt="Remote Desktop: A PC or Mac over RDP or VNC"></a><br><b>Remote Desktop</b><br>A PC or Mac over RDP or VNC</td>
<td align="center"><a href="apps/dock/README.md"><img src="docs/screens/dock.png" width="300" alt="Dock: The Raspberry Pi desktop on an HDMI monitor"></a><br><b>Dock</b><br>The Raspberry Pi desktop on an HDMI monitor</td>
</tr>
<tr>
<td align="center"><a href="apps/sync/README.md"><img src="docs/screens/sync.png" width="300" alt="Sync: Notes and recordings on your PC and phone, with Syncthing"></a><br><b>Sync</b><br>Notes and recordings on your PC and phone, with Syncthing</td>
<td align="center"><a href="apps/tether/README.md"><img src="docs/screens/tether.png" width="300" alt="Tether: Online through your phone"></a><br><b>Tether</b><br>Online through your phone</td>
<td align="center"><a href="apps/router/README.md"><img src="docs/screens/router.png" width="300" alt="Router: A laptop online through a Tailscale exit node"></a><br><b>Router</b><br>A laptop online through a Tailscale exit node</td>
</tr>
<tr>
<td align="center"><a href="apps/pihole/README.md"><img src="docs/screens/pihole.png" width="300" alt="Pi-hole: Ad blocking for your whole network"></a><br><b>Pi-hole</b><br>Ad blocking for your whole network</td>
<td align="center"><a href="apps/net/README.md"><img src="docs/screens/net.png" width="300" alt="Net Tools: Discover devices, scan ports, trace routes"></a><br><b>Net Tools</b><br>Discover devices, scan ports, trace routes</td>
<td align="center"><a href="apps/mesh/README.md"><img src="docs/screens/mesh.png" width="300" alt="Mesh: Meshtastic chat over LoRa"></a><br><b>Mesh</b><br>Meshtastic chat over LoRa</td>
</tr>
<tr>
<td align="center"><a href="apps/reticulum/README.md"><img src="docs/screens/reticulum.png" width="300" alt="Reticulum: Encrypted messages with Sideband, NomadNet and MeshChat users"></a><br><b>Reticulum</b><br>Encrypted messages with Sideband, NomadNet and MeshChat users</td>
<td align="center"><a href="apps/grove/README.md"><img src="docs/screens/grove.png" width="300" alt="Grove: LED strips, and M5Stack's Scroll and Dual Button units"></a><br><b>Grove</b><br>LED strips, and M5Stack's Scroll and Dual Button units</td>
<td align="center"><a href="apps/rf/README.md"><img src="docs/screens/rf.png" width="300" alt="RF Tools: Nine tools for a USB radio"></a><br><b>RF Tools</b><br>Nine tools for a USB radio</td>
</tr>
<tr>
<td align="center"><a href="apps/flasher/README.md"><img src="docs/screens/flasher.png" width="300" alt="ESP Flasher: Flash ESP32 boards: your files, LauncherHub's, Meshtastic or RNode"></a><br><b>ESP Flasher</b><br>Flash ESP32 boards: your files, LauncherHub's, Meshtastic or RNode</td>
<td align="center"><a href="apps/maps/README.md"><img src="docs/screens/maps.png" width="300" alt="Maps: An offline map with turn-by-turn directions"></a><br><b>Maps</b><br>An offline map with turn-by-turn directions</td>
<td align="center"><a href="apps/games/README.md"><img src="docs/screens/games.png" width="300" alt="Libretro: Classic console games with libretro cores"></a><br><b>Libretro</b><br>Classic console games with libretro cores</td>
</tr>
</table>

## Watch the apps guide

A 4-minute video on everything in this README that you do on the device or publish yourself,
recorded in the [browser simulator](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/) with
every key press shown:

- **Using Apps**: the list and what its labels mean, showing one source at a time, installing,
  **Update all**, and removing an app
- **Apps from M5Stack's store**, and doing all of it from a terminal with `zeroos-apps`
- **Your own sources**: what a source can be, adding a GitHub repo, putting sources in order and
  removing one, and what you trust when you add one
- **Publishing your own apps**: starting from this repository, publishing the files yourself, or
  packaging a standalone program the M5 way
- **Troubleshooting**

[![The ZeroOS apps guide: a 4-minute video](docs/video/apps-guide.jpg)](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/videos/zeroos-apps-guide.mp4)

New to ZeroOS? Start with the OS's
[install and use video](https://github.com/hartj77-blip/CardPuter-OS.4ME-U#install).

## How to

Short clips of each thing you do in **Apps** on the Cardputer. In each one the key being pressed
is shown large on the right and lights up on the keyboard. They are recorded in the
[browser simulator](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/), which runs the same
code. Open Apps by typing `apps` on the home screen and pressing Enter; it needs an internet
connection.

### Find your way around Apps

Every source's apps are in one list. A tick means installed, **Update** means a newer version is
waiting, and **M5** marks [M5Stack's store](#apps-from-m5stacks-app-store). On the **Source** row,
Fn + C shows one source at a time. **Tab** opens the menu: U updates everything, R looks for new
apps, P manages your sources.

![The Apps list; Fn + C on the Source row shows one source at a time; Tab opens the menu](docs/gifs/browse.gif)

### Install a new app

Type part of its name to filter the list, press Enter for its details, and Enter again to
install it. It downloads, installs whatever it needs from Debian and appears on the home screen.

![Typing comp filters to Compass; Enter shows its details; Enter installs it](docs/gifs/install.gif)

### Update every app

Row 2, **Update all**, counts the apps with a newer version. Press **2** (or Ctrl + U) to update
them all.

![Pressing 2 runs Update all; when it finishes it says Apps updated](docs/gifs/update-all.gif)

### Remove an app

Open its details, then **Tab** and **D** (Remove), and confirm with Enter. The extra software it
brought goes too, unless another app still needs it.

![Car details, Tab, D for Remove, Enter to confirm: Car is removed](docs/gifs/remove.gif)

### Add your own source

**Tab**, then **P** opens Sources, most trusted first: if two sources offer an app with the same
id, the higher one wins. **Add a GitHub repo** takes an `owner/name` whose newest release holds a
`zeroos-apps.index`. It asks for your password, because a source's apps can run anything on the
device, and adds it at the bottom. On a source, Tab then K moves it up, J down and D removes it.
[What a source can be](#run-your-own-app-repository), and how to publish your own.

![Tab, P opens Sources; 4 is Add a GitHub repo; typing jo/weather-apps, Enter, the password, Enter adds it at the bottom](docs/gifs/add-a-source.gif)

## Contents

1. [How to](#how-to)
   - [Find your way around Apps](#find-your-way-around-apps)
   - [Install a new app](#install-a-new-app)
   - [Update every app](#update-every-app)
   - [Remove an app](#remove-an-app)
   - [Add your own source](#add-your-own-source)
2. [Status: what is tested and what isn't](#status-what-is-tested-and-what-isnt)
3. [Install an app](#install-an-app)
   - [Apps from M5Stack's app store](#apps-from-m5stacks-app-store)
4. [The apps](#the-apps)
   - [Everyday](#everyday)
   - [Music, pictures and games](#music-pictures-and-games)
   - [Networks and other computers](#networks-and-other-computers)
   - [Extra hardware](#extra-hardware)
   - [Code and AI](#code-and-ai)
5. [Where your files go](#where-your-files-go)
6. [What keeps running after you leave an app](#what-keeps-running-after-you-leave-an-app)
7. [Troubleshooting](#troubleshooting)
8. [How it works](#how-it-works)
   - [An app is a module](#an-app-is-a-module)
   - [What an app can use](#what-an-app-can-use)
   - [One app, several tools: the kit](#one-app-several-tools-the-kit)
   - [An app is also a Debian package](#an-app-is-also-a-debian-package)
   - [The .pkg file](#the-pkg-file)
   - [The index](#the-index)
   - [App levels: staying compatible with ZeroOS](#app-levels-staying-compatible-with-zeroos)
   - [How a release is made](#how-a-release-is-made)
   - [Beta first](#beta-first)
9. [Security and what you are trusting](#security-and-what-you-are-trusting)
10. [Testing](#testing)
11. [Repository layout](#repository-layout)
12. [Building it yourself](#building-it-yourself)
13. [Work on an app](#work-on-an-app)
14. [Write a new app](#write-a-new-app)
15. [Run your own app repository](#run-your-own-app-repository)
16. [The pinned OS](#the-pinned-os)
17. [Licence and third-party code](#licence-and-third-party-code)

## Status: what is tested and what isn't

The apps are young, like ZeroOS, and are being written faster than they can be tried on hardware.
This is where things stand.

| | State |
| --- | --- |
| Every app builds for arm64, as a module and into the PC simulator | Yes, on every pull request |
| Every app (and every tool inside Net Tools and RF Tools) opens without crashing | Yes, in CI, in a headless build that saves a screenshot of each |
| Every app loads as a module into a real ZeroShell | Yes, in CI |
| Every app installs, side by side with all the others, and removes cleanly with the real apt on Debian trixie arm64 | Yes, in CI, in a container with Raspberry Pi's repository added |
| The apps still build against the next ZeroOS (its `main` branch) | Yes, in CI, as a second build of everything |
| Unit tests for the parts that can run without a screen (AI requests, Browser's page engine, address box, requests and full view, Car's phone player and USB live sound, Car v2's spoken directions, Remote Desktop's host list, ESP Flasher's firmware checks, catalog, Meshtastic and RNode answers, and esptool and rnodeconf output, Grove's LED effects and its Scroll and Dual Button keys, Jellyfin's requests and cover art, Libretro's borders, covers and gamepads, Media's Winamp skins, Mesh's Meshtastic protocol and client, Pi-hole's helper and status lines, Reticulum's client and Cap LoRa-1262 driver, RF Tools' DSP, Router's script, the kit's TV video) | Yes, in CI |
| Mesh against a stand-in Meshtastic radio: its client, and its radio daemon over real sockets with several clients at once | Yes, in CI |
| Reticulum for real: two of its daemons, with the real Reticulum and LXMF, hear each other and swap messages over a TCP link, from the source and again installed on Debian trixie arm64 ([what it checks](apps/reticulum/README.md#how-it-is-tested)) | Yes, in CI |
| Pi-hole for real in Debian trixie arm64: Pi-hole's own FTL started, the real blocklist downloaded, a listed name answered with `0.0.0.0`, listening only where the app says, the helper run as the home-screen user ([what it checks](apps/pihole/README.md#how-it-is-built-and-tested)) | Yes, in CI |
| Jellyfin against a stand-in server: signing in, lists, search, covers and signing out over real HTTP ([what it checks](apps/jellyfin/README.md#how-it-is-built-and-tested)) | Yes, in CI |
| The apps on a real Cardputer Zero | Mostly not yet. Owners have run some; most have only been run in the simulator and CI |
| Hardware add-ons: GPS module, Cap LoRa-1262, LED strip, RTL-SDR dongle, USB stick mode in a car, USB networking to a laptop | Not checked on a device yet. Each app's README has a "to confirm" list |

In short: every app is checked by machines on every change, but very few have been held in a
hand. If something doesn't work on your device,
[open an issue](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/issues) with the app's
version (**Apps**, the app's page) and your ZeroOS version (`cat /etc/zeroos-release`).

## Install an app

[The apps guide video](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/videos/zeroos-apps-guide.mp4) shows everything in this section.

On the Cardputer, open **Apps**, pick one, press **Enter** for its details and **Enter** again to
install it. The app downloads, installs with
whatever it needs from Debian, and appears on the home screen. To update every app that has a newer
version, pick **Update all** at the top of Apps, or press **Tab > U** (or **Ctrl + U**). Removing an app from Apps also removes the extra software it
brought, unless another app still needs it.

Apps come from this repository's
[newest release](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/releases/latest). A
Cardputer on the beta channel (`sudo zeroos-update channel beta`) gets the
[beta apps](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/releases/tag/beta) instead:
changed apps reach it before everyone else ([Beta first](#beta-first)). The
Apps app needs an internet connection; see
[Getting online](https://github.com/hartj77-blip/CardPuter-OS.4ME-U#getting-online) in the OS's
README.

**Terminal**, **Files** and **Dock** are already on the SD card image. They are ordinary apps
from here, so you can remove and reinstall them like any other.

If your device doesn't list this repository yet (ZeroOS 0.3.4 and older), add it once:
**Apps > Tab > P > Add a GitHub repo**, and type `hartj77-blip/CardPuter-Apps.4ME-U`. Or from a terminal:

```sh
sudo zeroos-apps add-source hartj77-blip/CardPuter-Apps.4ME-U
```

From a terminal you can also do everything the Apps app does:

```sh
zeroos-apps list                          # what's available, and what's installed
sudo zeroos-apps install media            # install one app by its id
sudo zeroos-apps remove media
sudo zeroos-apps upgrade                  # every app with a newer version
zeroos-apps sources                       # where apps come from, most trusted first
sudo zeroos-apps source-up <owner/repo>   # move a source up the list (source-down: down)
sudo zeroos-apps install-file zeroos-app-media_3.5.0-abi4_arm64.deb   # a package you copied over
```

The id of each app is in the tables below (the folder name).

### Apps from M5Stack's app store

M5Stack runs its own app store for the Cardputer Zero: about 190 community apps, listed in
[CardputerZero/packages](https://github.com/CardputerZero/packages) and reviewed there before
they are published. They are made for M5's own launcher, which ZeroOS replaces, but they are
ordinary Debian packages, so ZeroOS installs them too. This needs a ZeroOS newer than 0.4.0.

- **In Apps** they're in the same list as the apps from this repository, marked **M5**, with ids
  `m5-<package>`. To see only M5's apps, press **Left** or **Right** on the source row at the top
  of Apps (or **Tab > S**) until it says **M5Stack** (ZeroOS 0.5.1 or newer). An app's page says it's from M5Stack's store, and shows the notes M5's store
  gives ("Runs in the background", "Needs extra hardware").
- **Installing** reads M5's list (`registry.json`, built from CardputerZero/packages and served from
  `cardputer.cc`), checks
  the download against the SHA-256 it names, and installs it with apt, the same way as any app.
  Update all and Remove work the same too.
- **Opening one** hands it the whole screen, the way the Terminal works: ZeroShell stops drawing and the
  app draws on the LCD and reads the keyboard itself. **Hold Esc for 3 seconds** to leave an app
  that has no way out of its own. Apps marked to run in a terminal open in the Terminal.
- **Tested on a real device:** 181 of them were installed, opened, used briefly, left and removed
  on a Cardputer Zero running ZeroOS 0.7.1 (2026-11-25). Most work. Some can't be left with
  hold Esc (only restarting ZeroShell gets out), a few stop at launch, two don't install, and
  removing RaspyJack leaves its web services, a 4 GB swap file and the Kismet suite behind.
  [The compatibility checklist](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/M5-APPS.md)
  has the result for each app.

How they differ from the apps here:

| | Apps from this repository | Apps from M5Stack's store |
| --- | --- | --- |
| What it is | A ZeroShell module, drawn by the home screen | A separate program (Python, LVGL, SDL...) that takes over the screen |
| Checked by | This repository's CI, on every change | M5's community review. Not by this project: ZeroOS only checks each download is the file M5's list names |
| Built for | ZeroOS, rebuilt for each app level | M5's own system and launcher. Most only need the screen and keyboard and work; one that talks to M5's launcher or its services won't |
| Icon | Its own | Its first letter, for now |
| After you leave it | Stops, apart from [these](#what-keeps-running-after-you-leave-an-app) | Background apps (a battery saver with a service) keep running until you remove them |

M5's store is the last source in the list, so if an app here and an app there ever shared an id,
this repository's would win (they can't, in practice: M5's ids all start with `m5-`). To take
M5's store out of the list: **Apps > Tab > P**, highlight it, **Tab > D**. On the same page,
**Tab > K** and **Tab > J** move a source up and down (ZeroOS 0.5.1 or newer). To put it back, **Add
a GitHub repo** and type `m5stack`. How it works on the device is in the OS's
[apps guide](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/APPS.md#m5stacks-app-store).

Not every M5 app works on ZeroOS. The OS repository keeps a
[compatibility checklist](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/M5-APPS.md) of all of them: what a look inside each package
found, and what has been checked on a real Cardputer.

## The apps

Every app is keyboard-only, like the rest of ZeroOS: arrow keys move, **Enter** opens, **Esc**
goes back. Most screens show their keys in a bar along the bottom, and **Tab** opens a menu with
everything the screen can do. Apps with a README have a full guide; the rest are short enough to
describe here.

The **Brings** column is what the package installs from Debian (or another repository) alongside
the app. It all goes again when you remove the app.

### Everyday

| App | Id | What it does | Brings |
| --- | --- | --- | --- |
| [Terminal](apps/terminal/README.md) | `terminal` | A Linux terminal on the built-in screen (53 x 14), in tmux, so sessions keep running when you leave | nothing (tmux is in ZeroOS) |
| [Files](apps/files/README.md) | `files` | Browse the device's files; rename, copy, move and delete them. Opens text in Notes, plays music, plays video on a monitor, sends a file with Taildrop | nothing |
| [Notes](apps/notes/README.md) | `notes` | Plain-text notes in `~/Notes` that save as you type: a list of notes, find in a note, share with Taildrop | nothing |
| [Browser](apps/browser/README.md) | `browser` | Browse the web on the small screen. The page view shows pages as text with their pictures (PNG, JPEG, GIF), forms, file uploads and sign-ins, RSS and Atom feeds, Markdown and local files; tabs, downloads to `~/Downloads`, DuckDuckGo search, an address box that suggests websites as you type and has keys for `https://`, `www.` and `.com`, bookmarks and history, the ZeroOS docs. Keeps pages to read offline. The full view (V) shows sites that need JavaScript and CSS as Chromium draws them, with a pointer and typing into the page; Reddit is read through it as text: posts, and threads with their comments | nothing for the page view (pages are fetched with curl, which is in ZeroOS). The full view needs Chromium (about 220 MB): Browser offers to install it, or the Dock app brings it |
| [Clock](apps/clock/README.md) | `clock` | Time and date on a watch dial, from the battery-backed clock; a stopwatch with laps and a timer that rings, both keep going when you leave the app | sox (the timer's beeps) |
| [System](apps/sysmon/README.md) | `sysmon` | CPU, memory and what uses it, storage, temperature, versions | nothing |
| [Compass](apps/compass/README.md) | `compass` | Compass and spirit level (standard model; the Lite has no motion sensor) | nothing |

### Music, pictures and games

| App | Id | What it does | Brings |
| --- | --- | --- | --- |
| [Media](apps/media/README.md) | `media` | A music player in the style of the classic desktop MP3 players, over a file explorer, with pixel-art skins (a 1970s hi-fi, liquid chrome) and classic Winamp skins (`.wsz`): music on the SD card, USB drives and mounted server shares (SMB, NFS), and http(s) addresses | mpv |
| [Jellyfin](apps/jellyfin/README.md) | `jellyfin` | A Jellyfin client: music, movies and shows from every library on your Jellyfin server, in Jellyfin's own look: cover art, home screen rows (Continue Watching, Next Up, what is new), poster grids, a search that finds as you type, a now-playing bar. Videos play full screen on the Cardputer, or on a TV on the HDMI port with the Cardputer as the remote (**M** switches), with a choice of audio language and subtitles | mpv, libmpv |
| [Recorder](apps/recorder/README.md) | `recorder` | Voice notes from the microphone: record, play back, rename, delete | sox |
| [DigiCam](apps/camera/README.md) | `camera` | A 2000s point-and-shoot digital camera: photos up to 8 MP with scene modes, white balance, colour effects, self-timer and date stamp, Motion JPEG movies with sound, playback with an index and magnify, and a QR code reader that can join Wi-Fi. Standard model only | rpicam-apps-lite |
| [Libretro](apps/games/README.md) | `games` | NES, Game Boy and GBA games on the built-in screen or a TV on the HDMI port; SNES, Mega Drive, PlayStation and more with downloadable libretro cores. Two (up to four) players with USB or Bluetooth gamepads. Borders around the picture, box art beside the list of games, fast forward, and carry on where you left off. Bring your own games | libretro cores for Nestopia, Gambatte and mGBA; curl, unzip |
| [Car](apps/car/README.md) | `car` | Music in the car: over one USB cable that also charges (the Cardputer as a USB stick of your music, as a stick of whatever it plays now, or as an iPod), Bluetooth audio with the car's buttons, or your phone's music through the Cardputer to the aux | mtools, dosfstools, fdisk, lame |
| [Car v2](apps/car2/README.md) | `car2` | Car without USB live sound, and with **Directions as text**: what Waze or Google Maps on your phone says, written down on the now playing card and, in iPod mode, on the car stereo's screen. English, heard on the Cardputer itself, nothing sent anywhere. Installs beside Car | mtools, dosfstools, fdisk; ships [Vosk](https://alphacephei.com/vosk/) and its small English model (about 45 MB) |

### Networks and other computers

| App | Id | What it does | Brings |
| --- | --- | --- | --- |
| [Remote](apps/remote/README.md) | `remote` | A Tailscale and Headscale client, for Tailscale or your own Headscale server: sign in with a QR code or an auth key, SSH or mosh to your devices, remote desktop, Taildrop files into `~/Downloads` | tailscale (from Tailscale's repository), mosh, FreeRDP |
| [Remote Desktop](apps/desktop/README.md) | `desktop` | Remote desktop to a PC or Mac (RDP or VNC), on the built-in screen or full size on a monitor | libvncclient, FreeRDP 3, gvncviewer |
| [Dock](apps/dock/README.md) | `dock` | Plug into an HDMI monitor and get the Raspberry Pi desktop: Chromium, a terminal and a file manager. Needs ZeroOS 0.8.4 or newer | the Raspberry Pi desktop and Chromium (about 300 MB) |
| [Sync](apps/sync/README.md) | `sync` | Keep Notes, Documents and Recordings the same on your PC and phone, with Syncthing | syncthing, python3 |
| [Tether](apps/tether/README.md) | `tether` | Get online through your phone: Wi-Fi hotspot, USB or Bluetooth | usbmuxd, python3 |
| [Router](apps/router/README.md) | `router` | Plug in a laptop (Ethernet or USB-C) and send all its traffic through a Tailscale exit node, with a kill switch. Needs Remote | python3, nftables, dnsmasq |
| [Pi-hole](apps/pihole/README.md) | `pihole` | Ad blocking for your whole network: plug the Cardputer into your router (Ethernet or Wi-Fi), set the router's DNS to it, and ads and trackers stop loading on every device. The real Pi-hole, with its web admin; the app shows today's numbers, pauses blocking, and shows the web admin's address and password | Pi-hole's FTL, scripts and web admin (in the package), curl, jq, dig, logrotate |
| [Net Tools](apps/net/README.md) | `net` | Seven tools: Discover devices, scan Ports, Trace routes, DNS, packet Capture, Netinfo, and Share the Ethernet port with a laptop | arp-scan, nmap, mtr, dig, tcpdump, iproute2, dnsmasq, nftables |
| [Bjorn](apps/bjorn/README.md) | `bjorn` | The original Bjorn: autonomous network recon with its own web dashboard on port 8000, run headless (no e-paper HAT). The on-device screen is a control panel. Only on networks you own or may test | python3, pillow, nmap, arp-scan |
| [Ragnar](apps/ragnar/README.md) | `ragnar` | A large Bjorn fork with more features and its own UI, run headless with a web dashboard on port 8000. Shares port 8000 with Bjorn, so only one runs at a time. Only on networks you own or may test | python3, flask, scapy, nmap, arp-scan, tcpdump |

### Extra hardware

| App | Id | What it does | Needs | Brings |
| --- | --- | --- | --- | --- |
| [IR Remote](apps/ir/README.md) | `ir` | A universal remote with about 4,500 remotes for AV and home: TVs, projectors, displays, screens, receivers, players, cable boxes, video conferencing, switchers, lighting and more, a remote per kind, Universal or per brand (pick TVs, then Sony: it finds the code once, then every button just works) and remotes you teach it | nothing (the IR LED and receiver are built in) | v4l-utils, ir-keytable, the code database |
| [Maps](apps/maps/README.md) | `maps` | An offline map of New York, New Jersey and Connecticut (one map: routes cross the state lines) with spoken turn-by-turn directions: find an address, a street, a town, gas, food or parking (or Home), see the route first, then it follows your position with the next turn, your speed, the road's speed limit and when you'll get there. Also your position, satellites, saved spots and GPX track recording (what was the GPS app). Made from OpenStreetMap data; Navit plans the routes | the Cap LoRa-1262 (it has GPS), a Grove GPS unit, or a USB GPS | gpsd, Navit, Xvfb, espeak-ng, the map, search, house numbers and routing data (about 600 MB) |
| [Mesh](apps/mesh/README.md) | `mesh` | Meshtastic over LoRa, with no phone signal or internet: channel and private chats with delivery marks, replies and reactions, every message kept and searchable, nodes with traceroute (and, with Wi-Fi, nodes from across your region through Meshtastic's server), a map of who is where, channels shared and joined by QR code. Phones can use the radio at the same time | the Cap LoRa-1262 | meshtasticd (from Meshtastic's repository) |
| [Reticulum](apps/reticulum/README.md) | `reticulum` | Encrypted messages over Reticulum (LXMF), with anyone on Sideband, NomadNet or MeshChat: over your local network, an internet hub, the Cap LoRa-1262 (its own driver, on the air the same as an RNode) or a USB RNode, all at once. Delivery marks, peers heard with how far they are, propagation nodes that keep messages for you, your address as a QR code. Shares the cap with Mesh, one at a time | nothing for the local network or a hub; the Cap LoRa-1262 or a USB RNode for LoRa | Reticulum 1.6.2 and LXMF 1.3.2 (in the package), python3-cryptography, python3-serial, python3-spidev, python3-libgpiod |
| [Grove](apps/grove/README.md) | `grove` | Light a NeoPixel (WS2812 / SK6812) LED strip on the Grove port: 10 effects (rainbow, fire, police lights, colour wipe and more), any colour you mix, LEDs painted one by one, saved scenes, and timers to turn it off after a while or on and off every day. And M5Stack's Unit Scroll (a wheel: Up/Down or volume, push for Enter, its light shows the battery) and Unit Dual Button (Esc and Space) as keys in every app | an LED strip on the Grove port, a Unit Scroll (in the Cap LoRa-1262's Grove port or the Zero's), or a Unit Dual Button (the Zero's port) | its own LED service and controls service |
| [Pwnagotchi](apps/pwnagotchi/README.md) | `pwnagotchi` | jayofelony's Pwnagotchi run headless: a character that hunts Wi-Fi handshakes, its face on the LCD and its web dashboard on port 8080. Bundles bettercap and pwngrid, so one install pulls the whole stack. **Not yet run on hardware** ([what's left](apps/pwnagotchi/README.md#whats-left)). Only on networks you own or may test | a USB Wi-Fi adapter that does monitor mode (Atheros AR9271, MediaTek MT7612U or MT7601U, Ralink RT2800) | bettercap and pwngrid (built in), python3, flask, scapy, pycryptodome, libpcap |
| [RF Tools](apps/rf/README.md) | `rf` | Nine tools for a USB software-defined radio: Spectrum, Scanner, Sensors (433 MHz weather stations), Aircraft (ADS-B), APRS, FT8, Logbook, SDR Server and Station | an RTL-SDR dongle (RTL-SDR Blog V4 first) | rtl-sdr, rtl-433, multimon-ng, Hamlib, sox |

Power the Cardputer off before you plug anything into the Grove or expansion port: neither is
hot-swap. The OS's [expansion guide](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/EXPANSION.md)
covers the Cap LoRa-1262 and Grove GPS units.

### Code and AI

| App | Id | What it does | Brings |
| --- | --- | --- | --- |
| [Dev Tools](apps/dev/README.md) | `dev` | One package, four icons: **Code** (projects in `~/Code`, run with one key), **REPL** (Python, Lua, Node.js, bc, SQLite, a shell), **Git** (status, commit, pull, push, clone) and **Serial** (a serial monitor for Arduino, ESP32 and Pico boards) | git, micro, make, gcc, Lua 5.4, bc, sqlite3 |
| [ESP Flasher](apps/flasher/README.md) | `flasher` | Flash ESP32 boards on the USB port (Cardputer, Cardputer ADV, StickC, Core, LilyGO's T-Deck, T-Beam, T-Display and more, Heltec LoRa32, CYD): your own `.bin` files, about 400 firmwares for the Cardputer alone from LauncherHub (the catalog M5Launcher uses), M5Launcher from its GitHub releases, Meshtastic for about 75 ESP32 boards, or RNode firmware for Reticulum on 11 LoRa boards (set up with rnodeconf, ready for Reticulum's USB RNode). Shows what a file is for and where it goes; board info, back-up and erase | esptool 4.7.0 from upstream and Reticulum 1.6.2's rnodeconf (in the package), python3-serial, python3-intelhex, python3-cryptography |
| [AI](apps/ai/README.md) | `ai` | Chat with Claude, ChatGPT, Gemini, OpenRouter, Groq, Mistral, a local Ollama server or any OpenAI-compatible server, using your own API key | nothing (requests go through curl, which is in ZeroOS) |

## Where your files go

Apps keep your things in plain folders in your home folder, so you can reach them from Files, the
Terminal, SSH, or another computer.

| Folder or file | What's in it | Written by |
| --- | --- | --- |
| `~/Notes/` | Your notes (`notes.txt` and any more you make), and `scans.txt`, what DigiCam's QR reader saved | Notes, DigiCam |
| `~/Documents/waypoints.txt` | Spots you saved, one per line | Maps |
| `~/Documents/Tracks/` | Recorded tracks, as GPX | Maps |
| `~/Maps/` | Maps you add (a `.zmap`, `.search`, `.addr` and `.navit` file each), used before the one Maps comes with | you; Maps reads it |
| `~/Documents/logbook.adi` | Your radio contacts, as ADIF | RF Tools (Logbook, FT8) |
| `~/Recordings/` | Voice notes (16 kHz WAV), packet captures (`.pcap`) and raw radio recordings from the spectrum | Recorder, Net Tools (Capture), RF Tools (Spectrum) |
| `~/Music/` | Music to play, and what Car's USB stick mode copies | you; Media and Car read it |
| `~/Skins/` | Classic Winamp skins (`.wsz`) for Media | you; Media reads it |
| `~/Pictures/DCIM/100DIGIC/` | Photos and movies (`IMG_0001.JPG`, `MVI_0002.AVI`; `101DIGIC` after 9999). Playback also shows `DCIM/Camera/`, where M5's camera app saved | DigiCam |
| `~/.config/zeroos/digicam.conf` | DigiCam's settings | DigiCam |
| `~/Downloads/` | Files sent to the Cardputer with Taildrop, and files saved from the web | Remote, Browser |
| `~/Games/` | Your games (a folder per console), saves, downloaded cores | you, Libretro |
| `~/Games/states/` | Save states, and `<game>.resume.state` to carry on where you left off | Libretro |
| `~/Games/borders/` | PNG border pictures (`<game>.png`, `<console>.png` or `default.png`) | you; Libretro reads it |
| `~/Games/covers/<console>/` | Box art, `<game>.png` or `.jpg` | you, Libretro's Get covers |
| `~/Games/settings` | Libretro's border, picture, carry-on and TV settings | Libretro |
| `~/Code/` | Your projects | Dev Tools |
| `~/Firmware/` | ESP32 firmware you downloaded (Meshtastic and RNode in a folder each), and back-ups of boards' flash | ESP Flasher |
| `~/.config/zeroos/flasher` | ESP Flasher's kinds of board and speed | ESP Flasher |
| `~/IR/` | Remotes you taught or saved | IR Remote |
| `~/.cache/zeroos/browser/` | Pages and pictures you opened, to read offline. Safe to delete | Browser |
| `~/.cache/zeroos/flasher/` | LauncherHub's, Meshtastic's and RNode's last answers. Safe to delete | ESP Flasher |
| `~/.cache/zeroos/jellyfin/` | Cover art from your Jellyfin server, at the size of the screen's cards (mode 700). Emptied when you sign out. Safe to delete | Jellyfin |
| `~/.config/zeroos/browser/` | Browser's bookmarks, history, settings and cookies (`cookies.txt` holds your sign-ins; mode 600), and in `chromium/` the full view's own cookies and cache | Browser |
| `~/.config/zeroos/ai.conf` | AI's settings and API keys (mode 600) | AI |
| `~/.config/zeroos/desktop-hosts` | Computers you saved in Remote Desktop | Remote Desktop |
| `~/.config/zeroos/rf-memories.tsv` | Saved frequencies | RF Tools |
| `~/.local/share/zeroos/mesh/` | Your Meshtastic messages and what you've read (mode 700) | Mesh |
| `~/.config/zeroos/mesh-quick.txt` | Mesh's quick replies, one per line | Mesh |
| `~/.config/zeroos/mesh.conf` | Mesh's settings (mode 600) | Mesh |
| `~/.local/share/zeroos/reticulum/` | Your Reticulum identity (your address and its private key, mode 600), messages, peers and settings | Reticulum |
| `~/.config/zeroos/car-usb` | Which USB mode Car has on | Car |
| `~/.config/zeroos/car2-usb`, `~/.config/zeroos/car2-directions` | Which USB mode Car v2 has on, and whether Directions as text is on | Car v2 |
| `~/Documents/Mesh/` | Chats you saved as text | Mesh |
| `~/.config/zeroos/grove-scenes.txt` | Your saved LED strip scenes, one per line | Grove |
| `~/.config/zeroos/jellyfin-mpv.conf` | The sign-in header and start point for a video on a TV or Dock's monitor (mode 600) | Jellyfin |
| `~/.config/zeroos/settings.conf` | Small settings: Jellyfin server, sign-in token, recent searches, Play on TV and audio and subtitle languages, Maps' last view, destination, units and colours, Grove's last look (effect, colours, painted LEDs), your callsign, Router's mode | several apps, through ZeroOS |

Removing an app never deletes these. Sync shares **Notes**, **Documents** and **Recordings** with
your other devices, so if Sync is on, packet captures and your logbook travel too.

## What keeps running after you leave an app

Most apps stop completely when you press Esc. A few are meant to keep going, and these are the
ones to know about for battery life.

| App | What keeps going | How to stop it |
| --- | --- | --- |
| Terminal, Dev Tools | Your tmux session, and anything running in it | `exit` in each window, or `tmux kill-server` |
| Media, Jellyfin, Recorder | The track or note that's playing | Stop in the app, or the media keys |
| Maps | A track you're recording (and the expansion port's power, for the GPS) | **R** in Maps |
| Mesh | With a LoRa radio attached: the radio (`meshtasticd`, and `zeroos-meshd`, which keeps messages that arrive meanwhile and shares your position if you asked it to) and the expansion port's power | **Turn off mesh** in Mesh, or **Close App** in the Alt + Tab strip |
| Reticulum | `zeroos-reticulum` (Reticulum and LXMF), so messages arrive and announces go out, and the Cap LoRa-1262 if it's on; again after a restart if it was on | **Turn off Reticulum** in Reticulum's **Network** tab, or **Close App** in the Alt + Tab strip |
| Grove | The LED strip stays lit. With a daily on time set, its service runs all the time to keep it. A Scroll or Dual Button turned on keeps working as keys (and a Scroll in the cap's port keeps the cap powered) | Open Grove, press **Space**; **Timers** for the daily times; **Use the Scroll** or **Use the Dual Button** off |
| Remote | Tailscale, by default for 15 minutes after you last used it | Settings > Remote & sync > Tailscale |
| Sync | Syncthing, by default only while charging | Settings > Remote & sync > Sync |
| Router | Routing for the laptop, until you turn it off | Turn it off in Router |
| Pi-hole | Pi-hole (`pihole-FTL`), answering your network's DNS, until you turn it off; again after a restart if it was on. Once a week it downloads the blocklists | Turn it off in Pi-hole (**Tab**, **O**). Point your router's DNS elsewhere first |
| Car | USB stick mode, USB live sound or iPod mode, until you turn it off | Enter on the row again in Car |
| Car (while a phone is connected) | `zeroos-car-wifi`: it checks every 5 seconds whether the phone is playing music, to turn Wi-Fi off and on. Car's icon shows in the status bar while it runs | **Close App** in the Alt + Tab strip, until a phone connects again; for good, `sudo systemctl disable --now zeroos-car-wifi`, or remove Car |
| Car v2 | USB stick mode or iPod mode, until you turn it off | Enter on the row again in Car v2 |
| Car v2 (while a phone is connected, or Directions is on) | `zeroos-car2-wifi`, as Car's (not where Car's is installed too); and, only while Directions is on, `zeroos-car2-voice`, which listens to what the Cardputer plays, at low priority. Car v2's icon shows in the status bar while Directions is on, and from ZeroOS 0.9.18 for both | **Close App** in the Alt + Tab strip (it turns Directions off too); for good, `sudo systemctl disable --now zeroos-car2-wifi`, or remove Car v2 |
| Bjorn, Ragnar | The recon service and its web dashboard on port 8000, until you turn it off. At a low priority, so it only uses spare CPU. Its icon shows in the status bar while it runs (ZeroOS 0.9.13 and later) | **Turn off** in the app, or **Close App** in the Alt + Tab strip (Alt + Tab to it, **Del**) |
| Pwnagotchi | The hunt (with your USB adapter in monitor mode) and its web dashboard on port 8080, until you turn it off. At a low priority; its icon shows in the status bar while it runs (ZeroOS 0.9.13 and later) | **Turn off** in the app, or **Close App** in the Alt + Tab strip (Alt + Tab to it, **Del**) |

## Troubleshooting

**An app isn't in the list in Apps.** Check the device is online, then press **Tab > R** in Apps
to reload the list. If none of these apps show at all, your device may not have this repository as a
source yet: see [Install an app](#install-an-app). An app built for a different ZeroOS than yours
isn't shown; update ZeroOS with the **Update** app.

**"Update all" in Apps offers nothing after a ZeroOS update.** The apps for a new ZeroOS are
usually built before it's released. If they aren't there yet, the release workflow catches up
within 3 hours (see [App levels](#app-levels-staying-compatible-with-zeroos)).

**An app installed but isn't on the home screen**, or opening it does nothing. ZeroShell only
loads a module built for its own app level. Check the journal for the reason:

```sh
journalctl -b -u zeroshell | grep -i module
```

**An app's install fails.** The Apps app shows the last lines of apt's output. The whole log is in
the journal:

```sh
journalctl -b -u 'zeroos-apps@*'
```

Most failures are network ones (a dropped connection, a captive Wi-Fi portal). Try again. If an
app that needs another repository (Remote, Mesh) fails, check the device's date and time: apt
refuses repository signatures from "the future".

**An app crashes.** Please open an issue with the app's version and what you did. The crash is in `journalctl -b -u zeroshell`.

**Hardware isn't found** (GPS, LoRa, LED strip, dongle). Power off, reseat the module, power on.
Each of those apps' READMEs has a "to confirm on hardware" section listing what is still
unchecked, and RF Tools has `zeroos-rf-bringup` to run over SSH.

## How it works

This section is for people who want to change an app, write one, or just know what they are
installing. The OS side (how ZeroShell loads modules, how `zeroos-apps` installs them) is
described in more depth in the OS README's
[How apps are loaded](https://github.com/hartj77-blip/CardPuter-OS.4ME-U#how-apps-are-loaded)
and [How apps are installed](https://github.com/hartj77-blip/CardPuter-OS.4ME-U#how-apps-are-installed).

### An app is a module

ZeroShell, the home screen, is a C++ program drawing with [LVGL](https://lvgl.io). Every app here
is a C++ class that ZeroShell creates when you open the app and destroys when you leave.

On the device, each app is compiled into a shared library, `/usr/lib/zeroos/apps/<id>.so`. A
module links nothing itself: LVGL, the hardware layer and the shell's own functions all come from
the `zeroshell` binary, which exports them. That keeps modules small and means every app uses exactly the LVGL the shell does.

An app is listed once, in its folder's `app.cmake`:

```cmake
zs_app(clock "Clock" ZS_ICON_CLOCK 0x4a5bd6 make_clock_app ORDER 170
       SOURCES clock.cpp)
```

That's the id, the name on the home screen, the icon, the icon's colour, the function that makes
the app, its place on the home screen, and its source files. `zs_app()` comes from the OS
(`base/shell/cmake/ZeroShellApps.cmake`). It generates a small file that exports one C function,
`zs_app_module()`, returning that information plus the app level the module was built for.
ZeroShell loads the module with `dlopen(RTLD_NOW)`, so a missing symbol is caught at load time,
and refuses it if its level isn't the shell's.

A package can hold more than one app: Dev Tools' `app.cmake` lists Code, REPL, Git and Serial
with `MODULE dev`, so all four go into `dev.so` and get four icons.

In the simulator and headless builds there are no modules: every app is compiled straight into
one `zeroshell` binary, together with the OS's own three apps.

### What an app can use

The whole interface an app has is in a few OS headers, included through `apps/common.h`:

```cpp
class App {
public:
    virtual void build(lv_obj_t* root) = 0;      // draw your screen into root (320 x 150)
    virtual void tick() {}                       // about 10 times a second
    virtual bool on_key(uint32_t key);           // a key, before LVGL sees it; true = handled
    virtual bool on_back();                      // Esc; true = handled inside the app
    lv_group_t* group;                           // the focus group, for lists and text boxes
};
```

| From | What |
| --- | --- |
| `ui/app.h` | `App`, and the shell's services: `shell_toast()`, `shell_open_app(id, arg)` (open another app and hand it a word), `shell_app_arg()`, `shell_open_terminal(cmd)`, `shell_set_actions()` (the soft-key bar and the Tab menu), `shell_confirm()` (the one way ZeroOS asks before something destructive) |
| `hal/hal.h`, as `hal()` | The hardware: battery, motion sensor, GPS (through gpsd), the mesh radio, audio playback, the expansion port's power, network status, system figures, Dock |
| `ui/theme.h` | Colours, fonts (`zs_font_12` to `zs_font_28`), screen sizes, `label()`, `make_list()`, `kv_row()` and other helpers, so every app looks the same |
| `ui/prefs.h` | `prefs::get_str()` and `set_str()`: small settings, kept in `~/.config/zeroos/settings.conf` |
| `ui/fileio.h` | `write_file_atomic()`: write a temp file and rename it, so a power cut never leaves a half-written file |
| `ui/power.h` | The power profile, time left, whether Dock is on |

The hardware layer has a simulated side, so an app runs on a PC with no Cardputer: the battery,
the motion sensor, the GPS and the mesh radio all return made-up readings there.

Apps keep the screen responsive by never blocking in `build()`, `tick()` or `on_key()`. Anything
slow (a network request, a scan, a download) runs as a separate program or on a thread, and the
app looks at it from `tick()`.

### One app, several tools: the kit

`apps/kit/` is code that more than one app uses. It isn't an app and has no package; each app
that uses it compiles it in.

| File | Used by | What |
| --- | --- | --- |
| `kit/suite.h` | Net Tools, RF Tools | One app holding several tools: a numbered menu (1 to 9, or type to filter), each tool an ordinary `App` run inside the suite. Esc goes back to the menu. `shell_open_app("net", "ports:192.168.1.10")` opens a suite straight at a tool |
| `kit/run.h`, `run.cpp` | Dev Tools, Files, Libretro, Net Tools, Notes | Run a program in the background and read its output line by line, without blocking the screen; small file helpers |
| `kit/ui.h`, `ui.cpp` | Dev Tools, Files, Libretro, Net Tools, Notes | A text-input screen, a title row, running a command in the Terminal app |
| `kit/look.h` | Almost every app | The "Monochrome" look (greys, the item in focus lit white, square corners), so the apps look alike whichever OS headers they're built against |
| `kit/tv.h`, `tv.cpp` | Jellyfin | Video on an HDMI TV without starting Dock |

A change to a kit file counts as a change to every app that uses it: CI asks for each of those
apps' versions to go up.

### An app is also a Debian package

What the device downloads is an ordinary Debian package, `zeroos-app-<id>_<version>_arm64.deb`,
made by `tools/build.sh` with the OS's `base/image/apps/make-app-deb.sh`. It holds:

- the module, in `/usr/lib/zeroos/apps/`;
- whatever the app's `payload()` adds: systemd services, helper scripts, udev and polkit rules,
  a sudoers rule, a data file;
- `Depends:` on `zeroos`, on `zeroos-app-abi-<level>` (see [App levels](#app-levels-staying-compatible-with-zeroos))
  and on the Debian packages the app needs.

Because it's a normal package, apt does the hard parts: it installs the dependencies, refuses an
app built for a different ZeroOS, and on removal takes away everything the app brought unless
another app still uses it. The package's own install scripts (generated, the same for every app)
do only this: enable or disable the services the `.pkg` names, put back any settings file the app
replaced, and reload systemd and udev.

### The .pkg file

Each app's `<id>.pkg` says what the package is. It is a bash fragment, read by
`make-app-deb.sh`. The smallest:

```sh
NAME="Compass"
SUMMARY="Compass and spirit level"
APP_VERSION="1.0.0"
```

Everything it can set:

| Field | What it does | Example |
| --- | --- | --- |
| `NAME` | Name shown in Apps | `"Net Tools"` |
| `SUMMARY` | One line, shown in Apps | |
| `APP_VERSION` | The app's version. Must go up for a device to take an update | `"2.0.0"` |
| `DEPENDS` | Debian packages it needs, in `Depends:` syntax | `"mpv, libmpv2"` |
| `NEEDS` | What Apps shows as "needs", if `DEPENDS` reads badly | `"mpv"` |
| `ENABLE` | systemd units to enable (and start) on install, disable on removal | `"gpsd.socket"` |
| `DISABLE_DEPS` | Units a dependency brings that should *not* start at boot | `"tailscaled.service"` |
| `STOP_ON_REMOVE` | Units to stop when the app is removed | `"meshtasticd.service"` |
| `REPLACES` | Ids of apps this one takes over (a renamed app) | `"zclaw"` |
| `EXTRA_FILE`, `EXTRA_URL`, `EXTRA_SHA256` | A second package `zeroos-apps` downloads and checks before installing the app | |
| `HOMEPAGE` | Link in the package's control file | |
| `payload()` | A bash function that copies extra files into the package. `$D` is the package root, `$F` the app's `files/` folder, `$WORK` what `prepare.sh` made, `$ZEROOS_BUILD` the build folder | see `apps/router/router.pkg` |

An app's optional `prepare.sh` runs before packing to fetch or build what `payload()` needs:
IR Remote builds its code database from Flipper-IRDB, Remote fetches Tailscale's signing key,
Mesh fetches Meshtastic's key and checks it against a pinned fingerprint, Maps builds its map,
search index and house numbers from OpenStreetMap (three states' extracts, merged with osmium), Car and Car v2 build iPod mode's kernel driver and
program, and Bjorn, Ragnar and Pwnagotchi fetch their source at a pinned commit.

A settings file that belongs to another package (Maps replaces gpsd's `/etc/default/gpsd`) goes in
the package under `/usr/share/zeroos/app-overrides/<id>/`. Installing copies it into place and
keeps the original as `<file>.zeroos-old`; removing the app puts the original back.

### The index

A release holds every package and one text file, `zeroos-apps.index`, which is what a device
reads. One block per package:

```
app=media
name=Media
summary=Classic MP3 player with a file explorer, pixel-art skins and Winamp skins: music from the SD card, USB drives and servers
version=3.5.0-abi4
abi=4
file=zeroos-app-media_3.5.0-abi4_arm64.deb
sha256=<64 hex characters>
size=<bytes>
needs=mpv
```

On the device, `zeroos-apps` parses it with awk; it is never run or sourced. Blocks that aren't
exactly the expected shape are dropped, so are blocks for another app level or architecture and
blocks for an app that is now part of ZeroOS, and every download is checked against its `sha256`
before apt sees it. A block may also carry `replaces=` and, for apps with a large extra download,
`extra-file=`, `extra-url=` and `extra-sha256=`. A source whose index is signed is skipped
entirely if the signature doesn't check out.

### App levels: staying compatible with ZeroOS

A module is compiled against the OS's headers, so it has to match the ZeroShell on the device.
ZeroOS numbers that with an **app level**: `ZS_APP_ABI` in the OS's `shell/src/ui/app.h`
(currently 4). The OS raises it, in the same change, whenever it changes a header in a way that
would break already-built apps. The rules:

1. **One package, one level.** A package's version ends in its level: `1.2.0-abi4` is version
   1.2.0 built for level 4. It depends on `zeroos-app-abi-4`, which only a matching ZeroOS
   provides, so apt itself won't install it anywhere else.
2. **The index can list an app once per level.** A device only sees the builds for its own level.
3. **This repository follows the OS by itself.** Every 3 hours the Release workflow looks at the
   OS repository. It builds for the level of the newest ZeroOS release, and also for the level on
   the OS's `main` branch when that's different. So the apps for the next ZeroOS are published
   before that ZeroOS is.
4. **The level below is kept.** Builds for the previous level are carried over from the previous
   release, so a device that hasn't updated ZeroOS yet still sees its apps.

In practice:

| Situation | What happens |
| --- | --- |
| An app changes here | Merging publishes it to beta devices. Everyone else sees the update once it's promoted ([Beta first](#beta-first)) |
| The OS raises the level on `main` | Within 3 hours the apps are built for the new level too. Nothing changes for devices yet |
| That ZeroOS is released | Devices that update find the new builds waiting. **Update all** in Apps installs them |
| An app no longer builds against OS `main` | CI here goes red on the "main" build. Fix the app before the OS is released |

If the timed run hasn't caught up, start it by hand: **Actions > Release > Run workflow**. GitHub
pauses timed workflows after 60 days without a commit; running it by hand wakes it.

### How a release is made

`.github/workflows/release.yml`, step by step:

1. **Plan** (`tools/levels.sh`): ask the OS repository for its newest release and the app level
   of that release and of `main`. On a timed run, stop here unless that differs from what the
   newest release of the apps was built for (it is written at the top of the index).
2. **CI**: the whole of `ci.yml` runs. Nothing is published unless it passes.
3. **Build**, once per level, on an arm64 runner in a Debian trixie container (what the Cardputer
   runs): check out the OS at that release (or `main`), build every module for the Cardputer's
   Cortex-A53, strip them, and pack them with `tools/build.sh`. Building on arm64 trixie rather
   than cross-compiling matters: Remote Desktop's viewer links Debian's VNC and RDP libraries, and RF
   Tools' radio daemon must link Debian's `librtlsdr.so.0`, not Ubuntu's.
4. **Publish to beta** (`tools/assemble.sh`): put every level's packages together, carry over the
   level below from the previous beta release, write one index, check that every package it lists
   is there and matches its checksum, and put it all in the release tagged `beta` (the tag moves
   to the commit it was built from). The notes say what differs from the apps everyone has, then
   list every app and its version. Publishing waits for an OK on the `release` environment. Runs
   build side by side, but only one publishes at a time: a newer run replaces an older one still
   waiting for its OK, and a run whose commit is older than the beta release publishes nothing.
5. **Promote** (only when started by hand with *promote* ticked; nothing is built): check every
   package in `beta` against its index, and copy them, unchanged and still signed, into a new
   release `apps-<date>-<run>`, marked latest. That is the release every other device reads.
   It waits for an OK on the `release` environment too.

A beta release is triggered when a change under `apps/`, `tools/`, `CMakeLists.txt` or the OS pin
lands on `main`; every 3 hours if ZeroOS moved on; or by hand.

### Beta first

Apps reach everyone in two steps, so a broken app is caught on a test device first:

1. **Beta.** Every change merged here is built and published to the
   [`beta` release](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/releases/tag/beta).
   Only Cardputers switched to the beta channel read it:

   ```sh
   sudo zeroos-update channel beta     # beta ZeroOS and beta apps
   sudo zeroos-update channel stable   # back to what everyone has
   ```

   (Needs ZeroOS with the beta channel; see the OS's
   [Updates](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/UPDATE.md#beta-channel).)
2. **Promote.** Once the beta apps work on a device: **Actions > Release > Run workflow**, tick
   *promote*, and approve. What beta devices ran is copied as it is into a new release marked
   latest, and every device sees the update.

Before a ZeroOS release that raises the app level, promote the apps (once they're built for the
new level), so that devices updating ZeroOS find their apps waiting.

## Security and what you are trusting

Installing an app runs its package's scripts as root, and an app runs inside ZeroShell with the
same access as the home screen (your user, with the groups it needs for the screen, audio,
network, I2C, GPIO and Bluetooth). So installing an app means trusting this repository. This is
what that involves, including the parts that aren't as strong as they could be.

**Where packages come from.** Packages are built by GitHub Actions from this repository's `main`
branch and published as a GitHub release. The index's SHA-256 checksums prove a download is
complete and is the file the index names, but the index comes from the same release, so it says
nothing about who made it on its own. So the index is also signed with the project's Ed25519 release
key when it's published (`tools/sign-release.sh`), and ZeroOS refuses an unsigned or wrongly
signed index from this repository. The private key is a secret of the GitHub `release`
environment, so you are still trusting GitHub and whoever can approve a release. A key kept fully
off GitHub is not done yet.

**Other repositories apps add.** Two apps add a Debian repository of their own, because what they
need isn't in Debian, with that repository's signing key in their package:

| App | Repository | Key |
| --- | --- | --- |
| Remote | `pkgs.tailscale.com` (Tailscale) | Fetched from Tailscale over HTTPS at build time |
| Mesh | Meshtastic's openSUSE Build Service repository | Fetched at build time and checked against a pinned fingerprint (`apps/mesh/prepare.sh`) |

Removing the app removes the repository and its key. While it's installed, apt trusts that
repository for the packages it holds.

**Built from other people's source.** Car's iPod mode is two outside projects,
[ipod-gadget](https://github.com/oandrew/ipod-gadget) (a kernel driver) and
[ipod](https://github.com/oandrew/ipod) (a Go program), fetched at one commit each and built when
the package is made, the driver with one small fix of ours (`ipod/driver.patch` beside each `prepare.sh`) (`apps/car/prepare.sh`, and `apps/car2/prepare.sh` for Car v2). The kernel's headers for the build come from Raspberry
Pi's archive, checked against SHA-256s pinned there; the Go program's own dependencies are fixed by
its `go.sum`. Car v2 also ships [Vosk](https://alphacephei.com/vosk/)'s released library and small
English model, downloaded unchanged when the package is made and checked against SHA-256s pinned in
`apps/car2/prepare.sh`. Reticulum ships Reticulum and LXMF as published on PyPI, unchanged, checked
against SHA-256s pinned in `apps/reticulum/prepare.sh`; ESP Flasher does the same with esptool.

**Downloads from elsewhere.** Libretro downloads extra emulator cores
from libretro's nightly builds (`buildbot.libretro.com`) when you ask it to, over HTTPS, with no
checksum to check against: they are native code that runs inside ZeroShell. The cores that come
with Libretro are Debian's. Its **Get covers** downloads box art from libretro-thumbnails on GitHub
(`raw.githubusercontent.com`), over HTTPS: pictures, which are only read, never run.

**Extra permissions some apps add**, all removed with the app:

| App | What it adds | Why |
| --- | --- | --- |
| Net Tools | File capabilities on `arp-scan` (`cap_net_raw`) and `tcpdump` (`cap_net_raw,cap_net_admin`), which become `root:netdev 0750`, so members of `netdev` can scan and capture. Nothing runs as root. Removing the app puts both back to `root:root 0755` | Discover and Capture need raw sockets. Version 2.0 used a sudo rule instead, which amounted to passwordless root (`sudo tcpdump -z` runs any program); 2.1 removes it, so upgrade |
| Router | A polkit rule letting your user start and stop `zeroos-router@ethernet` and `zeroos-router@usb` | Router turns routing on and off without asking for a password |
| Pi-hole | A `pihole` system user, which Pi-hole's FTL runs as, with the capabilities Pi-hole's own unit gives it (ports below 1024, raw sockets, network admin, nice, chown and setting the clock). A polkit rule letting your user start `zeroos-pihole@ethernet`, `@wifi`, `@off`, `@password` and `zeroos-pihole-gravity` (start only). A copy of FTL's command-line password in `/run/zeroos/pihole-cli-pw`, readable by your user only: it reads the numbers and pauses blocking, and can't change Pi-hole's settings. The web admin listens on port 80 on the network Pi-hole answers on, behind a password | It is Pi-hole as Pi-hole installs itself. The app turns it on and off without asking for a password |
| Reticulum | A polkit rule letting your user start, stop and restart `zeroos-reticulum`, and stop `meshtasticd` (to give the Cap LoRa-1262 to Reticulum). A root step before each start, while the cap is on, that powers the cap and sets its antenna switch, as Mesh's does | The app turns Reticulum on and off, and takes the cap from Mesh, without asking for a password |
| RF Tools | A udev rule giving your user the RTL-SDR dongle, and a modprobe rule keeping the kernel's DVB-T driver off it | So the radio daemon runs as you, not as root |
| Car | Loads the `uinput` and `libcomposite` kernel modules at boot, and adds WirePlumber settings (Bluetooth audio without a login; no hands-free role for phones; PipeWire kept off iPod mode's sound card) | The car's buttons become key presses; the Cardputer can act as a USB stick; Bluetooth audio works from a service, and a phone's calls stay on the phone |
| Car v2 | The same as Car, without USB live sound; and a polkit rule that lets the UI user start and stop its USB service, and a service that runs as the UI user, listening to what the Cardputer plays while Directions as text is on. What it hears stays on the Cardputer: only the last direction is kept, in memory (`/run`), and only for a short time | Car v2 has its own USB service, so it can't use Car's permission; the directions are heard from the sound the user's own programs play |
| Car | While a USB mode is on, programs that run as root: one that serves the made-up stick (USB live sound), or the iPod-protocol client (iPod mode). iPod mode also loads a kernel driver that isn't part of the kernel: [ipod-gadget](https://github.com/oandrew/ipod-gadget), built from source at one named commit, with one fix of ours, when the package is made. It is loaded only while iPod mode is on and taken out when you turn it off | They hold the USB device port, which only root can. A kernel driver can do anything, and this one talks to whatever is on the other end of the cable: use iPod mode with a car you trust, as you would any USB device |

**Your data.** AI's API keys are in `~/.config/zeroos/ai.conf` with mode 600, and are handed to
curl through a private temporary file so they never appear in the process list. The Jellyfin app uses your
password once to get a sign-in token, keeps the token, and doesn't keep the password.
Sync shares only the three folders it names. Nothing in these apps sends usage data anywhere.
AI sends what you type to the provider you picked, and Browser fetches the pages you open (its
home page links point at GitHub, and its searches go to DuckDuckGo); nothing else talks to a service you didn't set up.

**Use the network tools on your own networks.** Net Tools' port scanner and packet capture, and
RF Tools' receivers, are for networks and radio you're allowed to look at. The rules on
receiving and transmitting differ by country.

Please report security problems privately, through this repository's Security tab.

## Testing

Every pull request runs `.github/workflows/ci.yml`. The build, tests and screenshots run twice:
against the OS commit this repository pins (`base/`), and against the OS's `main` branch, so an OS
change that breaks an app shows here before the OS is released. Installing every app for real runs
against the pin only.

| CI step | What it does | What it catches |
| --- | --- | --- |
| Every changed app has a new version | `tools/check-versions.sh`: compares each app folder with `main`; a change to a kit file counts for every app that uses it. README and test changes don't count | An app that changed without a new version, which devices would never be offered |
| Simulator and headless builds | Builds every app into the SDL and headless ZeroShell | Code that doesn't compile |
| Unit tests | `ctest`: AI's requests, replies and settings (no network); Browser's Markdown, HTML and feed parsing, its Reddit reader, forms, pictures, layout and addresses, the websites its address box suggests and its keys for `https://`, `www.` and `.com`, what it tells curl, and its full view driving a real Chromium (skipped on a machine without one); Car's reading of a phone's Bluetooth player and USB live sound's made-up stick; Car v2's phone player, which heard words are directions and how they are written, and its sound resampler; Remote Desktop's host list; Grove's LED effects, settings and timers, and its strip service (dry run: timers, daily on and off times, the saved state), its Scroll and Dual Button keys, wheel counting and button debouncing, and its controls service (dry run: settings and the saved state); Jellyfin's requests and replies, cover art and background threads; the kit's TV video (the mode, mpv's arguments and messages, the HDMI claim, a whole video on a stand-in TV); Libretro's borders, cover names, addresses and pictures, which gamepad plays which player and where the picture goes on a TV; Maps' map builder, drawing, search and reading of Navit's answers, and a real route planned by Navit across a made-up town; Media's Winamp skin reader; Mesh's protocol (byte for byte against Google's protobuf library), its client against a stand-in Meshtastic radio, and its radio daemon end to end; how Pi-hole's screen reads its helper; Reticulum's JSON reader and its client, against a pretend daemon and over a real socket; RF Tools' DSP, and an integration test of its radio daemon against a simulated radio | Logic that broke |
| App script tests | `apps/<id>/tests/*-test.sh`: Browser's requests against a stand-in web site (pages, cookies, forms, uploads, a sign-in, downloads); Car's USB stick, live sound, keys and Wi-Fi scripts; Car v2's USB stick, keys, Wi-Fi and directions scripts; IR Remote's code database; the Jellyfin app against a stand-in server; Pi-hole's helper against stand-ins for FTL, systemctl and Pi-hole's API; Reticulum's Cap LoRa-1262 driver against a pretend radio, real LXMF messages handed to its daemon (forged ones dropped, pictures and files named), and two of its daemons with the real Reticulum and LXMF swapping messages; Router's routing script against stand-ins; Sync's device addresses and USB backup | A broken helper script |
| Open every app | `tools/screenshots.sh`: drives the headless build through the home screen and every app, and every tool inside Net Tools and RF Tools, and saves a screenshot of each (uploaded as an artifact). Libretro plays a test-pattern core; AI gets a canned answer; RF Tools runs against a simulated radio | An app that crashes or hangs when opened |
| Apps as modules | Builds every app as a module and loads each into a ZeroShell that has none built in | A module with a missing symbol or the wrong app level |
| Install every app for real | On arm64 Debian trixie with Raspberry Pi's repository added, as on the device: builds the real packages, installs them all side by side with the real apt, then removes each and checks nothing is left | A dependency that doesn't exist, two apps that clash, leftovers after removal |
| Pi-hole for real | `apps/pihole/tests/pihole-live.sh build/apps`, in the same container: installs Pi-hole, starts Pi-hole's own FTL as the `pihole` user, downloads the real blocklist, then checks DNS answers, where it listens, pausing, the helper run as the home-screen user and the web admin's password | Pi-hole that doesn't start, doesn't block, or listens where it shouldn't |
| Reticulum for real | `apps/reticulum/tests/reticulum-live.sh build/apps`, in the same container: installs Reticulum, then runs its driver test, its incoming-message test and two of its daemons, as installed, on Debian's own Python as the home-screen user | A Reticulum or LXMF that doesn't work with Debian's Python or cryptography, a missing dependency |

The packages from that last job are attached to every pull request as the `zeroos-apps`
artifact, so you can try a change on a device before it merges:

```sh
sudo zeroos-apps install-file zeroos-app-<id>_*.deb
```

What CI can't check is the hardware: whether the GPS gets a fix, the LED strip lights, the car
takes the USB stick, the dongle tunes. Those lists are in each app's README. If you have the
hardware, working through one and reporting back is the most useful thing you can do.

## Repository layout

```
apps/<id>/              one folder per app
  <id>.cpp ...          its code
  app.cmake             lists it: name, icon, colour, place, sources, tests
  <id>.pkg              its package: name, summary, APP_VERSION, what it depends on, payload()
  files/                services, scripts and rules the package installs (optional)
  prepare.sh            fetches what the package needs at build time (optional)
  tests/                unit tests, and *-test.sh script tests (optional)
  README.md             how to use it, and how it works
apps/kit/               code shared by several apps (see the kit, above)
apps/rf/core/           RF Tools' radio side: the zrfd daemon, its client, DSP, simulators
base/                   the OS, pinned (a git submodule): the headers apps are built against
tools/
  build.sh              build every package and an index, for one app level
  assemble.sh           put a release together from several levels
  levels.sh             which ZeroOS versions to build for
  check-versions.sh     fail if an app changed but its version didn't
  sign-release.sh        sign the index with the release key
  screenshots.sh        open every app headless and save a picture of each
CMakeLists.txt          builds ZeroShell from base/ with every app here
.github/workflows/
  ci.yml                checks on every pull request
  release.yml           publishes a release
```

## Building it yourself

### Run it on a PC

You need Linux (or WSL) with CMake, a C++17 compiler and SDL2:

```sh
git clone --recurse-submodules https://github.com/hartj77-blip/CardPuter-Apps.4ME-U
cd CardPuter-Apps.4ME-U
sudo apt install cmake g++ libsdl2-dev zlib1g-dev
cmake -S . -B build/sim && cmake --build build/sim -j
./build/sim/zeroshell
```

That opens the home screen in a window, with the OS's three apps and every app here, running on
simulated hardware. The PC keyboard stands in for the Cardputer's. Optional extras:

```sh
sudo apt install libvncserver-dev freerdp3-dev   # Remote Desktop can really connect
sudo apt install librtlsdr-dev                   # RF Tools can use a real dongle
sudo apt install navit maptool xvfb               # Maps' test of a real route; ZS_MAPS_NAVIT=1 uses Navit in the simulator
```

To try RF Tools with a simulated radio:

```sh
ZRFD_BIN=$PWD/build/sim/bin/zrfd ZRF_SOURCE=sim ./build/sim/zeroshell
```

To build headless (no window) and run what CI runs:

```sh
cmake -S . -B build/headless -DZS_BACKEND=headless && cmake --build build/headless -j
ctest --test-dir build/headless --output-on-failure
tools/screenshots.sh build/headless build/screenshots     # a PNG of every app
```

| Build option | Values | |
| --- | --- | --- |
| `ZS_BACKEND` | `sim` (default), `headless`, `device`, `web` | SDL window, no window, the Cardputer's framebuffer and keyboard, or WebAssembly for the browser simulator (through the OS's `web/build.sh`) |
| `ZS_APPS_AS_MODULES` | `ON` / `OFF` | Build each app as a module. On by default for `device` |
| `ZEROOS_BASE` | a path | Build against another checkout of the OS instead of `base/` |

### Build the packages

Releases are built on arm64 Debian trixie. To build them yourself, on an arm64 Debian trixie
machine or container (a Raspberry Pi 4 or 5 on Raspberry Pi OS trixie works):

```sh
sudo apt install cmake g++ dpkg-dev curl gpg python3 pkgconf zlib1g-dev maptool osmium-tool libvncserver-dev freerdp3-dev librtlsdr-dev
sudo apt install git make patch golang-go        # Car: iPod mode's kernel driver and client
cmake -S . -B build/device -DZS_BACKEND=device
cmake --build build/device -j
tools/build.sh build/device build/apps           # every package, and the index, in build/apps
tools/build.sh build/device build/apps clock     # or only some apps
```

Maps' package needs the most: its `prepare.sh` downloads New York, New Jersey and Connecticut
from Geofabrik (about 650 MB), and building its map takes a few minutes and about 7 GB of memory
(a Raspberry Pi 5 with 8 GB, or a PC). Leave it out (`tools/build.sh build/device build/apps clock
...`) on a smaller machine.

Cross-compiling from x86 (`-DCMAKE_TOOLCHAIN_FILE=$PWD/base/cmake/aarch64-linux-gnu.cmake`)
still builds every module, but not Remote Desktop's viewer or RF Tools' daemon, so those two packages
can't be made that way.

## Work on an app

Each app is self-contained in its folder, so you can work on one without touching the others.

1. Edit the files in `apps/<id>/`.
2. Run it in the simulator (above).
3. Raise `APP_VERSION` in `apps/<id>/<id>.pkg`. A device only takes an update when the version
   goes up, and CI fails if you forget. A change only to `README.md` or `tests/` doesn't need it.
   A change to `apps/kit` needs it for each app that uses that file.
4. Open a pull request. CI attaches the packages, so you can try it on a device. When it merges,
   the new version is published by itself.

**Rename an app:** rename the folder, the `.cpp` and `.pkg` files and the id in `app.cmake`, then
add `REPLACES="<old id>"` to the new `.pkg`. Update all on a device then installs the new app in
place of the old one (AI was once called `zclaw`). The same folds one app into another: Maps has `REPLACES="gps"`, since the GPS app became a screen in it. The build leaves the replaced app out, even if the pinned OS still lists one by that id.

## Write a new app

1. Copy a small app, `apps/compass`, to `apps/<id>`. The id is lower-case letters, digits and
   `-`. Rename `compass.cpp` and `compass.pkg` to `<id>.cpp` and `<id>.pkg`.
2. In `app.cmake`, set the id, name, icon (an `LV_SYMBOL_*` or `ZS_ICON_*`, see the OS's
   `shell/src/ui/theme.h`), colour, factory function and `ORDER`, the place on the home screen.
   Lower comes first; these are taken:

   | Order | Apps |
   | --- | --- |
   | 10 to 91 | Terminal 10, Remote 20, Remote Desktop 25, Sync 30, Files 40, Notes 50, Recorder 55, AI 60, Browser 65, Media 70, Jellyfin 72, Grove 75, DigiCam 80, Car 90, Car v2 91 |
   | 110 to 190 | Tether 110, Router 115, Pi-hole 118, IR Remote 120, Maps 135, Mesh 140, Compass 150, Battery 160, Clock 170, Dock 180, System 190 |
   | 200 to 232 | the OS's Settings 210, Update 220 and Apps 230; Net Tools 220, Bjorn 228, Ragnar 230, Pwnagotchi 232 |
   | 300 and up | Dev Tools 300 to 330, ESP Flasher 340, Libretro 400, RF Tools 500 |

3. In `<id>.pkg`, set `NAME`, `SUMMARY` and `APP_VERSION="1.0.0"`, and `DEPENDS` for any Debian
   packages it needs. Everything it can set is under [The .pkg file](#the-pkg-file).
4. Write the app. A minimal one:

   ```cpp
   #include "apps/common.h"

   namespace zs {
   namespace {
   using namespace theme;

   class HelloApp : public App {
   public:
       void build(lv_obj_t* root) override {
           text_ = label(root, "Hello", &zs_font_20);
           lv_obj_center(text_);
       }
       bool on_key(uint32_t key) override {
           if (key != LV_KEY_ENTER) return false;
           lv_label_set_text(text_, fmt("Pressed %d times", ++n_).c_str());
           return true;
       }
   private:
       lv_obj_t* text_ = nullptr;
       int n_ = 0;
   };
   }  // namespace

   std::unique_ptr<App> make_hello_app() { return std::make_unique<HelloApp>(); }
   }  // namespace zs
   ```

5. Build the simulator. The app appears on the home screen; `tools/screenshots.sh` and CI pick it
   up by themselves.
6. Write a `README.md`: what it does, its keys, where it keeps files, what it needs, how it works,
   and what hasn't been checked on a device.
7. Add it to the tables in this README, and open a pull request.

Things that make an app fit in: keyboard only; nothing slow on the screen's thread; say what a
key does in the soft-key bar (`shell_set_actions()`); ask before deleting anything
(`shell_confirm()`); save your user's work as they go; and work, or say plainly what's missing,
in the simulator and on a device without the hardware. The OS's
[UX guide](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/UX.md) has the rest.

## Run your own app repository

You don't need this repository to publish apps for ZeroOS. A device can take apps from any
number of **sources**, listed in `/etc/zeroos/apps.sources`, most trusted first:

```
hartj77-blip/CardPuter-Apps.4ME-U     # this repository
hartj77-blip/CardPuter-OS.4ME-U       # the OS's releases, a fallback while apps finish moving
m5stack                               # M5Stack's app store
```

A source is one of:

- `owner/repo`: a GitHub repository whose **newest release** (not a draft or pre-release) holds
  `zeroos-apps.index` and the packages it lists. The device downloads
  `https://github.com/<owner>/<repo>/releases/latest/download/zeroos-apps.index`, and each
  package from the same place;
- an `https://` address that serves `zeroos-apps.index` and the packages next to it (any web
  server, GitHub Pages, a bucket). Plain `http://` isn't accepted;
- the address of a `.json` file, read as an M5Stack-style store (below).

Someone adds yours with **Apps > Tab > P > Add a GitHub repo** and your `owner/repo` or address,
or `sudo zeroos-apps add-source <owner/repo>`. It goes at the end of their list.
[The apps guide video](https://hartj77-blip.github.io/emu-cardputer-os.4me-u/videos/zeroos-apps-guide.mp4) shows adding, ordering and removing a source on the device.

### The easy way: start from this repository

Everything here works in a copy: the build, CI, the version check, the levels, the releases.

1. Create your repository from this one (fork it, or copy it with its `base` submodule).
2. Delete the app folders you don't want to publish, and add yours under `apps/`. A folder per
   app, exactly as in [Write a new app](#write-a-new-app). Keep `apps/kit` if any of your apps
   use it.
3. Give your apps **ids no other source uses**. When two sources offer the same id, the one
   higher in the device's list wins, and yours is added at the bottom, so an id that clashes
   with an app here is simply hidden. The Debian package names (`zeroos-app-<id>`) have to be
   unique on the device too. A prefix of your own (`jo-weather`) avoids both problems.
4. In your copy's GitHub settings, turn on Actions. On a fork, timed workflows stay off until you
   open the Actions tab and enable them; without that, your apps won't be rebuilt for new ZeroOS
   versions by themselves. The Release workflow needs permission to write releases (Settings >
   Actions > General > Workflow permissions > Read and write).
5. Merge a change, or run **Actions > Release > Run workflow**. Your newest release now holds the
   packages and the index, and your repository works as a source.

The release workflow watches the OS repository (`ZEROOS_REPO` in `tools/levels.sh`) and builds
for the levels its newest release and `main` use, so your apps follow ZeroOS just like these do.

### The minimal way: publish the files yourself

All a device needs is the index and the packages. The OS has the tool that makes both,
`image/apps/make-app-deb.sh`, which needs only bash and `dpkg-deb`:

```sh
# Your module, built against the OS's headers for the device's app level (here, 4)
ZEROOS_APP_ABI=4 ZEROOS_FILES=myapp/files \
  base/image/apps/make-app-deb.sh myapp/jo-weather.pkg out 1.0.0-abi4 build/jo-weather.so \
  >> out/zeroos-apps.index
```

It writes `out/zeroos-app-jo-weather_1.0.0-abi4_arm64.deb` and prints the package's block for the
index, which you append. Do that for each app, then publish everything in `out/` as a GitHub
release (or on a web server). Things to get right:

- **The level.** Build each module against the OS checked out at the release your users run, and
  set `ZEROOS_APP_ABI` to its `ZS_APP_ABI` (`shell/src/ui/app.h`). A device drops index blocks for
  any other level, and apt refuses the package anyway. When ZeroOS raises the level, build again
  and list both builds in one index (one block per level) until your users have updated.
- **arm64.** The module must be built for arm64. Cross-compiling works
  (`-DCMAKE_TOOLCHAIN_FILE=base/cmake/aarch64-linux-gnu.cmake`) unless your app links a library
  of its own, in which case build on arm64 Debian trixie.
- **The version goes up** with every change, or devices won't offer the update.
- **The checksum** in the index must be of the file you publish. Don't re-upload a package
  without writing the index again.

The block format and the rules a device applies to it are under [The index](#the-index).

### Apps that aren't modules: the M5 way

If your app is a standalone program (Python with pygame or Pillow, an SDL or LVGL program of its
own) rather than a ZeroShell module, package it the way M5Stack's store does: an ordinary Debian
package that puts a launcher entry, a `.desktop` file with `Name`, `Exec` and optionally
`Terminal=true`, in `/usr/share/APPLaunch/applications/`. ZeroOS lists each entry on the home
screen and hands it the screen when opened. It runs on M5's own system too. You can then:

- submit it to [CardputerZero/packages](https://github.com/CardputerZero/packages), M5's store,
  so it reaches every Cardputer Zero, whichever system it runs; or
- publish your own `registry.json` in the same format as M5's, and have people add its
  `https://` address as a source.

### What you're asking people to trust

Your users give your apps the same access as these: your packages' scripts run as root, and a
module runs inside ZeroShell. Say plainly in your README what each app installs, which
permissions it adds and what it sends over the network, as the
[security section](#security-and-what-you-are-trusting) here does. And keep the release
workflow, and who can merge, as tight as you would for anything that installs as root.

## The pinned OS

`base/` is a git submodule naming one commit of the OS repository. Pull requests are built
against it, and against OS `main` as a second check. Releases don't use the pin: they build
against the OS versions described under [App levels](#app-levels-staying-compatible-with-zeroos).
Move the pin when you want newer OS headers while developing:

```sh
git -C base fetch origin && git -C base checkout origin/main
git add base && git commit -m "Move the OS pin"
```

If `cmake` says the OS wasn't found, the submodule isn't checked out:

```sh
git submodule update --init base
```

## Licence and third-party code

This repository is MIT licensed, see [LICENSE](LICENSE). The apps stand on a lot of other people's
work, listed here with thanks. Each project keeps its own licence. If something of yours is used
and isn't listed, please [open an issue](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U/issues)
and it will be added. The OS underneath has [its own credits](https://github.com/hartj77-blip/CardPuter-OS.4ME-U#license-and-third-party-code).

### Code built into the apps

| Project | Used by | Licence |
| --- | --- | --- |
| [LVGL](https://github.com/lvgl/lvgl) 9.2.2 | Every app, through ZeroShell | MIT |
| [quirc](https://github.com/dlbeer/quirc) 1.2 | DigiCam's QR reader | ISC |
| The JPEG standard, [ITU-T T.81](https://www.w3.org/Graphics/JPEG/itu-t81.pdf) (its Annex K quantisation and Huffman tables), the AAN fast DCT (Arai, Agui and Nakajima, 1988) as in the [Independent JPEG Group](https://ijg.org)'s `jfdctflt.c`, [Exif 2.3](https://www.cipa.jp/std/documents/e/DC-008-2012_E.pdf), and Microsoft's [AVI RIFF reference](https://learn.microsoft.com/en-us/windows/win32/directshow/avi-riff-file-reference) | DigiCam's own JPEG encoder and decoder and its movie files, written from these (no code copied) | Standards and references |
| [stb_image.h](https://github.com/nothings/stb) v2.34 | Libretro's border pictures and covers, PNG and JPEG (vendored), Media's `.wsz` skins (its inflate), Browser's pictures in pages and Jellyfin's cover art (fetched at build time, same commit) | Public domain or MIT, see [apps/games/third_party](apps/games/third_party/README.md) |
| [curl](https://curl.se/) (part of ZeroOS, run as a program) | Browser's requests and downloads | curl licence (MIT-like) |
| [Chromium](https://www.chromium.org/) (not shipped: installed from Debian if you want Browser's full view, and run as a program over its [DevTools protocol](https://chromedevtools.github.io/devtools-protocol/)) | Browser's full view | BSD-3 and others |
| [ft8_lib](https://github.com/kgoba/ft8_lib) by Kārlis Goba, with [KISS FFT](https://github.com/mborgerding/kissfft) by Mark Borgerding | RF Tools' FT8 | MIT and BSD-3, see [apps/rf/files/THIRD_PARTY.md](apps/rf/files/THIRD_PARTY.md) |
| [libretro](https://github.com/libretro/libretro-common) API ([docs](https://docs.libretro.com)) | How Libretro talks to emulator cores (`apps/games/libretro_api.h`); credits in [its README](apps/games/README.md#credits) | MIT |
| [libvncclient](https://github.com/LibVNC/libvncserver), [FreeRDP 3](https://github.com/FreeRDP/FreeRDP) | Remote Desktop's VNC and RDP | GPL-2.0+, Apache-2.0 |
| [ipod-gadget](https://github.com/oandrew/ipod-gadget) and [ipod](https://github.com/oandrew/ipod) by Andrew Onyshchuk | Car's and Car v2's iPod mode: the kernel driver that makes the USB port look like an iPod, and the program that speaks the iPod's protocol. Built when the package is made (`apps/car/prepare.sh`, `apps/car2/prepare.sh`; the driver with one fix of ours, `ipod/driver.patch`) and shipped in it | MIT, see [apps/car/files/THIRD_PARTY.md](apps/car/files/THIRD_PARTY.md) and [apps/car2/files/THIRD_PARTY.md](apps/car2/files/THIRD_PARTY.md) for these and the Go code linked in |
| [Vosk](https://github.com/alphacep/vosk-api) (with Kaldi and OpenFST inside) and its [small English model](https://alphacephei.com/vosk/models) `vosk-model-small-en-us-0.15`, by Alpha Cephei | Car v2's Directions as text: hears spoken directions in what the Cardputer plays, on the Cardputer. Downloaded unchanged when the package is made (`apps/car2/prepare.sh`) and shipped in it | Apache-2.0, see [apps/car2/files/THIRD_PARTY.md](apps/car2/files/THIRD_PARTY.md) |

### Programs packaged whole

| Project | Used by | Licence |
| --- | --- | --- |
| [esptool](https://github.com/espressif/esptool) 4.7.0 by Espressif, from [PyPI](https://pypi.org/project/esptool/4.7.0/) (checked against its SHA-256), with its flasher stubs for every ESP32 chip | ESP Flasher writes, reads and erases boards with it, unchanged (`apps/flasher/prepare.sh`; only the `esptool` package is kept) | GPL-2.0-or-later (licence text in `/usr/share/doc/zeroos-app-flasher/`) |
| [Bjorn](https://github.com/infinition/Bjorn) by infinition (commit `61a4758`), with `cgi.py` and `telnetlib.py` from [CPython](https://github.com/python/cpython) 3.12.8 | Bjorn, run headless with two small changes | MIT; PSF. See [apps/bjorn/files/THIRD_PARTY.md](apps/bjorn/files/THIRD_PARTY.md) |
| [Pi-hole](https://pi-hole.net): [FTL](https://github.com/pi-hole/FTL) v6.9 (its arm64 release, checked against its SHA-256), the [core scripts](https://github.com/pi-hole/pi-hole) v6.6 (commit `f7c0220`) and the [web interface](https://github.com/pi-hole/web) v6.6.1 (commit `fb699c4`), by Pi-hole, LLC and contributors. FTL includes [dnsmasq](https://thekelleys.org.uk/dnsmasq/doc.html), [SQLite](https://sqlite.org), [CivetWeb](https://github.com/civetweb/civetweb) and more, credited in [FTL's repository](https://github.com/pi-hole/FTL) | Pi-hole, packaged as Pi-hole's installer lays it out. Updates and uninstall point to the Apps app, and the logrotate file is filled in (`apps/pihole/prepare.sh`) | EUPL-1.2 (licence texts in `/usr/share/doc/zeroos-app-pihole/`) |
| [Pwnagotchi](https://github.com/jayofelony/pwnagotchi) 2.9.5.8 by evilsocket, jayofelony and contributors (commit `43fc990`, the `noai` branch) | Pwnagotchi, run headless with small changes so it runs on Debian's Python packages and never renames or reboots the device (`apps/pwnagotchi/prepare.sh`) | GPL-3.0. See [apps/pwnagotchi/files/THIRD_PARTY.md](apps/pwnagotchi/files/THIRD_PARTY.md) |
| [bettercap](https://github.com/jayofelony/bettercap) (commit `16a9918`, the `pcapng` branch) and [pwngrid](https://github.com/jayofelony/pwngrid) (commit `913a03f`) by evilsocket and jayofelony, with the [Pwnagotchi caplets](https://github.com/jayofelony/caplets) (commit `3c90f78`) | Pwnagotchi's radio and peer-grid binaries. Built from source by `apps/pwnagotchi/prepare.sh` and shipped in the Pwnagotchi package; the caplets keep bettercap's API on loopback | GPL-3.0. See [apps/pwnagotchi/files/THIRD_PARTY.md](apps/pwnagotchi/files/THIRD_PARTY.md) |
| [Reticulum](https://github.com/markqvist/Reticulum) 1.6.2 and [LXMF](https://github.com/markqvist/LXMF) 1.3.2 by Mark Qvist, from PyPI ([rns](https://pypi.org/project/rns/1.6.2/), [lxmf](https://pypi.org/project/lxmf/1.3.2/), each checked against its SHA-256) | Reticulum's daemon runs them, unchanged (`apps/reticulum/prepare.sh`). ESP Flasher carries the same `rns` (only its `RNS` package) for `rnodeconf`, which sets up boards flashed with RNode firmware (`apps/flasher/prepare.sh`) | Reticulum License: MIT-style, with two restrictions on use (licence texts in `/usr/share/doc/zeroos-app-reticulum/` and `/usr/share/doc/zeroos-app-flasher/`) |
| [Ragnar](https://github.com/PierreGode/Ragnar) by PierreGode (commit `313ee7e`), a fork of Bjorn | Ragnar, unmodified apart from one deleted sample image (`web/screen.png`), started by our `zeroos_ragnar.py` | MIT. See [apps/ragnar/files/THIRD_PARTY.md](apps/ragnar/files/THIRD_PARTY.md) |

### Data and designs

| Work | Used by | Licence |
| --- | --- | --- |
| [Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB) (commit `d126fb1`) | IR Remote's code database | CC0-1.0, see [apps/ir/README.md](apps/ir/README.md#licence) |
| [Webamp](https://github.com/captbaritone/webamp)'s documentation of the Winamp skin layout (`skinSprites.ts` and its CSS) | Where Media finds each sprite in a classic Winamp skin. No Winamp skins are shipped; you bring your own, for example from the [Winamp Skin Museum](https://skins.webamp.org) | MIT |
| [OpenStreetMap](https://www.openstreetmap.org) data © OpenStreetMap contributors, New York, New Jersey and Connecticut extracts and outlines from [Geofabrik](https://download.geofabrik.de) | The map in Maps | ODbL-1.0, see [openstreetmap.org/copyright](https://www.openstreetmap.org/copyright) |
| [StevenBlack's unified hosts](https://github.com/StevenBlack/hosts) list, downloaded by Pi-hole on the device (not shipped) | Pi-hole's default blocklist, as Pi-hole's installer sets it | MIT |
| [Meshtastic](https://github.com/meshtastic/firmware)'s board config for the Cardputer Zero | Mesh's settings for the Cap LoRa-1262, and the pins Reticulum's cap driver uses | GPL-3.0 |
| [RNode firmware](https://github.com/markqvist/RNode_Firmware) by Mark Qvist, and Semtech's [SX1262 datasheet](https://www.semtech.com/products/wireless-rf/lora-connect/sx1262) | Reticulum's Cap LoRa-1262 driver is written from them: RNode's over-the-air format, the radio's commands and errata (no code copied) | GPL-3.0; reference |
| [Meshtastic's protobuf definitions](https://github.com/meshtastic/protobufs) | Mesh's protocol code is written from them, and its tests' messages are made from them (`apps/mesh/tests/vectors.h`) | GPL-3.0 |

### Programs the apps install

Apps install these from Debian, Raspberry Pi or the project's own repository, as published, each
under its own licence.

| Program | Used by |
| --- | --- |
| [Meshtastic](https://meshtastic.org) `meshtasticd` (GPL-3.0), from [Meshtastic's openSUSE repository](https://download.opensuse.org/repositories/network:/Meshtastic:/beta/) | Mesh |
| [Tailscale](https://github.com/tailscale/tailscale) (BSD-3), from [Tailscale's repository](https://pkgs.tailscale.com/stable/); [mosh](https://mosh.org) | Remote (Router uses Remote's) |
| [Syncthing](https://github.com/syncthing/syncthing) (MPL-2.0) | Sync |
| [gpsd](https://gpsd.io) | Maps |
| [LAME](https://lame.sourceforge.io) (LGPL-2.0+) | Car's USB live sound |
| [Navit](https://www.navit-project.org) (GPL-2.0, its maptool too, when the package is built), [Xvfb](https://www.x.org), [eSpeak NG](https://github.com/espeak-ng/espeak-ng) (GPL-3.0) | Maps: Navit plans the routes, Xvfb gives it a screen in memory, eSpeak NG speaks the turns |
| [mpv](https://github.com/mpv-player/mpv) and libmpv | Media, Jellyfin |
| [libretro](https://www.libretro.com) cores: Nestopia, Gambatte and mGBA from Debian; more downloaded when you ask, from [libretro's buildbot](https://buildbot.libretro.com) | Libretro. Each core has its own licence; a few, such as Snes9x and Genesis Plus GX, are for non-commercial use only |
| [rtl-sdr](https://osmocom.org/projects/rtl-sdr/wiki), [rtl_433](https://github.com/merbanan/rtl_433), [multimon-ng](https://github.com/EliasOenal/multimon-ng), [Hamlib](https://github.com/Hamlib/Hamlib), [SoX](https://sourceforge.net/projects/sox/) | RF Tools; SoX also Recorder and Clock (the timer's beeps) |
| [nmap](https://nmap.org), [arp-scan](https://github.com/royhills/arp-scan), [mtr](https://github.com/traviscross/mtr), dig, [tcpdump](https://www.tcpdump.org), dnsmasq, nftables | Net Tools, Router |
| [tmux](https://github.com/tmux/tmux), [micro](https://github.com/zyedidia/micro), git, gcc, Lua, SQLite | Terminal, Dev Tools |
| gvncviewer, usbmuxd, mtools, v4l-utils and ir-keytable, rpicam-apps | Remote Desktop, Tether, Car and Car v2, IR Remote, DigiCam |

### Services the apps can talk to

These are other people's services. An app only talks to one when you use it, with your own account
or key.

| Service | Used by |
| --- | --- |
| [Anthropic](https://www.anthropic.com), [OpenAI](https://openai.com), [Google Gemini](https://ai.google.dev), [OpenRouter](https://openrouter.ai), [Groq](https://groq.com), [Mistral](https://mistral.ai), [Ollama](https://ollama.com) and other OpenAI-compatible servers | AI |
| [Jellyfin](https://jellyfin.org) (your own server, through its [API](https://api.jellyfin.org)) | Jellyfin |
| [Tailscale](https://tailscale.com) or your own [Headscale](https://headscale.net) | Remote, Router |
| [Cloudflare DNS](https://1.1.1.1) (`1.1.1.1`), or the upstream DNS servers you choose in Pi-hole's web admin; GitHub, for the blocklist | Pi-hole |
| [DuckDuckGo Lite](https://lite.duckduckgo.com/lite/) | Browser's search |
| A Reticulum internet hub you choose (lists on [directory.rns.recipes](https://directory.rns.recipes) and [rmap.world](https://rmap.world)), only when you turn **Internet hub** on | Reticulum |
| [Reddit](https://www.reddit.com) (its own site, loaded by Chromium when you open a Reddit address) | Browser's Reddit reader |
| [LauncherHub](https://api.launcherhub.net/firmwares?category=cardputer) (`api.launcherhub.net`), the firmware catalog of [M5Launcher](https://github.com/bmorcelli/Launcher) by bmorcelli; the firmware files themselves from [M5Stack's M5Burner](https://docs.m5stack.com/en/download) storage or their authors' GitHub releases; [M5Launcher's releases](https://github.com/bmorcelli/Launcher/releases) on GitHub | ESP Flasher. The firmware is other people's, downloaded unchanged; see [Is the firmware safe?](apps/flasher/README.md#is-the-firmware-safe) |
| [Meshtastic](https://meshtastic.org)'s API (`api.meshtastic.org`: its boards and releases) and release server (`release.meshtastic.org`: each board's firmware files and manifest), the ones its [web flasher](https://flasher.meshtastic.org) uses | ESP Flasher's Get Meshtastic. Meshtastic's firmware (GPL-3.0), downloaded unchanged |
| [RNode firmware](https://github.com/markqvist/RNode_Firmware)'s [GitHub releases](https://github.com/markqvist/RNode_Firmware/releases) by Mark Qvist (`release.json` and `rnode_firmware_<board>.zip`) | ESP Flasher's Get RNode for Reticulum. The firmware (GPL-3.0), downloaded unchanged |

### References

- The BCM2835 ARM Peripherals manual, the Linux kernel's `bcm2835_smi` driver and
  [Jeremy Bentham's SMI write-ups](https://iosoft.blog) for how Grove drives an LED strip, and
  [rpi_ws281x](https://github.com/jgarff/rpi_ws281x) for how it takes DMA memory from the VideoCore.
- M5Stack's [CardputerZero device tree](https://github.com/m5stack/m5stack-linux-dtoverlays/tree/main/modules/CardputerZero)
  and [Cardputer Zero docs](https://docs.m5stack.com/en/CardputerZero), for the Grove port's wiring,
  its UART/I2C switch (`grove_fun`) and its 5 V switch (`grove_5v_out`).
- M5Stack's [M5Unit-Scroll](https://github.com/m5stack/M5Unit-Scroll) library (MIT) for the Unit
  Scroll's registers, and its docs for the [Unit Scroll](https://docs.m5stack.com/en/unit/UNIT-Scroll)
  and the [Unit Dual Button](https://docs.m5stack.com/en/unit/dual_button) (which button is on
  which wire), for Grove's controls. No code is copied from the library.
- [libretro's overlay borders](https://github.com/libretro/overlay-borders), suggested in the
  [Libretro guide](apps/games/README.md) as borders you can add.
- [libretro-thumbnails](https://github.com/libretro-thumbnails), the box art Libretro's Get covers
  downloads when you ask (not shipped), named as the [No-Intro](https://no-intro.org) and
  [Redump](http://redump.org) game lists name games.
- The [ADIF](https://adif.org) logbook format and the ITU Region 2 band plan, for RF Tools.
- The [GPX 1.1](https://www.topografix.com/GPX/1/1/) format, for GPS tracks.
- [M5Launcher](https://github.com/bmorcelli/Launcher)'s source (`src/onlineLauncher.cpp`, its boards' `OTA_TAG`s
  and release names) for how LauncherHub's API is asked and which board names it uses, and
  Espressif's [image format](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/firmware-image-format.html)
  docs for what ESP Flasher reads from a `.bin` file's header (and the SHA-256 an app image carries).
- Meshtastic's [web flasher](https://github.com/meshtastic/web-flasher) (GPL-3.0) for where a fresh
  Meshtastic install writes each file and how its manifests and partition names are read, and
  Reticulum's `rnodeconf` (`RNS/Utilities/rnodeconf.py`) for the RNode boards, their EEPROM codes,
  esptool options and offsets, and how a board is set up after flashing. No code is copied.
