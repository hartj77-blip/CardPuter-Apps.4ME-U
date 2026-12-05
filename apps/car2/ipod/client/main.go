// zeroos-car2-ipod: the iPod a car stereo talks to in Car v2's iPod mode
// (README.md). It speaks the iPod Accessory Protocol on /dev/iap0, which
// the ipod-gadget kernel driver makes, using the ipod package by Andrew
// Onyshchuk (github.com/oandrew/ipod) for the protocol itself; ipod.go is
// what it answers, source.go where it learns what is playing.
//
//	ipod [-proc DIR] [-direction FILE] /dev/iap0
//
// The stereo's buttons come out on stdout as "button next" (play, pause,
// playpause, previous) for zeroos-car2-keys to press. The conversation with
// the stereo goes to stderr, a line per command, so the journal shows what
// a stereo asked and what it got.
//
// The sound itself doesn't come through here: the driver's sound card
// takes it (zeroos-car2-usb plays into it).
package main

import (
	"encoding/hex"
	"flag"
	"fmt"
	"io"
	"os"
	"sync"
	"time"

	"github.com/sirupsen/logrus"

	"github.com/oandrew/ipod"
	"github.com/oandrew/ipod/hid"
	audio "github.com/oandrew/ipod/lingo-audio"
	dispremote "github.com/oandrew/ipod/lingo-dispremote"
	extremote "github.com/oandrew/ipod/lingo-extremote"
	general "github.com/oandrew/ipod/lingo-general"
	simpleremote "github.com/oandrew/ipod/lingo-simpleremote"
)

var log = logrus.StandardLogger()

var devGeneral = &DevGeneral{}

// pressButton passes a button on to zeroos-car2-keys, one line each.
func pressButton(name string) {
	fmt.Fprintf(os.Stdout, "button %s\n", name)
	log.Infof("the car pressed %s", name)
}

// conn writes commands to the stereo, from the frame loop and the ticker,
// one at a time.
type conn struct {
	mu     sync.Mutex
	serde  *ipod.CommandSerde
	frames ipod.FrameReadWriter
	quiet  int // routine commands logged so far
}

func (c *conn) send(cmds []*ipod.Command) {
	c.mu.Lock()
	defer c.mu.Unlock()
	for _, cmd := range cmds {
		pkt, err := c.serde.MarshalCmd(cmd)
		if err != nil {
			log.WithError(err).Errorf(">> %v %T", cmd.ID, cmd.Payload)
			continue
		}
		c.logCmd(">>", cmd, pkt)
		w := ipod.NewPacketWriter()
		w.WritePacket(pkt)
		if err := c.frames.WriteFrame(w.Bytes()); err != nil {
			log.WithError(err).Error("writing to the car")
		}
	}
}

// routine: the time updates and play-status polls, which come twice a
// second. The first few are logged, then they are left out.
func routine(cmd *ipod.Command) bool {
	if cmd.ID == ipod.NewLingoCmdID(ipod.LingoExtRemoteID, 0x0027) {
		if r, ok := cmd.Payload.(raw); ok && len(r) > 0 && (r[0] == ntTrackMs || r[0] == ntTrackSec) {
			return true
		}
	}
	switch cmd.ID {
	case ipod.NewLingoCmdID(ipod.LingoExtRemoteID, 0x001C), ipod.NewLingoCmdID(ipod.LingoExtRemoteID, 0x001D):
		return true
	}
	return false
}

func (c *conn) logCmd(dir string, cmd *ipod.Command, pkt []byte) {
	if routine(cmd) {
		if c.quiet >= 40 {
			return
		}
		c.quiet++
	}
	log.Infof("%s %v %T %s", dir, cmd.ID, cmd.Payload, hex.EncodeToString(pkt))
}

// buffer gathers the answers to one frame from the car.
type buffer struct{ cmds []*ipod.Command }

func (b *buffer) WriteCommand(cmd *ipod.Command) error {
	b.cmds = append(b.cmds, cmd)
	return nil
}

