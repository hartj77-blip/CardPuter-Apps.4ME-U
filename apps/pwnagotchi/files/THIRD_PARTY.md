# Third-party code

This app packages **Pwnagotchi** ([jayofelony/pwnagotchi](https://github.com/jayofelony/pwnagotchi),
commit `43fc990d2baa2b24e62fd1c43ef35877ab6ff11b`, version 2.9.5.8, GPL-3.0; see
`LICENSE.md` in `/usr/lib/zeroos/pwnagotchi/`), by evilsocket, jayofelony and
contributors, and runs it headless on ZeroOS. The Pwnagotchi code is not this
repository's; it is fetched at build time by `prepare.sh` and installed with
these changes, so it runs on ZeroOS from Debian's packages:

- a `__main__.py` and a `launch` wrapper, so it runs from the vendored tree
  against ZeroOS's config overlay (`files/zeroos-pwnagotchi.toml`); the wrapper
  makes the unit's key pair with openssl if there is none;
- `pwnagotchi/identity.py` imports `Cryptodome` (Debian's python3-pycryptodome)
  instead of `Crypto`;
- `pwnagotchi/fs/__init__.py` uses `shutil.copytree` instead of `distutils`
  (gone from Python 3.12 on);
- `pwnagotchi/__init__.py` gets a `set_name` that never renames the device or
  reboots it;
- upstream's Raspberry Pi image build (pi-gen, stages, kernel configs) is left
  out.

This package also builds and ships, from source, the two Go binaries Pwnagotchi
drives the radio and the peer grid with (all GPL-3.0, licence texts in
`/usr/share/doc/zeroos-app-pwnagotchi/`):

- **bettercap** ([jayofelony/bettercap](https://github.com/jayofelony/bettercap),
  the `pcapng` branch, commit `16a9918685025642a9920aee9c8f1fd48f40cd32`), by
  evilsocket and contributors. Pwnagotchi drives its REST API.
- **pwngrid** ([jayofelony/pwngrid](https://github.com/jayofelony/pwngrid),
  commit `913a03fe53d9ae69e70ff070c9d35c6ada071e9c`), by evilsocket and
  jayofelony. The peer grid; installed, off by default.
- the **Pwnagotchi caplets** ([jayofelony/caplets](https://github.com/jayofelony/caplets),
  commit `3c90f7871f2c60585ff7c76fb68701ace395285a`), adapted so bettercap's
  REST API stays on loopback and the interface is passed in, not hard-coded.

bettercap and pwngrid are built by `prepare.sh` (`go build`, letting Go fetch
the 1.25 toolchain) and are not modified. The Pwnagotchi character and faces are
the work of the Pwnagotchi project and its contributors.
