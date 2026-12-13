# Libretro

**Libretro** plays your games for classic consoles on the built-in screen, or on a TV or monitor on
the HDMI port. It runs the emulators as **[libretro](https://www.libretro.com) cores**: the same
emulator cores RetroArch uses, loaded by an app built for the Cardputer's 320 x 170 screen and
keyboard. Two players (up to four) can play with gamepads. Install it from the **Apps** app.

Only play games you own. ZeroOS comes with no games and no console BIOS files.

## Why not RetroArch itself?

RetroArch draws with OpenGL, and the built-in screen is a small SPI panel with no GPU behind it.
RetroArch also expects a gamepad and a big screen for its menus. So Libretro is a small frontend of
its own that runs the same libretro cores, scales each picture to fit the panel, and uses the
keyboard. A core you download for Libretro is a normal libretro core, and the save files are the
usual `.srm` battery saves.

Libretro plays on a TV itself (see [On a TV](#on-a-tv)). In Dock mode ([Dock](../dock/README.md))
you can also run RetroArch (`sudo apt install retroarch`), with the cores Libretro installed.

## Consoles

| Console | Folder in `~/Games` | Files | Core |
| --- | --- | --- | --- |
| NES / Famicom | `nes` | `.nes .fds .unf` | Nestopia (comes with Libretro), FCEUmm |
| Game Boy | `gb` | `.gb` | Gambatte (comes with Libretro), mGBA |
| Game Boy Color | `gbc` | `.gbc` | Gambatte, mGBA |
| Game Boy Advance | `gba` | `.gba` | mGBA (comes with Libretro) |
| Super Nintendo | `snes` | `.sfc .smc` | Snes9x 2010 |
| Mega Drive / Genesis | `md` | `.md .gen .smd .bin` | Genesis Plus GX, PicoDrive |
| Master System / Game Gear | `sms` | `.sms .gg .sg` | PicoDrive, Genesis Plus GX |
| PC Engine / TurboGrafx-16 | `pce` | `.pce` | Beetle PCE Fast |
| Atari 2600 | `a26` | `.a26` | Stella 2014 |
| PlayStation | `psx` | `.cue .chd .pbp .m3u` | PCSX ReARMed |
| WonderSwan | `ws` | `.ws .wsc` | Beetle WonderSwan |

Unzip games first: cores here read the plain file, not a `.zip`. PlayStation games need the `.cue`
and its `.bin` files side by side; for a game on several discs, an `.m3u` that lists them is
shown instead. PCSX ReARMed has its own BIOS built in. A real one in `~/Games/system/` is used if
it's there, and some games need it.

## Getting games on

Games opens with a folder for each console in `~/Games`. Copy your files in with:

- **Files**, from a USB stick
- **Sync** (Syncthing), from a folder on your PC
- **Remote**'s Taildrop, then move them from `~/Downloads`
- `scp game.gba pi@cardputer.local:Games/gba/` from a PC

## Cores

NES, Game Boy, Game Boy Color and Game Boy Advance work as soon as Libretro is installed: their
cores come from Debian with it. For the other consoles, open **Cores** from the menu (**Tab**,
then **C**, or **Ctrl + C**) and press **Enter** on one to download it from libretro's nightly
builds (buildbot.libretro.com, about 1 to 3 MB each). Downloaded cores go in `~/Games/cores`;
**Remove** in the menu (**D**), or **Del**, removes one after asking. Removing the Libretro app keeps
your games, saves, covers and downloaded cores.

**How safe is a downloaded core?** A core is a program that Libretro runs with your user's rights,
so the download is kept narrow: https only, from the fixed address `buildbot.libretro.com`,
following no redirects; unpacked aside and moved into place only when it is a whole Linux
library; into `~/Games/cores`, which only you can write to. What it can't do is check the core
against a known fingerprint: libretro's nightly builds change every day and come with no
published checksums or signatures. So you trust libretro's build server (and its https
certificate) for each core you download, as RetroArch users do. Cores from Debian (the ones
Libretro installs, or `sudo apt install libretro-...`) are checked by apt's signatures and are
the safer choice where one exists.

The library, a console's games and the cores are lists: type to find a row, or press its number
(1 to 9). The bar along the bottom of the screen shows the keys. In a console's games, **Delete
save** in the menu (**D**) deletes the focused game's battery save and save states, after asking.

## Covers

Once a console has covers, its list of games is narrower and the focused game's box art shows on
the right. A game without one shows its name there instead.

<img src="../../docs/screens/games.png" width="480" alt="A console's list of games with the box art of the focused game beside it">

Covers live in `~/Games/covers/<console>/` (the folder names from the table above), named like the
game file without its extension: `Metroid Fusion (USA).png` for `Metroid Fusion (USA).gba`. PNG
or JPEG (`.png`, `.jpg`, `.jpeg`), any size up to 4096 x 4096; it's shrunk to fit and keeps its shape.

**Get covers.** In a console's games, **Get covers** in the menu (**G**) downloads the missing
ones from [libretro-thumbnails](https://github.com/libretro-thumbnails), the box art RetroArch
shows. The top right counts the games as it goes (`covers 3 of 20`); leaving the page or starting
a game stops it, and the covers found so far stay. A picture of your own is never replaced: only
games with no cover are looked up.

It finds a game by its file's name, so name your files as the
[No-Intro](https://no-intro.org) (cartridges) and [Redump](http://redump.org) (discs) lists do,
as most collections already are: `Tetris (World) (Rev 1).gb`, `Sonic The Hedgehog (USA, Europe).md`.
For a name with no `(...)` tags it also tries the common regions (`Tetris (World)`,
`Tetris (USA)`, `Tetris (USA, Europe)`, `Tetris (Europe)`, `Tetris (Japan)`), and for an `.m3u`
its first disc. A Game Boy game is looked for with Game Boy Color art too, and the other way
round. In a name, `&`, `*`, `/`, `:`, `` ` ``, `<`, `>`, `?`, `\` and `|` are each `_`, as in RetroArch. A game it can't find,
put a picture in yourself.

The downloads come over https from `raw.githubusercontent.com` (GitHub, where libretro keeps the
thumbnails), following no redirects, at most 16 MB each, into your `~/Games/covers`. They are
pictures, read by the app's own PNG reader, never run. GitHub's copy is used rather than libretro's
own thumbnail server (`thumbnails.libretro.com`), which answered "not found" for every cover tried
when this was made (2026-12-07).

You can also copy any `<name>_libretro.so` built for arm64 into `~/Games/cores` yourself. Games
uses a core it knows for a console (see the table above). A copy in `~/Games/cores` is used
before the system one.

## Playing

<img src="../../docs/screens/games-running.png" width="480" alt="A game running full screen, with a note that it carried on where you left off">
<img src="../../docs/screens/games-menu.png" width="480" alt="The menu over a running game: Resume, Save state, Load state, Swap players 1 and 2, Play on TV">

| Key | |
| --- | --- |
| W A S D (or the arrow keys) | D-pad |
| K / J | A / B |
| I / U | X / Y |
| Q / E | L / R |
| Enter / Space | Start / Select |
| Backspace (Del), held | Fast forward (3x) |
| Esc | Menu: Resume, Save state, Load state, Swap players 1 and 2, Play on TV, Border, Picture, Size, Carry on next time, Reset, Quit game |

While a game plays it has every key, and there is no bar along the bottom: Esc opens its menu.
Holding Esc goes home, as everywhere in ZeroOS, and keeps the game's moment to carry on from.

On a full-size keyboard, X and Z are A and B too. Hold several keys at once: Libretro reads the
keyboard directly, so you can run and jump.

**Gamepads** work as well: USB, or Bluetooth. Pair a Bluetooth one once in the Terminal: turn on
Bluetooth in **Settings**, put the gamepad in pairing mode, then run `bluetoothctl`, and in it
`scan on`, then `pair`, `trust` and `connect` with the gamepad's address. Buttons follow the usual
layout, the d-pad or left stick moves, Home/Guide opens the menu, and holding the right stick in
fast forwards. A gamepad that connects
mid-game is picked up within a couple of seconds.

**No keyboard needed.** Once Libretro is open, a gamepad does everything: in the lists of consoles
and games the d-pad moves (hold it to keep going), A (or Start) opens or starts, and B goes back;
B on the first list leaves Libretro. In a game, Home opens the menu, where the d-pad, A and B work the
same way (B goes back to the game). Only pairing a gamepad and opening Libretro from the home screen
still need the Cardputer's keys.

**Two players (or more).** Pair two gamepads the same way, and each one is a player of its own:
the first to connect is player 1, the next player 2, then 3 and 4. A note on the screen says which
player a gamepad that connects mid-game is. The keyboard is always player 1, so the keyboard and
one gamepad can play together: choose **Swap players 1 and 2** and the gamepad becomes player 2.
That menu row also fixes the wrong gamepad being player 1. A Bluetooth gamepad that drops out and
comes back gets its player back, if nobody has taken it meanwhile.

Libretro tells every core it has four players, and plugs a joypad into ports 1 and 2. Players 3 and 4
need a core that sets up a multitap itself (some SNES and PC Engine cores have it as a core
option, which Libretro leaves at the core's default), so most games are one or two players.

**Saves.** Games with a battery save (most RPGs) are saved as they are played and when you quit,
in `~/Games/saves/<game>.srm`. **Save state** stores the exact moment in
`~/Games/states/<game>.state` (one per game); **Load state** goes back to it. Turning the screen
off, or putting the Cardputer face down, pauses the game.

**Carry on where you left off.** Quitting a game keeps the moment you quit at, in
`~/Games/states/<game>.resume.state`, and starting it again carries on from there. **Reset** in
the menu starts the game over, loaded afresh (its battery save is kept); **Carry on next time:
Off** turns this off.

Master System and Game Gear games use PicoDrive when it's installed: Genesis Plus GX's save
states for them load as a blank screen (its nightly build of 2026-11-26), so with it Save state
and carrying on don't work for these two. Genesis Plus GX still plays them, and Mega Drive.

**Sound** plays through the speaker or headphones at the system volume, and Mute in **Settings**
mutes it. If the sound system stops or restarts during a game, the game's sound comes back by
itself within a couple of seconds.

## How well it runs

The Cardputer Zero has a quad-core 1 GHz Arm Cortex-A53. Measured on one (2026-11-29, ZeroOS
0.9.9, the **Saver** power profile, so the CPU ran at 700 to 800 MHz). Speed is from the sound
the game made (100% is full speed); CPU is how much of one core the game took:

| Console | Core | Game | Speed | CPU |
| --- | --- | --- | --- | --- |
| NES | Nestopia | The Legend of Zelda | 101% | 82% |
| Game Boy / Color | Gambatte | Wario Land, Link's Awakening DX | 100% | 56 to 60% |
| Game Boy Advance | mGBA | Advance Wars 2, Metroid Fusion | 101% | 67 to 74% |
| Super Nintendo | Snes9x 2010 | Contra III, Super Mario World | 101% | 87% |
| Game Gear | PicoDrive / Genesis Plus GX | Sonic 2, Streets of Rage 2 | 101% | 55 to 59% |
| PC Engine | Beetle PCE Fast | Alien Crush | 101% | 70% |
| PlayStation | PCSX ReARMed | Crash Bandicoot 3 | 100% | 75% |
| WonderSwan | Beetle WonderSwan | Side Pocket | 98% | 96% |

Everything ran at full speed except WonderSwan, which is at the limit on Saver: use the
**Performance** power profile in **Settings > Battery & power** for it, and for demanding
Super Nintendo and PlayStation games. bsnes-mercury is too slow here; use Snes9x 2010.

The screen redraws at 60 frames a second while a game is on (30 for the rest of ZeroOS).

## On a TV

Plug a TV or monitor into the HDMI port, start a game, and it plays on the TV. Plugging the TV in
mid-game works too: within a second the picture moves over, and unplugging brings it back to the
built-in screen. The built-in screen says "Playing on the TV"; the menu (**Esc**, or Home on a
gamepad) shows on both, and the notes ("State saved", "Gamepad connected: player 2") show on the
TV as well. **Play on TV: Off** in the menu keeps the game on the built-in screen.

The TV runs at 720p (or its preferred mode up to 1080p when it has no 720p). The picture is scaled
up by a whole number where that fills most of the screen, so the pixels stay sharp and square
(NES 3x, Game Boy 5x, GBA 4x on 720p), else to the TV's height, in the console's own shape with
black bars beside it. Border and Picture only change the built-in screen.

| | |
| --- | --- |
| Sound | Stays on the Cardputer's speaker or headphones, not the TV |
| Dock mode | Has the HDMI port while it runs: leave Dock mode first, or Libretro says so |
| Plugging in mid-game | Needs a ZeroOS newer than 0.5.1. Older ones open the Dock app when a monitor is plugged in, which closes the game (it carries on from there next time). With a TV plugged in before you start, any ZeroOS works |

How it works: Libretro draws to the HDMI output with kernel modesetting (DRM dumb buffers, no GPU and
no desktop), from the emulator thread, page-flipping between two buffers. The built-in LCD is a
separate DRM card, so ZeroShell keeps drawing there. While Libretro is open it writes its process id
to `$XDG_RUNTIME_DIR/zeroos-hdmi-app`, which tells ZeroShell not to open Dock over the game.

**To confirm on a device:** the picture on a real TV (720p and 1080p-only monitors), how much CPU
the scaling takes at 60 frames a second, and that the console comes back on the TV after a game.

## Picture and borders

The picture is scaled to fit the screen, keeping its shape. **Size: Fill screen** (the default)
makes it as big as the screen takes: a Game Boy picture (160 x 144) is shown at 189 x 170, a Game
Boy Advance one at 255 x 170. **Size: Real size** shows the handhelds' pictures (Game Boy, Game
Gear, WonderSwan, Game Boy Advance) at their own size instead, smaller but with every pixel the
same size. Bigger pictures (NES, Super Nintendo, Mega Drive, PlayStation) fill the height either
way. **Picture: Smooth** (the default) blends neighbouring pixels
as it shrinks them, so thin lines and small text stay readable; **Picture: Sharp** keeps hard
pixel edges but drops some rows and columns.

The space around the picture has a **Border**. Press **Esc** and Enter on **Border** to change it:

| Border | |
| --- | --- |
| Frame (the default) | A case in the console's colours around a recessed screen: a power light and speaker slots on the handhelds, trim lines on the others |
| Glow | The colours at the edges of the picture, spread out and dimmed into the bars, like a TV with ambient light. It follows the game |
| Image | A border picture of your own (below). Without one, the Frame is shown |
| Off | Black |

**Border pictures.** Put PNG pictures in `~/Games/borders`. For each game, Games uses the first
it finds of:

1. `<game>.png`, named like the game file without its extension (`Tetris (World).png`)
2. `<console>.png`, using the folder name from the table above (`gb.png`, `nes.png`, `snes.png`...)
3. `default.png`

A picture with a see-through window in the middle is scaled so that the window sits on the game's
picture. That's how ready-made bezels and borders work, so they can be used as they are: the
console bezels from libretro's
[overlay-borders](https://github.com/libretro/overlay-borders) collection (1920 x 1080, made for
a 4:3 picture), or a Super Game Boy border (256 x 224, with a 160 x 144 window). The screen is
wider and shorter than a TV, so the top and bottom of a Super Game Boy border are cut off. A
picture without a window fills the whole screen, behind the game. Any size up to 4096 x 4096
works, and see-through parts are drawn black. Pick a bezel made for the console's own picture
shape: a 4:3 TV bezel around a Game Boy picture leaves black gaps beside it.

Border, picture, carry-on and TV settings are kept in `~/Games/settings` for every game.

## Credits

This app is named after what it runs. It is ZeroOS's own frontend for
[libretro](https://www.libretro.com), and it is not made or endorsed by the libretro team.

| Part | Where it comes from | Licence |
| --- | --- | --- |
| The libretro API | The constants and structs in `libretro_api.h` are libretro's own, from [`libretro.h`](https://github.com/libretro/libretro-common/blob/master/include/libretro.h) ([API docs](https://docs.libretro.com/development/cores/developing-cores/)) | MIT |
| [Nestopia UE](https://github.com/libretro/nestopia) | NES core that comes with the app, Debian's `libretro-nestopia` | GPL-2.0 |
| [Gambatte](https://github.com/libretro/gambatte-libretro) | Game Boy / Color core that comes with the app, Debian's `libretro-gambatte` | GPL-2.0 |
| [mGBA](https://mgba.io) | Game Boy Advance core that comes with the app, Debian's `libretro-mgba` | MPL-2.0 |
| Downloaded cores | [libretro's nightly builds](https://buildbot.libretro.com/nightly/linux/) | Each core's own licence, listed in its [core info file](https://github.com/libretro/libretro-core-info) |
| Borders | Suggested from libretro's [overlay-borders](https://github.com/libretro/overlay-borders), not shipped | That repository's |
| [stb_image.h](https://github.com/nothings/stb) | Reading PNG and JPEG border pictures and covers, vendored ([third_party](third_party/README.md)) | Public domain or MIT |
| Covers | Downloaded when you ask from [libretro-thumbnails](https://github.com/libretro-thumbnails) (the RetroArch box art collection), not shipped. Game names as [No-Intro](https://no-intro.org) and [Redump](http://redump.org) give them | The box art belongs to its publishers; libretro-thumbnails collects it for use in frontends |

The app loads each core from its own file at run time (`dlopen`) and contains none of their code. RetroArch is
libretro's own frontend; see [Why not RetroArch itself?](#why-not-retroarch-itself).
