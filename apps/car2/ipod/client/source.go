// What the Cardputer is playing, for the iPod to tell the stereo. Two
// places to look, the first that has something wins:
//
//   - its own player: ZeroShell plays a file with sox ("play -q <file>",
//     stopped with SIGSTOP while paused) or a stream with mpv. The song is
//     the file's name; for a stream, just that something plays.
//   - a phone whose music it passes on: BlueZ's MediaPlayer1 object for the
//     phone, with the song, where in it, and whether it plays (AVRCP).
//
// ZeroShell lets only one of them play at a time (docs/CAR.md in the OS).
//
// And over either, for a few seconds after it is spoken, a direction from
// a navigation app (Car v2's Directions as text, zeroos-car2-voice), so the
// stereo's screen shows it in the song's place.
package main

import (
	"encoding/json"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"time"
)

// --- The phone, through BlueZ ---

// busctl's JSON for a D-Bus value: {"type": "s", "data": ...}.
type dbusValue struct {
	Type string          `json:"type"`
	Data json.RawMessage `json:"data"`
}

// The phone's song, from BlueZ's objects as "busctl --json=short call
// org.bluez / org.freedesktop.DBus.ObjectManager GetManagedObjects" prints
// them. ok is false when no connected phone has a player.
func phoneFromObjects(out []byte) (Now, bool) {
	var reply struct {
		Data []map[string]map[string]map[string]dbusValue `json:"data"`
	}
	if json.Unmarshal(out, &reply) != nil || len(reply.Data) == 0 {
		return Now{}, false
	}
	objects := reply.Data[0]
	// Phones: connected devices that send music (an Audio Source) or call
	// themselves a phone.
	phones := map[string]bool{}
	for path, ifaces := range objects {
		dev, ok := ifaces["org.bluez.Device1"]
		if !ok {
			continue
		}
		var connected bool
		json.Unmarshal(dev["Connected"].Data, &connected)
		var icon string
		json.Unmarshal(dev["Icon"].Data, &icon)
		var uuids []string
		json.Unmarshal(dev["UUIDs"].Data, &uuids)
		source := icon == "phone"
		for _, u := range uuids {
			if strings.HasPrefix(strings.ToLower(u), "0000110a-") {
				source = true
			}
		}
		if connected && source {
			phones[path] = true
		}
	}
	// The first phone's player, in a fixed order.
	paths := make([]string, 0, len(objects))
	for path := range objects {
		paths = append(paths, path)
	}
	sort.Strings(paths)
	for _, path := range paths {
		player, ok := objects[path]["org.bluez.MediaPlayer1"]
		if !ok || !phones[filepath.Dir(path)] {
			continue
		}
		var n Now
		var status string
		json.Unmarshal(player["Status"].Data, &status)
		n.Playing = status == "playing"
		var pos uint32
		if json.Unmarshal(player["Position"].Data, &pos) == nil {
			n.PosMs = pos
		}
		var track map[string]dbusValue
		json.Unmarshal(player["Track"].Data, &track)
		json.Unmarshal(track["Title"].Data, &n.Title)
		json.Unmarshal(track["Artist"].Data, &n.Artist)
		json.Unmarshal(track["Album"].Data, &n.Album)
		var dur uint32
		if json.Unmarshal(track["Duration"].Data, &dur) == nil {
			n.LenMs = dur
		}
		return n, true
	}
	return Now{}, false
}

func phoneNow() (Now, bool) {
	// --auto-start=no: with Bluetooth off ZeroOS stops bluetoothd, and asking
	// would start it again.
	out, err := exec.Command("busctl", "--auto-start=no", "--json=short", "call", "org.bluez", "/",
		"org.freedesktop.DBus.ObjectManager", "GetManagedObjects").Output()
	if err != nil {
		return Now{}, false
	}
	return phoneFromObjects(out)
}

// --- The Cardputer's own player ---

var trackNumber = regexp.MustCompile(`^\d{1,3}[\s._-]+`)

// songName makes a title from a music file's name: "03 - Song.mp3" is "Song".
func songName(path string) string {
	name := filepath.Base(path)
	name = strings.TrimSuffix(name, filepath.Ext(name))
	if t := trackNumber.ReplaceAllString(name, ""); t != "" {
		name = t
	}
	return name
}

