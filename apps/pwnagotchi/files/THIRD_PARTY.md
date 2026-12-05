# Third-party code

This app packages **Pwnagotchi** ([jayofelony/pwnagotchi](https://github.com/jayofelony/pwnagotchi),
GPL-3.0) and runs it headless on ZeroOS. The Pwnagotchi code is not this
repository's; it is fetched at build time by `prepare.sh` and installed, with a
`__main__.py` and a `launch` wrapper added so it runs from the vendored tree
against ZeroOS's config overlay (`files/zeroos-pwnagotchi.toml`).

Pwnagotchi also needs **bettercap** (GPL-3.0) and **pwngrid** (GPL-3.0) to
drive the radio and the peer grid. Those are not packaged by this app yet; see
the README's "What's left".

The Pwnagotchi character and faces are the work of the Pwnagotchi project and
its contributors.
