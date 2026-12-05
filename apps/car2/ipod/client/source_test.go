package main

import (
	"os"
	"path/filepath"
	"testing"
	"time"
)

// BlueZ's objects as busctl prints them: a phone playing, a car, and a
// speaker's own player (not a phone's: left alone).
const objects = `{"type":"a{oa{sa{sv}}}","data":[{
"/org/bluez/hci0":{"org.bluez.Adapter1":{"Powered":{"type":"b","data":true}}},
"/org/bluez/hci0/dev_11_22_33_44_55_66":{"org.bluez.Device1":{"Connected":{"type":"b","data":true},"Icon":{"type":"s","data":"audio-card"},"UUIDs":{"type":"as","data":["0000110b-0000-1000-8000-00805f9b34fb"]}}},
"/org/bluez/hci0/dev_11_22_33_44_55_66/player0":{"org.bluez.MediaPlayer1":{"Status":{"type":"s","data":"playing"},"Track":{"type":"a{sv}","data":{"Title":{"type":"s","data":"Not this"}}}}},
"/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF":{"org.bluez.Device1":{"Connected":{"type":"b","data":true},"Icon":{"type":"s","data":"phone"},"UUIDs":{"type":"as","data":["0000110A-0000-1000-8000-00805f9b34fb"]}}},
"/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF/player0":{"org.bluez.MediaPlayer1":{"Status":{"type":"s","data":"paused"},"Position":{"type":"u","data":61000},"Track":{"type":"a{sv}","data":{"Title":{"type":"s","data":"Café del Mar"},"Artist":{"type":"s","data":"Energy 52"},"Album":{"type":"s","data":"LP"},"Duration":{"type":"u","data":215000}}}}}
}]}`

func TestPhone(t *testing.T) {
	n, ok := phoneFromObjects([]byte(objects))
	if !ok || n.Title != "Café del Mar" || n.Artist != "Energy 52" || n.Album != "LP" || n.Playing ||
		n.PosMs != 61000 || n.LenMs != 215000 {
		t.Errorf("phone: %+v %v", n, ok)
	}
	// Disconnected: nothing.
	off := []byte(`{"type":"a{oa{sa{sv}}}","data":[{"/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF":{"org.bluez.Device1":{"Connected":{"type":"b","data":false},"Icon":{"type":"s","data":"phone"}}},"/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF/player0":{"org.bluez.MediaPlayer1":{"Status":{"type":"s","data":"playing"}}}}]}`)
	if _, ok := phoneFromObjects(off); ok {
		t.Error("a phone that isn't connected")
	}
	if _, ok := phoneFromObjects([]byte("not json")); ok {
		t.Error("rubbish")
	}
}

func TestSongName(t *testing.T) {
	for in, w := range map[string]string{
		"/home/pi/Music/Band/03 - Song.mp3": "Song",
		"/m/01_Intro.flac":                  "Intro",
		"/m/Song.mp3":                       "Song",
		"/m/1999.mp3":                       "1999",
		"/m/99 Luftballons.mp3":             "Luftballons",
	} {
		if got := songName(in); got != w {
			t.Errorf("songName(%q) = %q, want %q", in, got, w)
		}
	}
}

// A made-up /proc with sox playing a file.
func fakeProc(t *testing.T, state string, args ...string) string {
	root := t.TempDir()
	d := filepath.Join(root, "proc", "4242")
	os.MkdirAll(d, 0755)
	os.WriteFile(filepath.Join(d, "comm"), []byte(args[0]+"\n"), 0644)
	cmd := ""
	for _, a := range args {
		cmd += a + "\x00"
	}
	os.WriteFile(filepath.Join(d, "cmdline"), []byte(cmd), 0644)
	os.WriteFile(filepath.Join(d, "stat"), []byte("4242 (a) b) "+state+" 1 2 3"), 0644)
	os.MkdirAll(filepath.Join(root, "proc", "self"), 0755)
	return root
}

