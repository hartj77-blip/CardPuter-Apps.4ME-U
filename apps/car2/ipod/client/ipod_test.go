package main

import (
	"encoding/hex"
	"strings"
	"testing"
	"time"

	"github.com/oandrew/ipod"
	extremote "github.com/oandrew/ipod/lingo-extremote"
	simpleremote "github.com/oandrew/ipod/lingo-simpleremote"
)

// A stereo in front of the iPod: what it sends, what it gets back, as bytes.
type rig struct {
	t       *testing.T
	pod     *IPod
	pressed []string
	now     time.Time
}

func newRig(t *testing.T) *rig {
	r := &rig{t: t, now: time.Unix(1000, 0)}
	r.pod = NewIPod(func(b string) { r.pressed = append(r.pressed, b) })
	r.pod.clock = func() time.Time { return r.now }
	return r
}

type buf struct{ cmds []*ipod.Command }

func (b *buf) WriteCommand(c *ipod.Command) error { b.cmds = append(b.cmds, c); return nil }

// ask sends one lingo 4 command (its ID and payload as hex) and returns the
// packets that come back, as hex.
func (r *rig) ask(cmd uint16, payloadHex string) []string {
	r.t.Helper()
	pkt := []byte{ipod.LingoExtRemoteID, byte(cmd >> 8), byte(cmd)}
	p, _ := hex.DecodeString(payloadHex)
	serde := ipod.CommandSerde{}
	c, err := serde.UnmarshalCmd(append(pkt, p...))
	if c == nil {
		r.t.Fatalf("can't decode %04x %s: %v", cmd, payloadHex, err)
	}
	var b buf
	if !r.pod.HandleExtRemote(c, &b) {
		extremote.HandleExtRemote(c, &b, nil)
	}
	return r.out(b.cmds)
}

func (r *rig) out(cmds []*ipod.Command) []string {
	var v []string
	serde := ipod.CommandSerde{}
	for _, c := range cmds {
		pkt, err := serde.MarshalCmd(c)
		if err != nil {
			r.t.Fatalf("can't write %v: %v", c.ID, err)
		}
		v = append(v, hex.EncodeToString(pkt))
	}
	return v
}

func (r *rig) tick() []string {
	var b buf
	r.pod.Tick(&b)
	return r.out(b.cmds)
}

func want(t *testing.T, what string, got []string, w ...string) {
	t.Helper()
	if strings.Join(got, " ") != strings.Join(w, " ") {
		t.Errorf("%s:\n got  %v\n want %v", what, got, w)
	}
}

func h(s string) string { return hex.EncodeToString([]byte(s)) }

func TestLibrary(t *testing.T) {
	r := newRig(t)
	r.pod.Update(Now{Title: "Song", Artist: "Band", Album: "LP", Playing: true, PosMs: 1000, LenMs: 200000})
	want(t, "reset", r.ask(0x0016, ""), "040001000016")
	// Counts: one of each, nothing in audiobooks.
	want(t, "songs", r.ask(0x0018, "05"), "04001900000001")
	want(t, "playlists", r.ask(0x0018, "01"), "04001900000001")
	want(t, "audiobooks", r.ask(0x0018, "07"), "04001900000000")
	// The song list: one record, the song's name.
	want(t, "song names", r.ask(0x001A, "05"+"00000000"+"00000005"), "04001b00000000"+h("Song")+"00")
	want(t, "artist names", r.ask(0x001A, "02"+"00000000"+"ffffffff"), "04001b00000000"+h("Band")+"00")
	want(t, "past the end", r.ask(0x001A, "05"+"00000001"+"00000001"))
	want(t, "the library", r.ask(0x001A, "01"+"00000000"+"00000001"), "04001b00000000"+h("Cardputer")+"00")
	want(t, "select", r.ask(0x0017, "0500000000"), "040001000017")
	want(t, "sort select", r.ask(0x0038, "050000000000"), "040001000038")
}

func TestPlaying(t *testing.T) {
	r := newRig(t)
	r.pod.Update(Now{Title: "Song", Artist: "Band", Playing: true, PosMs: 1000, LenMs: 200000})
	r.now = r.now.Add(2500 * time.Millisecond)
	// Length 200000 (0x30d40), position 3500 (0xdac), playing.
	want(t, "play status", r.ask(0x001C, ""), "04001d00030d4000000dac01")
	want(t, "title", r.ask(0x0020, "00000000"), "040021"+h("Song")+"00")
	want(t, "artist", r.ask(0x0022, "00000000"), "040023"+h("Band")+"00")
	want(t, "album, nobody says", r.ask(0x0024, "00000000"), "040025"+h("Now playing")+"00")
	want(t, "index", r.ask(0x001E, ""), "04001f00000000")
	want(t, "count", r.ask(0x0035, ""), "04003600000064")
	// Paused, and nothing to say how long: an hour.
	r.pod.Update(Now{Title: "Song", Artist: "Band", Playing: false, PosMs: 5000})
	r.now = r.now.Add(10 * time.Second)
	want(t, "paused", r.ask(0x001C, ""), "04001d0036ee800000138802")
	// Nothing at all: still a name, so the stereo shows something.
	r.pod.Update(Now{})
	want(t, "no title", r.ask(0x0020, "00000000"), "040021"+h("Cardputer")+"00")
}

