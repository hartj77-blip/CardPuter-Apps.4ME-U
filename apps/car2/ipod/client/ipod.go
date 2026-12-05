// The iPod the car talks to (iPod mode, Car's README.md): what it answers
// when the stereo browses its music, asks what is playing, presses its
// buttons, and the updates it sends by itself while a song plays.
//
// It is an iPod with one song: whatever the Cardputer is playing now (a
// phone's music passed on, Media, Jellyfin). The stereo sees that song's
// real title, artist and album, and its time. When the song changes, the
// iPod moves on to the next place in its "playing" list and says so, which
// makes the stereo ask for the new name.
//
// Lingo 4, the Extended Interface ("Advanced Remote" on older iPods), is
// how a stereo with an iPod mode drives one. Upstream's handler (the ipod
// package by Andrew Onyshchuk) answers with placeholders: nothing in the
// library, always paused. This answers the commands a stereo needs and
// passes the rest (chapters, artwork, audiobooks) to upstream's.
package main

import (
	"bytes"
	"encoding/binary"
	"strings"
	"sync"
	"time"

	"github.com/oandrew/ipod"
	audio "github.com/oandrew/ipod/lingo-audio"
	extremote "github.com/oandrew/ipod/lingo-extremote"
	simpleremote "github.com/oandrew/ipod/lingo-simpleremote"
)

// Now is what the Cardputer is playing, as a Source finds it.
type Now struct {
	Title, Artist, Album string
	Playing              bool
	PosMs                uint32 // where in the song, when it was read
	LenMs                uint32 // how long the song is; 0 if nobody says
}

// The Extended Interface's ACK statuses.
const (
	ackOK          = 0x00
	ackFailed      = 0x02
	ackBadArgument = 0x04
	ackUnknown     = 0x05
)

// How many places the iPod's "playing" list has. Each new song moves one on,
// round and round, so the stereo sees the track change.
const numPlaying = 100

// Names for the stereo's music lists, which hold one of each.
const (
	nameLibrary = "Cardputer"
	nameAlbum   = "Now playing"
	nameGenre   = "Live"
)

// raw is a payload the library doesn't know how to write (or writes wrong):
// sent as it is, under the command ID it is given.
type raw []byte

func (r raw) MarshalBinary() ([]byte, error) { return r, nil }

func u32(v uint32) []byte {
	b := make([]byte, 4)
	binary.BigEndian.PutUint32(b, v)
	return b
}

// cstr is a name as the protocol carries it: UTF-8, ended by a zero byte.
func cstr(s string) []byte { return append([]byte(strings.ReplaceAll(s, "\x00", "")), 0) }

// IPod is the iPod's state. Requests come in on the frame loop, updates
// from the Source poller, and the ticker sends notifications: all of it
// under mu.
type IPod struct {
	mu sync.Mutex

	now   Now
	nowAt time.Time // when now was read, to move its position on

	index uint32 // our place in the "playing" list
	song  string // the song at that place, to see it change

	// What the stereo asked to be told while a song plays.
	notifyShort bool   // the one-byte SetPlayStatusChangeNotification: on or off
	notifyMask  uint32 // the four-byte form's event bits
	lastState   int    // the play state last told (-1: none yet)
	songChanged bool   // the song changed and the stereo hasn't been told

	// A button the stereo pressed shows at once, before the player says so.
	want   *bool
	wantAt time.Time

	audioOn bool // the stereo has started the digital audio (lingo 0x0A)

	press func(button string) // the stereo pressed play, pause, next...
	clock func() time.Time
}

func NewIPod(press func(string)) *IPod {
	return &IPod{press: press, clock: time.Now, lastState: -1}
}