// fromProc reads what a process is: its name, its arguments, and whether
// it is stopped (paused, for sox). root is "/" but for tests.
func fromProc(root, pid string) (comm string, args []string, stopped bool) {
	b, err := os.ReadFile(filepath.Join(root, "proc", pid, "comm"))
	if err != nil {
		return "", nil, false
	}
	comm = strings.TrimSpace(string(b))
	if c, err := os.ReadFile(filepath.Join(root, "proc", pid, "cmdline")); err == nil {
		args = strings.Split(strings.TrimRight(string(c), "\x00"), "\x00")
	}
	if st, err := os.ReadFile(filepath.Join(root, "proc", pid, "stat")); err == nil {
		// "pid (comm) S ...": the state follows the last ')'.
		if i := strings.LastIndexByte(string(st), ')'); i >= 0 && i+2 < len(st) {
			stopped = st[i+2] == 'T' || st[i+2] == 't'
		}
	}
	return comm, args, stopped
}

// Local is ZeroShell's player, followed between looks so that a song's
// position can be counted (sox doesn't say).
type Local struct {
	root     string
	path     string    // the file (or stream) last seen
	started  time.Time // when it started, moved on by the time it was paused
	pausedAt time.Time
	clock    func() time.Time
}

func NewLocal(root string) *Local { return &Local{root: root, clock: time.Now} }

// Now: what ZeroShell plays, if anything.
func (l *Local) Now() (Now, bool) {
	entries, _ := os.ReadDir(filepath.Join(l.root, "proc"))
	for _, e := range entries {
		if _, err := strconv.Atoi(e.Name()); err != nil {
			continue
		}
		comm, args, stopped := fromProc(l.root, e.Name())
		var what, title string
		switch {
		case comm == "play" && len(args) >= 2:
			what = args[len(args)-1]
			title = songName(what)
		case comm == "mpv" && len(args) >= 2 && containsArg(args, "--no-video"):
			what = args[len(args)-1]
		default:
			continue
		}
		return l.follow(what, title, !stopped), true
	}
	l.path = ""
	return Now{}, false
}

func containsArg(args []string, a string) bool {
	for _, x := range args {
		if x == a {
			return true
		}
	}
	return false
}

// follow keeps the clock for the song in `what`.
func (l *Local) follow(what, title string, playing bool) Now {
	now := l.clock()
	if what != l.path {
		l.path, l.started, l.pausedAt = what, now, time.Time{}
	}
	if !playing && l.pausedAt.IsZero() {
		l.pausedAt = now
	} else if playing && !l.pausedAt.IsZero() {
		l.started = l.started.Add(now.Sub(l.pausedAt))
		l.pausedAt = time.Time{}
	}
	end := now
	if !l.pausedAt.IsZero() {
		end = l.pausedAt
	}
	n := Now{Title: title, Playing: playing, PosMs: uint32(end.Sub(l.started) / time.Millisecond)}
	if title == "" {
		n.Title = "Cardputer" // a stream: nothing says its name
	}
	return n
}

// --- Directions as text ---

// How long a direction stays on the stereo's screen.
const directionShown = 10 * time.Second

// directionFrom reads zeroos-car2-voice's file (the time in ms since 1970,
// the direction, the direction made short for a stereo's screen, a line
// each): the short one, if it was heard in the last directionShown.
func directionFrom(b []byte, now time.Time) (string, bool) {
	lines := strings.Split(string(b), "\n")
	if len(lines) < 3 {
		return "", false
	}
	ms, err := strconv.ParseInt(strings.TrimSpace(lines[0]), 10, 64)
	if err != nil {
		return "", false
	}
	age := now.Sub(time.UnixMilli(ms))
	text := strings.TrimSpace(lines[2])
	if text == "" {
		text = strings.TrimSpace(lines[1])
	}
	if text == "" || age < -time.Second || age > directionShown {
		return "", false
	}
	return text, true
}

// WithDirection puts a fresh direction in the song's place; the artist and
// album stay, so the stereo still says whose music it is.
func WithDirection(n Now, path string, now time.Time) Now {
	b, err := os.ReadFile(path)
	if err != nil {
		return n
	}
	if d, ok := directionFrom(b, now); ok {
		n.Title = d
	}
	return n
}

// NowPlaying is what the Cardputer plays: whichever of its own player and
// the phone's is playing (ZeroShell pauses one when the other starts), else
// the one that is there, its own first.
func NowPlaying(local *Local) Now {
	l, lok := local.Now()
	if lok && l.Playing {
		return l
	}
	p, pok := phoneNow()
	switch {
	case pok && (p.Playing || !lok):
		return p
	case lok:
		return l
	}
	return Now{}
}
