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

Pwnagotchi also needs **bettercap** (GPL-3.0) and **pwngrid** (GPL-3.0) to
drive the radio and the peer grid. Those are not packaged by this app yet; see
the README's "What's left".

The Pwnagotchi character and faces are the work of the Pwnagotchi project and
its contributors.