// Update takes what is playing now. A new song moves the list on.
func (p *IPod) Update(n Now) {
	p.mu.Lock()
	defer p.mu.Unlock()
	song := n.Title + "\x00" + n.Artist + "\x00" + n.Album
	if n.Title != "" && song != p.song {
		if p.song != "" {
			p.index = (p.index + 1) % numPlaying
			p.songChanged = true
		}
		p.song = song
	}
	if p.want != nil && (n.Playing == *p.want || p.clock().Sub(p.wantAt) > 4*time.Second) {
		p.want = nil
	}
	p.now = n
	p.nowAt = p.clock()
}

// playing: what the player says, or what the stereo just asked for.
func (p *IPod) playing() bool {
	if p.want != nil {
		return *p.want
	}
	return p.now.Playing
}

func (p *IPod) setWant(v bool) {
	p.want = &v
	p.wantAt = p.clock()
}

// position: where the player last said it was, moved on since if it plays.
func (p *IPod) position() uint32 {
	pos := p.now.PosMs
	if p.now.Playing {
		pos += uint32(p.clock().Sub(p.nowAt) / time.Millisecond)
	}
	if p.now.LenMs > 0 && pos > p.now.LenMs {
		pos = p.now.LenMs
	}
	return pos
}

// length: the song's length, or an hour when nobody says: some stereos
// take 0 for "nothing to play".
func (p *IPod) length() uint32 {
	if p.now.LenMs > 0 {
		return p.now.LenMs
	}
	if pos := p.position(); pos >= 3600000 {
		return pos + 60000
	}
	return 3600000
}

func (p *IPod) title() string {
	if p.now.Title != "" {
		return p.now.Title
	}
	return nameLibrary
}

func (p *IPod) artist() string {
	if p.now.Artist != "" {
		return p.now.Artist
	}
	return nameLibrary
}

func (p *IPod) album() string {
	if p.now.Album != "" {
		return p.now.Album
	}
	return nameAlbum
}

// state is the play state as GetPlayStatus says it: 1 playing, 2 paused.
func (p *IPod) state() byte {
	if p.playing() {
		return byte(extremote.PlayerStatePlaying)
	}
	return byte(extremote.PlayerStatePaused)
}

func reply(req *ipod.Command, w ipod.CommandWriter, cmd uint16, payload []byte) {
	w.WriteCommand(&ipod.Command{
		ID:          ipod.NewLingoCmdID(uint16(req.ID.LingoID()), cmd),
		Transaction: req.Transaction.Copy(),
		Payload:     raw(payload),
	})
}

func ack(req *ipod.Command, w ipod.CommandWriter, status byte) {
	id := req.ID.CmdID()
	reply(req, w, 0x0001, []byte{status, byte(id >> 8), byte(id)})
}

// categoryCount is how many records the stereo's music lists hold: one
// playlist (the library itself), one artist, album, genre, song, composer.
func categoryCount(c extremote.DBCategoryType) uint32 {
	switch c {
	case extremote.DbCategoryPlaylist, extremote.DbCategoryArtist, extremote.DbCategoryAlbum,
		extremote.DbCategoryGenre, extremote.DbCategoryTrack, extremote.DbCategoryComposer:
		return 1
	}
	return 0
}

func (p *IPod) categoryName(c extremote.DBCategoryType) string {
	switch c {
	case extremote.DbCategoryArtist, extremote.DbCategoryComposer:
		return p.artist()
	case extremote.DbCategoryAlbum:
		return p.album()
	case extremote.DbCategoryGenre:
		return nameGenre
	case extremote.DbCategoryTrack:
		return p.title()
	}
	return nameLibrary
}