func TestLocal(t *testing.T) {
	root := fakeProc(t, "S", "play", "-q", "/home/pi/Music/02 - Two.mp3")
	l := NewLocal(root)
	at := time.Unix(100, 0)
	l.clock = func() time.Time { return at }
	n, ok := l.Now()
	if !ok || n.Title != "Two" || !n.Playing || n.PosMs != 0 {
		t.Fatalf("playing: %+v %v", n, ok)
	}
	at = at.Add(3 * time.Second)
	if n, _ = l.Now(); n.PosMs != 3000 {
		t.Errorf("3 s in: %+v", n)
	}
	// Paused (SIGSTOP): the clock stops.
	os.WriteFile(filepath.Join(root, "proc", "4242", "stat"), []byte("4242 (play) T 1"), 0644)
	at = at.Add(10 * time.Second)
	if n, _ = l.Now(); n.Playing || n.PosMs != 13000 {
		t.Errorf("paused: %+v", n)
	}
	at = at.Add(10 * time.Second)
	if n, _ = l.Now(); n.PosMs != 13000 {
		t.Errorf("still paused: %+v", n)
	}
	// Carried on: counted from when it was seen to (a look a second).
	os.WriteFile(filepath.Join(root, "proc", "4242", "stat"), []byte("4242 (play) S 1"), 0644)
	if n, _ = l.Now(); !n.Playing || n.PosMs != 13000 {
		t.Errorf("playing again: %+v", n)
	}
	at = at.Add(2 * time.Second)
	if n, _ = l.Now(); !n.Playing || n.PosMs != 15000 {
		t.Errorf("2 s later: %+v", n)
	}
	// Another song: from 0.
	os.WriteFile(filepath.Join(root, "proc", "4242", "cmdline"), []byte("play\x00-q\x00/m/Three.mp3\x00"), 0644)
	at = at.Add(time.Second)
	if n, _ = l.Now(); n.Title != "Three" || n.PosMs != 0 {
		t.Errorf("next song: %+v", n)
	}
	// A stream through mpv: something plays, no name.
	l2 := NewLocal(fakeProc(t, "S", "mpv", "--no-video", "--", "https://jf/Audio/1/stream"))
	if n, ok := l2.Now(); !ok || n.Title != "Cardputer" || !n.Playing {
		t.Errorf("stream: %+v %v", n, ok)
	}
	// mpv for a video isn't music.
	if _, ok := NewLocal(fakeProc(t, "S", "mpv", "--", "https://jf/Videos/1")).Now(); ok {
		t.Error("a video")
	}
	if _, ok := NewLocal(t.TempDir()).Now(); ok {
		t.Error("nothing")
	}
}

func TestDirection(t *testing.T) {
	now := time.UnixMilli(1796449551826)
	file := "1796449551826\nIn 500 feet, turn left onto Main Street\n500ft: turn left onto Main St\n"
	if d, ok := directionFrom([]byte(file), now.Add(3*time.Second)); !ok || d != "500ft: turn left onto Main St" {
		t.Errorf("fresh: %q %v", d, ok)
	}
	if _, ok := directionFrom([]byte(file), now.Add(11*time.Second)); ok {
		t.Error("an old direction is still shown")
	}
	if _, ok := directionFrom([]byte(file), now.Add(-5*time.Second)); ok {
		t.Error("a direction from the future")
	}
	if d, ok := directionFrom([]byte("1796449551826\nTurn right\n\n"), now); !ok || d != "Turn right" {
		t.Errorf("no short form: %q %v", d, ok)
	}
	for _, bad := range []string{"", "x\ny\nz\n", "1796449551826\n\n\n"} {
		if _, ok := directionFrom([]byte(bad), now); ok {
			t.Errorf("shown from %q", bad)
		}
	}
	// In the song's place; the rest stays.
	dir := t.TempDir()
	path := filepath.Join(dir, "direction")
	os.WriteFile(path, []byte(file), 0o644)
	song := Now{Title: "Song", Artist: "Band", Album: "LP", Playing: true}
	if n := WithDirection(song, path, now); n.Title != "500ft: turn left onto Main St" || n.Artist != "Band" || !n.Playing {
		t.Errorf("with a direction: %+v", n)
	}
	if n := WithDirection(song, path, now.Add(time.Minute)); n != song {
		t.Errorf("after it: %+v", n)
	}
	if n := WithDirection(song, filepath.Join(dir, "none"), now); n != song {
		t.Errorf("no file: %+v", n)
	}
}
