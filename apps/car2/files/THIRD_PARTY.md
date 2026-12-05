# Third-party code

Car v2's iPod mode is built on two projects by Andrew Onyshchuk, built when the package is made
(`apps/car2/prepare.sh` names the commits) and shipped in it. Thank you.

## ipod-gadget

The kernel driver that makes the USB port look like an iPod: https://github.com/oandrew/ipod-gadget

Built with one change of ours (`apps/car2/ipod/driver.patch`: a sound packet the car didn't collect is
sent again, where the driver gave it up and went silent after four), for the one kernel ZeroOS runs, into `/usr/lib/zeroos/car2-ipod/<kernel>/`. MIT
licence (`LICENSE.ipod-gadget`, beside this file); the modules declare themselves GPL to the kernel.

## ipod

The iPod Accessory Protocol in Go: https://github.com/oandrew/ipod

Car v2's iPod (`apps/car2/ipod/client/`, ours) is built on its protocol packages, with three files of
its example program (`cmd/ipod`: `general.go`, the iPod's identity, with its name changed to
Cardputer; `formatter.go` and `log.go`), into `/usr/lib/zeroos/car2-ipod/ipod`. MIT licence
(`LICENSE.ipod`, beside this file).

These are linked into it too, each under its own licence (in `licenses/`, beside this file):

- the Go standard library and runtime (BSD-3-Clause)
- github.com/sirupsen/logrus (MIT)
- github.com/davecgh/go-spew (ISC)
- github.com/fullsailor/pkcs7 (MIT)
- golang.org/x/crypto and golang.org/x/sys (BSD-3-Clause)

## Vosk

Directions as text hears the spoken directions with Vosk, by Alpha Cephei:
https://alphacephei.com/vosk/ and https://github.com/alphacep/vosk-api

- The library: the released `vosk-linux-aarch64-0.3.45.zip`, shipped unchanged as
  `/usr/lib/zeroos/car2-voice/libvosk.so` and loaded by Car v2's listener. Apache License 2.0
  (`LICENSE.vosk`, beside this file). It contains Kaldi (Apache License 2.0) and OpenFST
  (Apache License 2.0), which Vosk is built on.
- The model: `vosk-model-small-en-us-0.15`, shipped unchanged in
  `/usr/share/zeroos/car2-voice/model`. Apache License 2.0.

`apps/car2/prepare.sh` downloads both when the package is made and checks their SHA-256. Thank you.