// HandleExtRemote answers the stereo's lingo 4 commands. It returns false
// for those it leaves to upstream's handler.
func (p *IPod) HandleExtRemote(req *ipod.Command, w ipod.CommandWriter) bool {
	p.mu.Lock()
	defer p.mu.Unlock()
	switch m := req.Payload.(type) {
	case *extremote.ResetDBSelection, *extremote.SelectDBRecord, *extremote.SelectSortDBRecord,
		*extremote.ResetDBSelectionHierarchy, *extremote.SetShuffle, *extremote.SetRepeat,
		*extremote.SetDisplayImage, *extremote.SetAudiobookSpeed, *extremote.SetCurrentPlayingTrackChapter:
		ack(req, w, ackOK)

	case *extremote.GetNumberCategorizedDBRecords:
		reply(req, w, 0x0019, u32(categoryCount(m.CategoryType)))

	case *extremote.RetrieveCategorizedDatabaseRecords:
		n := categoryCount(m.CategoryType)
		count := uint32(m.Count)
		if m.Count < 0 || count > n {
			count = n
		}
		for i := m.Offset; i < n && i < m.Offset+count; i++ {
			reply(req, w, 0x001B, append(u32(i), cstr(p.categoryName(m.CategoryType))...))
		}

	case *extremote.GetPlayStatus:
		var b bytes.Buffer
		b.Write(u32(p.length()))
		b.Write(u32(p.position()))
		b.WriteByte(p.state())
		reply(req, w, 0x001D, b.Bytes())

	case *extremote.GetCurrentPlayingTrackIndex:
		reply(req, w, 0x001F, u32(p.index))

	case *extremote.GetNumPlayingTracks:
		reply(req, w, 0x0036, u32(numPlaying))

	case *extremote.GetIndexedPlayingTrackTitle:
		reply(req, w, 0x0021, cstr(p.title()))
	case *extremote.GetIndexedPlayingTrackArtistName:
		reply(req, w, 0x0023, cstr(p.artist()))
	case *extremote.GetIndexedPlayingTrackAlbumName:
		reply(req, w, 0x0025, cstr(p.album()))

	case *extremote.GetIndexedPlayingTrackInfo:
		if m.InfoType != extremote.TrackInfoCaps {
			return false
		}
		// Caps (nothing special), the length, no chapters.
		b := append(u32(0), u32(p.length())...)
		reply(req, w, 0x000D, append([]byte{byte(extremote.TrackInfoCaps)}, append(b, 0, 0)...))

	case *extremote.SetPlayStatusChangeNotificationShort:
		p.notifyShort, p.notifyMask = m.Enabled, 0
		p.lastState = -1
		ack(req, w, ackOK)
	case *extremote.SetPlayStatusChangeNotification:
		p.notifyShort, p.notifyMask = false, m.EventMask
		p.lastState = -1
		ack(req, w, ackOK)

	case *extremote.PlayCurrentSelection:
		// The stereo picked the song (there is only one): play.
		ack(req, w, ackOK)
		if !p.playing() {
			p.press("play")
		}
		p.setWant(true)

	case *extremote.SetCurrentPlayingTrack:
		// A place in the "playing" list: ahead of ours is next, behind is previous.
		ack(req, w, ackOK)
		switch d := (uint32(m.TrackIndex) + numPlaying - p.index) % numPlaying; {
		case d == 0:
		case d < numPlaying/2:
			p.press("next")
		default:
			p.press("previous")
		}

	case *extremote.PlayControl:
		ack(req, w, ackOK)
		p.playControl(m.Cmd)

	case *extremote.GetShuffle:
		reply(req, w, 0x002D, []byte{byte(extremote.ShuffleOff)})
	case *extremote.GetRepeat:
		reply(req, w, 0x0030, []byte{byte(extremote.RepeatOff)})

	case *extremote.GetDBiTunesInfo, *extremote.GetUIDTrackInfo, *extremote.GetDBTrackInfo, *extremote.GetPBTrackInfo:
		// Newer than the protocol version we say we speak: no.
		ack(req, w, ackUnknown)

	case ipod.UnknownPayload:
		if req.ID.CmdID()%2 == 0 { // a request we don't know: say so rather than leave it waiting
			ack(req, w, ackUnknown)
		}

	default:
		return false
	}
	return true
}