func main() {
	procRoot := flag.String("proc", "/", "where /proc is (tests)")
	direction := flag.String("direction", "/run/zeroos-car2/direction", "Directions as text's file (zeroos-car2-voice)")
	flag.Parse()
	if flag.NArg() != 1 {
		fmt.Fprintln(os.Stderr, "usage: ipod [-proc DIR] [-direction FILE] /dev/iap0")
		os.Exit(2)
	}
	log.Out = os.Stderr
	log.Formatter = &TextFormatter{}

	f, err := os.OpenFile(flag.Arg(0), os.O_RDWR, 0)
	if err != nil {
		log.WithError(err).Error("can't open the iPod device")
		os.Exit(1)
	}
	if st, _ := f.Stat(); st == nil || st.Mode()&os.ModeCharDevice == 0 {
		log.Errorf("%s isn't the iPod device", flag.Arg(0))
		os.Exit(1)
	}
	log.Infof("%s open: the car can see the iPod", flag.Arg(0))

	frames := hid.NewTransport(hid.NewReportReader(f), hid.NewReportWriter(f), hid.DefaultReportDefs)
	c := &conn{serde: &ipod.CommandSerde{}, frames: frames}
	pod := NewIPod(pressButton)
	buttons := &Buttons{press: pressButton}

	// What plays: looked at once a second.
	local := NewLocal(*procRoot)
	go func() {
		var last string
		for {
			n := WithDirection(NowPlaying(local), *direction, time.Now())
			pod.Update(n)
			if s := fmt.Sprintf("%q by %q, playing %v", n.Title, n.Artist, n.Playing); s != last {
				log.Infof("now: %s", s)
				last = s
			}
			time.Sleep(time.Second)
		}
	}()
	// The stereo's notifications: twice a second.
	go func() {
		for {
			time.Sleep(500 * time.Millisecond)
			var b buffer
			pod.Tick(&b)
			c.send(b.cmds)
		}
	}()

	for {
		frame, err := frames.ReadFrame()
		if err == io.EOF {
			log.Warn("the iPod device closed")
			return
		}
		if err != nil {
			log.WithError(err).Error("reading from the car")
			continue
		}
		var in []*ipod.Command
		r := ipod.NewPacketReader(frame)
		for {
			pkt, err := r.ReadPacket()
			if err == io.EOF {
				break
			}
			if err != nil {
				log.WithError(err).Error("a bad packet from the car")
				continue
			}
			c.mu.Lock() // the serde's transaction setting is shared with send
			cmd, err := c.serde.UnmarshalCmd(pkt)
			c.logCmd("<<", cmd, pkt)
			c.mu.Unlock()
			if err != nil && cmd == nil {
				continue
			}
			in = append(in, cmd)
		}
		var out buffer
		for _, cmd := range in {
			handle(pod, buttons, &out, cmd)
		}
		c.send(out.cmds)
	}
}

func handle(pod *IPod, buttons *Buttons, w ipod.CommandWriter, cmd *ipod.Command) {
	switch cmd.ID.LingoID() {
	case ipod.LingoGeneralID:
		// The car has proved itself (or isn't asked to): start the sound.
		if auth, ok := cmd.Payload.(*general.RetDevAuthenticationInfo); ok {
			if auth.Major >= 2 && auth.CertCurrentSection >= auth.CertMaxSection || auth.Major < 2 {
				audio.Start(w)
			}
		}
		general.HandleGeneral(cmd, w, devGeneral)
	case ipod.LingoSimpleRemoteID:
		if st, ok := cmd.Payload.(*simpleremote.ContextButtonStatus); ok {
			buttons.Handle(st)
		}
	case ipod.LingoDisplayRemoteID:
		dispremote.HandleDispRemote(cmd, w, nil)
	case ipod.LingoExtRemoteID:
		if !pod.HandleExtRemote(cmd, w) {
			extremote.HandleExtRemote(cmd, w, nil)
		}
	case ipod.LingoDigitalAudioID:
		if _, ok := cmd.Payload.(*audio.RetAccSampleRateCaps); ok {
			pod.AudioStarted()
		}
		audio.HandleAudio(cmd, w, nil)
	}
}
