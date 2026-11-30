# Maps

A map of New York, New Jersey and Connecticut for the car that works with no internet, with spoken
turn-by-turn directions. It is one map of the three states, so routes cross the state lines: Princeton
to Times Square, Hoboken to New Haven, Stamford to Albany.
Type an address, a street or a town (or "gas", "food", "parking"), and Maps shows you the route,
then guides you: the next turn, and the turn after it, said as you get there. It also shows how fast you're going, the road you're on and its speed limit.

Everything comes with the app, made from [OpenStreetMap](https://www.openstreetmap.org) data
(© OpenStreetMap contributors, [ODbL](https://www.openstreetmap.org/copyright)). Nothing is downloaded
while you use it. The routes are planned by [Navit](https://www.navit-project.org), running in the
background; what you see is this app's own.

For your position it needs a GPS module: a Cap LoRa-1262 on the expansion port (it has GPS), a
Grove GPS unit, or a USB GPS dongle. Power the Cardputer off before you plug one in. The OS's
[expansion guide](https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/main/docs/EXPANSION.md) has
the details. Maps sets up the receiver itself (gpsd). Without one, Maps is still a map you can
scroll around, and it can show you a route from the middle of the screen.

Maps also has the GPS screen that used to be the separate GPS app: your position, satellites,
saving the spot you're at, and recording a track (see [Position and tracks](#position-and-tracks)).
Installing or updating Maps replaces the GPS app.

## Directions

1. Press **G** (Go to) and type. Every word you type must start a word of the place: `nassau`,
   `new haven`, `washington st hob`. Towns come first, then streets, the nearest first.
   Start with a house number for an address: `350 5th ave manh`, `100 washington st hob`,
   `20 nassau st`. The addresses come first (with a house icon), nearest first, then the street
   itself, in case that number isn't on the map. The search waits until you pause typing.
   `gas`, `food` (or `coffee`, `restaurant`) and `parking` list the nearest of those; add a
   word to narrow it down (`gas princeton`, `wawa`). Results come in groups: addresses, gas,
   food and parking, places, streets.
2. Pick one with the arrows and press **Enter**. Before you type, Go to lists your saved places
   (Home, Work and the rest), then the places you went to last.
3. **The preview:** Maps plans the route (a few seconds) and shows all of it, with when you'd
   arrive, how long it takes and how far it is. **F** switches between the fastest and the
   shortest route. **L** lists every turn. **Enter** starts; **Esc** cancels.

**Saved places:** in Go to, on any place in the list, **Tab > H** saves it as Home, **Tab > W**
as Work, and **Tab > S** to your saved places; **Tab > D** removes a saved one. On the map, **H**
gives directions home straight away (with the preview), and **Tab > K** to work.

While you drive:

| Where | Shows |
| --- | --- |
| Along the top | The next turn: a big arrow, how far, and what to do ("Turn right into Bridge Street"). When another turn comes soon after it (within 400 m), a small "then" arrow on the right |
| Along the bottom | Your speed and the speed limit on the left; when you'll arrive, how long it will take and how far is left on the right |

The map zooms itself as you drive: in close at low speed and before a turn, further out on the
highway. A zoom you choose with **-** or **=** holds for 20 seconds. **Z** turns this off and on.

You'll hear each turn twice: about half a minute before it ("In 500 feet, turn right into Bridge
Street") and as you get there. **V** turns the voice off and on. If you take another way, Navit
plans a new route from where you are, within a second or two. When you get there, Maps says so and
the directions end.

**L** lists every turn of the route: its arrow, how far after the turn before, and what to do. While you
drive, the next turn is picked out (with how far it is from you) and the turns you've passed are dim;
**Esc** goes back to the map. **X** stops the directions (it asks first). Directions that were going when you left Maps carry on
when you open it again.

The voice comes out wherever the sound goes: the speaker, headphones, or the car stereo through the
[Car app](../car/README.md)'s Bluetooth.

## Position and tracks

**P** (or **Tab > Position and tracks**) opens the GPS screen. **Esc** goes back to the map.

| Shown | |
| --- | --- |
| Top line | Starting, looking for satellites, 2D fix or 3D fix; REC with the distance and time while a track records |
| Latitude, longitude | In degrees, to six places |
| Altitude | Only with a 3D fix |
| Speed, Heading | Heading once you're moving faster than about 2 km/h |
| Accuracy | The receiver's own estimate |
| Satellites | Used of seen |
| UTC | The time from the satellites |

| Key | Does |
| --- | --- |
| **Enter** (on the map: **Tab > S**) | Save this spot: a line in `~/Documents/waypoints.txt` with the time, position and altitude |
| **R** (on the map too) | Start or stop recording a track, as GPX in `~/Documents/Tracks/` |

**Tracks keep recording** after you leave Maps, with the screen off, until you press **R** again.
The map shows REC in red at the top left while one records. A track that never got a fix is saved
empty, and Maps says so. GPX opens in almost any map app, and **Sync** copies Documents to your PC.

A first fix outdoors takes about 30 seconds; indoors, often never. The expansion port is powered
only while Maps is open (or a track records, or Mesh is on), so each time you open Maps the
receiver starts afresh.

Mesh's **GPS** button opens Maps straight on this screen (`shell_open_app("maps", "gps")`).

## Colours

**T** goes round automatic, day and night. Automatic (the default) uses the day colours while the
sun is up where the map is, and the night colours from a little after sunset, worked out from the
date and time ([sun.h](sun.h)), so it needs no light sensor. In towns, zoomed in, buildings are drawn.

## On screen

| Where | Shows |
| --- | --- |
| Top left | What the GPS is doing, until it has a position: starting, looking for satellites, or that you're outside the map |
| Top right | A compass: the red end points north |
| Middle | You: an arrow pointing the way you're going, or a dot when you're standing still |
| Bottom left | Your speed, and the speed limit of the road you're on in a white sign, when OpenStreetMap knows it. Your speed turns red when it is more than 5 mph (8 km/h) over the limit |
| Bottom middle | The name (or number) of the road you're on; with directions, when you'll arrive |
| Bottom right | The scale |

The map turns so that the way you're going is up, and shows more of the road ahead than behind.
**N** keeps north up instead. The screen stays on while you're moving faster than a walk.

## Keys

| Key | Does |
| --- | --- |
| **G** | Go to: find an address, a street, a town, gas, food or parking, or a saved place, and get directions there |
| **H** | Directions home (once you've saved Home) |
| **F** | In the route preview: fastest or shortest route. **Enter** starts, **Esc** cancels |
| **Z** | Automatic zoom off and on |
| **P** | Position and tracks: the GPS screen |
| **R** | Start or stop recording a track |
| **L** | The directions as a list: every turn of the route |
| **X** | Stop the directions |
| **-** and **=** | Zoom out and in. The zoom you choose while following is kept for next time |
| Arrows (or **W A S D**) | Look around. The map stops following you |
| **Enter** | Follow me again |
| **N** | North up, or the way you're going up |
| **Tab** | The menu: also **K** directions to work, **S** save this spot, **V** voice on or off, **T** colours (automatic, day, night), **U** miles or kilometres, **I** about this map |
| **Esc** | Home (in Go to: clear what you typed, then back to the map) |

Miles are the default on a US map. The last place you were is remembered, so the map opens there
before the GPS has a fix.

## Where things are

| Path | What |
| --- | --- |
| `/usr/share/zeroos/maps/ny-nj-ct.zmap` | The map the app comes with, with its buildings (about 370 MB) |
| `/usr/share/zeroos/maps/ny-nj-ct.search` | Go to's list of towns, streets, gas stations, food and parking (about 28 MB) |
| `/usr/share/zeroos/maps/ny-nj-ct.addr` | Go to's house numbers (about 120 MB) |
| `/usr/share/zeroos/maps/ny-nj-ct.navit` | The roads, for Navit to plan routes on (about 85 MB) |

That is about 600 MB on the SD card (the download is smaller, compressed). The map files stay on
the card: the app reads only the parts it needs, so they cost little memory.
| `~/Maps/` | Maps you add yourself (the same files, with the same name before the dot): they come first. A map without a `.addr` file still finds towns and streets |
| `~/Documents/waypoints.txt`, `~/Documents/Tracks/` | Spots you saved, and the tracks you recorded (GPX) |
| `/etc/default/gpsd` | gpsd's settings, set by Maps for the expansion port's UART and USB dongles. The one that was there is kept and put back when Maps is removed |
| `~/.config/zeroos/settings.conf` | Home and Work (`maps.home`, `maps.work`), your saved places (`maps.saved`), the places you went to last (`maps.recent`), where directions were going (`maps.dest`), and the app's settings |

Another app can open the map at a place: `shell_open_app("maps", "40.7357,-74.1724")`.

## How it works

### The map

The map is a `.zmap` file, a format of this app's own ([zmap.h](zmap.h)): the roads, railways, water,
woods, parks, buildings, the coastline, the state line and place names, at four levels of detail, cut into
tiles. The app maps the file into memory, so only the part on screen is read from the SD card, and
draws it itself ([render.cpp](render.cpp)): areas, then roads from the smallest to the largest
with their edges, then the route, then the names that fit. A screen takes a few milliseconds on a
PC; on the Cardputer the app redraws only when the picture would move by a pixel, and never spends
more than about a third of its time drawing.

The files are made when the package is built: [prepare.sh](prepare.sh) downloads Geofabrik's
extracts of New York, New Jersey and Connecticut and their outlines, merges the extracts into one
(with `osmium`, so roads across the state lines are whole), and runs
[tools/zmap_build.cpp](tools/zmap_build.cpp) with the three outlines. That reads the
OpenStreetMap data, builds the sea from the coastline (OpenStreetMap has no sea areas, only the
line where land meets it), simplifies everything for each level of detail and cuts it into tiles.
It also writes the search list (each place, each named road once in each town it runs
through, and the gas stations, places to eat and public car parks), the house numbers, and the roads a car may use, with their turn restrictions, which Navit's `maptool` turns
into Navit's routing map. For the three states it takes a few minutes and about 7 GB of memory,
which is why it isn't done on the Cardputer. Where the coast crosses a state line, the sea is
worked out in each state's outline on its own, and the pieces put together.

To make maps of somewhere else, build `zmap-build` (it comes with the simulator build, in
`build/<dir>/bin/`) and run it on any extract (for several states, merge their extracts with
`osmium merge` and give `--poly` once for each):

```sh
zmap-build --name "Delaware" --poly delaware.poly --imperial --search delaware.search --addresses delaware.addr --roads delaware.osm delaware-latest.osm.pbf delaware.zmap
```

```sh
maptool -i delaware.osm delaware.navit
```

Put `delaware.zmap`, `delaware.search`, `delaware.addr` and `delaware.navit` in `~/Maps` on the Cardputer. Geofabrik has
extracts, and a `.poly` outline for each, at [download.geofabrik.de](https://download.geofabrik.de).

### House numbers

OpenStreetMap has over 7 million house numbers in the three states, on points and on buildings
(`addr:housenumber` with `addr:street`; a building's address is put at its middle). Most are in New
York State, whose cities are very complete (Buffalo, Rochester, Syracuse, Albany, Yonkers, and New
York City's buildings). Connecticut's cities are well covered (Hartford, New Haven, Bridgeport,
Stamford, Waterbury). New Jersey has about 374,000: thousands in Trenton, Toms River, Cherry Hill or
Princeton, but only a few hundred to a few thousand in Newark, Jersey City, Hoboken or Paterson.
Where a number isn't there, Go to still offers the street.

`zmap-build --addresses` writes them to the `.addr` file ([addr.h](addr.h)): the streets sorted by
name, each with its numbers and where they are, and the town if the address gives one. The app maps
it into memory and finds a street by bisection, so the numbers are never all read in. Typing `350
5th ave manh`, Go to finds the street names that `5th ave manh` matches, looks up 350 on every street
of those names (in any town), and keeps the ones where the words typed match the street and its town
(the address's own town, or the place name nearest it: `New York` or `Manhattan`), nearest first. Short forms in names are written out for this
(`Market St.` is `Market Street`, but not a first `St.`, which is usually Saint;
[fold.h](fold.h)). A number not found as typed finds ones that start with it: 12 finds 12A.

### Directions

[nav.cpp](nav.cpp) runs Navit for the app, on a thread of its own, only while there are directions:

- **A screen and a bus of its own.** Navit won't take requests without a screen, so the app starts
  Xvfb, a 64 by 64 screen in memory that nobody sees, a private `dbus-daemon`, and then `navit`
  with a settings file it writes for that run. Navit's own car settings come from Debian's
  `/etc/navit/navit.xml`. Together they take about 110 MB of memory; when the directions end,
  all three stop again.
- **Your position goes in.** Each GPS fix goes to Navit as NMEA sentences, through a pipe, as if
  from a GPS of its own.
- **The route comes out.** The app asks over D-Bus (`dbus-send`) how the route is doing and how far
  and how long is left. When Navit has a new route, the app has it write the route's roads to a
  file (`map.dump`) and the turns to another (`export_as_geojson`), and draws them
  ([nav_parse.cpp](nav_parse.cpp) reads both).
- **The app does the talking.** It works out the next turn from where you are on the route, shows
  it, and says it with eSpeak NG at the right moments. Navit's own words are only listened to for
  arriving.

In the simulator a stand-in plans an L-shaped route instead, so the screens can be tried with no
Navit. On a PC with Navit, `ZS_MAPS_NAVIT=1` uses the real one.

### The GPS

The package installs [gpsd](https://gpsd.io) and points it at the UART, `/dev/serial0`, at
115200 baud, and at USB GPS dongles (`files/gpsd.default`, which replaces gpsd's
`/etc/default/gpsd` and is put back when you remove Maps). gpsd starts only when something
connects to it (`gpsd.socket`), and only reads the receiver while someone is listening.

Maps turns on the expansion port's 5 V when it opens and reads fixes through the OS's hardware
layer (`hal().gps()`). Track recording is part of ZeroShell (`ui/tracker.h`), which is why it
outlives the app.

The Mesh radio doesn't get the GPS position: meshtasticd can't read gpsd, only a serial port, and
two programs on one UART garble each other. Set a fixed position in Meshtastic's web client if
you want your node on the map.

Between fixes (a
GPS reports once a second) the app carries the position forward at your speed, so the map moves
smoothly. The road you're on is the nearest one that runs the way you're heading.

## Tests

`tests/maps_check.sh` builds the files for a made-up town ([tests/make-town.py](tests/make-town.py),
whose `.osm.pbf` is committed) and checks:

- the map: what each level holds, what colour each place is drawn, names that don't overlap, the
  road and speed limit found at a point (and at a junction, by heading), and hundreds of damaged
  copies of the file, which must never crash the app;
- the search (gas, food and parking too), the house numbers (and damaged `.addr` files), and the roads written for Navit;
- the shortest route's profile, and the sun for automatic colours;
- reading Navit's answers: the route's line, the turns and their words, the position sent to it;
- a real route: where Navit is installed (CI installs it), Navit plans one across the town, and
  nothing of it is left running afterwards.

The simulated GPS walks through the town, so the simulator and CI's screenshots show it too.

## To confirm on hardware

- That the Cap LoRa-1262's GPS answers on `/dev/serial0` at 115200, and a Grove GPS unit at its own speed.
- That updating from the GPS app to Maps keeps gpsd working (apt removes GPS, then Maps sets gpsd up again).
- How long a screen takes to draw on the Cardputer, zoomed out over a city (the most work).
- How long Navit takes to start and to plan a long route (Princeton to Times Square, Stamford to
  Albany) on the Cardputer, with the three states' roads.
- How long a search takes on the Cardputer (15 to 50 ms on a PC).
- That following a fix while driving is smooth, and the screen stays on.
- That the voice is heard, and in time for each turn, at highway speed.
- That the automatic zoom feels right in town and on the highway.
- How a screen full of buildings draws on the Cardputer (a city, zoomed in).
- The speed limits and road names against real roads.