func (p *IPod) playControl(c extremote.PlayControlCmd) {
	switch c {
	case extremote.PlayControlToggle:
		p.press("playpause")
		p.setWant(!p.playing())
	case extremote.PlayControlPlay:
		p.press("play")
		p.setWant(true)
	case extremote.PlayControlPause, extremote.PlayControlStop:
		p.press("pause")
		p.setWant(false)
	case extremote.PlayControlNextTrack, extremote.PlayControlNext:
		p.press("next")
	case extremote.PlayControlPrevTrack, extremote.PlayControlPrev:
		p.press("previous")
	}
}

// Buttons through the Simple Remote lingo (some stereos send these instead):
// each button is pressed once, when it goes down.
type Buttons struct {
	held  simpleremote.ContextButtonMask
	press func(string)
}

var buttonNames = []struct {
	bit  simpleremote.ContextButtonBit
	name string
}{
	{simpleremote.ContextButtonPlayPause, "playpause"},
	{simpleremote.ContextButtonPlayResume, "play"},
	{simpleremote.ContextButtonPause, "pause"},
	{simpleremote.ContextButtonStop, "pause"},
	{simpleremote.ContextButtonNextTrack, "next"},
	{simpleremote.ContextButtonPreviousTrack, "previous"},
}

func (b *Buttons) Handle(st *simpleremote.ContextButtonStatus) {
	down := st.State &^ b.held
	b.held = st.State
	for _, n := range buttonNames {
		if uint32(down)&uint32(n.bit) != 0 {
			b.press(n.name)
		}
	}
}

// Play status notification types (lingo 4, 0x0027) and the event-mask bits
// that turn them on.
const (
	ntStopped     = 0x00
	ntTrackIndex  = 0x01
	ntTrackMs     = 0x04
	ntExtState    = 0x06
	ntTrackSec    = 0x07
	bitBasicState = 1 << 0
	bitExtState   = 1 << 1
	bitTrackIndex = 1 << 2
	bitTrackMs    = 1 << 3
	bitTrackSec   = 1 << 4
)

// Tick is called twice a second: the notifications the stereo asked for
// (the time while a song plays, a new song, play and pause), and a fresh
// sample rate for a new song.
func (p *IPod) Tick(w ipod.CommandWriter) {
	p.mu.Lock()
	defer p.mu.Unlock()
	note := func(kind byte, data []byte) {
		w.WriteCommand(&ipod.Command{
			ID:          ipod.NewLingoCmdID(ipod.LingoExtRemoteID, 0x0027),
			Transaction: ipod.TrxNext(),
			Payload:     raw(append([]byte{kind}, data...)),
		})
	}
	on := func(bit uint32) bool { return p.notifyShort || p.notifyMask&bit != 0 }
	if p.songChanged {
		p.songChanged = false
		if p.audioOn {
			// A new song: a real iPod says its sample rate again.
			w.WriteCommand(&ipod.Command{
				ID:          ipod.NewLingoCmdID(ipod.LingoDigitalAudioID, 0x04),
				Transaction: ipod.TrxNext(),
				Payload:     &audio.TrackNewAudioAttributes{SampleRate: 44100},
			})
		}
		if on(bitTrackIndex) {
			note(ntTrackIndex, u32(p.index))
		}
	}
	playing := p.playing()
	if s := int(p.state()); s != p.lastState {
		first := p.lastState == -1
		p.lastState = s
		if !first && !p.notifyShort && p.notifyMask&bitExtState != 0 {
			st := byte(0x0B) // paused
			if playing {
				st = 0x0A
			}
			note(ntExtState, []byte{st})
		}
	}
	if playing {
		if on(bitTrackMs) {
			note(ntTrackMs, u32(p.position()))
		} else if p.notifyMask&bitTrackSec != 0 {
			note(ntTrackSec, u32(p.position()/1000))
		}
	}
}

// AudioStarted: the stereo has taken the digital audio (it answered our
// sample-rate question), so a new song is worth a TrackNewAudioAttributes.
func (p *IPod) AudioStarted() {
	p.mu.Lock()
	p.audioOn = true
	p.mu.Unlock()
}