func TestButtons(t *testing.T) {
	r := newRig(t)
	r.pod.Update(Now{Title: "Song", Playing: false})
	want(t, "play the selection", r.ask(0x0028, "00000000"), "040001000028")
	want(t, "it plays at once", []string{r.ask(0x001C, "")[0][len("04001d")+16:]}, "01")
	r.ask(0x0029, "01") // toggle: pause
	r.ask(0x0029, "08") // next
	r.ask(0x0029, "04") // previous
	r.ask(0x0029, "0b") // pause
	r.ask(0x0029, "05") // fast forward: nothing
	want(t, "pressed", r.pressed, "play", "playpause", "next", "previous", "pause")
	r.pressed = nil
	// A place in the list: one on is next, one back (round the end) previous.
	r.ask(0x0037, "00000001")
	r.ask(0x0037, "00000063")
	r.ask(0x0037, "00000000")
	want(t, "jumps", r.pressed, "next", "previous")
	// The player catches up: what the stereo asked shows until it does.
	r.pod.Update(Now{Title: "Song", Playing: true})
	r.ask(0x0029, "0b")
	r.pod.Update(Now{Title: "Song", Playing: true})
	want(t, "paused shows at once", []string{r.ask(0x001C, "")[0][len("04001d")+16:]}, "02")
	r.now = r.now.Add(5 * time.Second)
	r.pod.Update(Now{Title: "Song", Playing: true})
	want(t, "until the player says otherwise", []string{r.ask(0x001C, "")[0][len("04001d")+16:]}, "01")
}

func TestSimpleRemote(t *testing.T) {
	var got []string
	b := &Buttons{press: func(s string) { got = append(got, s) }}
	for _, m := range []simpleremote.ContextButtonMask{
		simpleremote.ContextButtonMask(simpleremote.ContextButtonNextTrack), // down
		simpleremote.ContextButtonMask(simpleremote.ContextButtonNextTrack), // held
		0, // up
		simpleremote.ContextButtonMask(simpleremote.ContextButtonPlayPause),
		0,
	} {
		b.Handle(&simpleremote.ContextButtonStatus{State: m})
	}
	want(t, "simple remote", got, "next", "playpause")
}

func TestNotifications(t *testing.T) {
	r := newRig(t)
	r.pod.Update(Now{Title: "One", Playing: true, PosMs: 0, LenMs: 100000})
	want(t, "nothing asked, nothing sent", r.tick())
	// The one-byte form: the time while playing, and new songs.
	want(t, "turn on", r.ask(0x0026, "01"), "040001000026")
	r.now = r.now.Add(time.Second)
	want(t, "time", r.tick(), "04002704000003e8")
	r.pod.AudioStarted()
	r.pod.Update(Now{Title: "Two", Playing: true, PosMs: 0, LenMs: 100000})
	want(t, "a new song", r.tick(),
		"0a04"+"0000ac44"+"00000000"+"00000000", // sample rate again
		"04002701"+"00000001",                   // the next place in the list
		"040027040000"+"0000")
	want(t, "its index", r.ask(0x001E, ""), "04001f00000001")
	// Paused: no time.
	r.pod.Update(Now{Title: "Two", Playing: false})
	want(t, "paused", r.tick())
	// The four-byte form: play state changes and the time in seconds.
	want(t, "mask", r.ask(0x0026, "00000012"), "040001000026")
	r.tick()
	r.pod.Update(Now{Title: "Two", Playing: true, PosMs: 61000})
	want(t, "playing again", r.tick(), "040027060a", "040027070000003d")
	// The same song again isn't a new song.
	r.pod.Update(Now{Title: "Two", Playing: true, PosMs: 62000})
	want(t, "same song", r.tick(), "040027070000003e")
}

func TestUnknown(t *testing.T) {
	r := newRig(t)
	want(t, "newer request", r.ask(0x003C, ""), "04000105003c")
	want(t, "unknown request", r.ask(0x0060, "0102"), "040001050060")
	want(t, "unknown reply", r.ask(0x0061, "01"))
}
