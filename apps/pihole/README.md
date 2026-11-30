# Pi-hole: ad blocking for your whole network

The **Pi-hole** app runs [Pi-hole](https://pi-hole.net) on the Cardputer. Plug the Cardputer into your
home router and set the router to use it for DNS. Every phone, laptop, TV and console on your network
then stops loading ads and trackers. You don't need to install anything on those devices.

```
phone, TV, laptop --"where is ads.example.com?"--> Cardputer (Pi-hole) --> 0.0.0.0: nothing loads
                  --"where is example.com?"------> Cardputer (Pi-hole) --> 1.1.1.1 --> the real answer
```

It is the real Pi-hole: Pi-hole's own FTL (its DNS server, web server and API), its scripts and its
web admin. These are the files Pi-hole's installer puts on a Raspberry Pi, and they go in the same
places. So the `pihole` command, the web admin and [Pi-hole's documentation](https://docs.pi-hole.net)
work as they do anywhere else. The app on the Cardputer is a control panel on top.

**Is it safe?** Pi-hole is open source (EUPL-1.2) and widely used. This package doesn't change it: it
takes Pi-hole's published release, pinned to one version and checked against its SHA-256 when the
package is built ([`prepare.sh`](prepare.sh)). Every build happens in public on GitHub Actions. There,
the CI starts Pi-hole for real, downloads the real blocklist and checks that blocked names come back
as `0.0.0.0` ([`tests/pihole-live.sh`](tests/pihole-live.sh)). Apps are installed and updated through
ZeroOS's Apps app, which checks every package against the signed index. Your DNS queries stay on the
Cardputer, and only the names Pi-hole doesn't block go out to the upstream server (Cloudflare,
`1.1.1.1`, unless you change it).

## Setting it up

1. Install **Pi-hole** from **Apps**.
2. Connect the Cardputer to your router. You can do it either way:
   - **Ethernet** (best): a network cable from the Cardputer's Ethernet port to a free port on the
     router, with the **Host / Slave switch** on the left set to **Host**.
   - **Wi-Fi**: the Cardputer joined to your home Wi-Fi (**Settings > Wi-Fi**).
3. Open **Pi-hole** and press Enter on **Ethernet** (or **Wi-Fi**). It says **starting...**, then
   **on**. The first time, it downloads the blocklist in the background, which takes a minute or two.
4. The panel shows **Your router's DNS:** and an address such as `192.168.1.50`. In your router's
   settings, give that address as the **DNS server** for the network. The setting is usually under
   LAN, DHCP or DNS. Leave the second DNS server empty if you can: devices also use a second server,
   and that one doesn't block.
5. **Reserve the address** in the router so the Cardputer always gets the same one. This is
   usually called "DHCP reservation", "static lease" or "always use this IP address". Most routers
   list the Cardputer among the connected devices. Its MAC address is also shown by
   `ip link show eth0` (or `wlan0`) in Terminal.
6. Devices pick the new DNS server up when they reconnect. Turn their Wi-Fi off and on again, or
   restart them.

After that, the panel counts the queries and how many were blocked, and shows how many devices are
using it. The Cardputer has to stay on to do this. Keep it on a charger, as you would with a
Raspberry Pi. The screen can be off.

### If your router won't let you change the DNS server

Many ISP routers lock it. Pi-hole can then give out the addresses itself, as its own DHCP server:

1. Give the Cardputer a fixed address first, because it can't ask the router for one any more. In
   Terminal, `nmcli -t -f NAME,DEVICE connection show --active` shows the connection on `eth0`.
   Then, with your own network's numbers:

   ```bash
   sudo nmcli connection modify "Wired connection 1" ipv4.method manual ipv4.addresses 192.168.1.2/24 ipv4.gateway 192.168.1.1 ipv4.dns 1.1.1.1
   ```

   ```bash
   sudo nmcli connection up "Wired connection 1"
   ```

2. In the web admin, **Settings > DHCP**: turn the DHCP server on, with a range in your network
   that doesn't include the Cardputer's address, and the router as the gateway.
3. In the router's settings, turn **its** DHCP server off. Two DHCP servers on one network fight.

If anything goes wrong, turn the router's DHCP back on and Pi-hole's off, and your network is as it
was.

### IPv6

If your router hands out IPv6 addresses, it may also tell devices about its own IPv6 DNS server, and
they then go around Pi-hole. Turn that off in the router (often "IPv6 DNS: none" or "use IPv4 DNS
only"). Give the router the Cardputer's **IPv4** address (or its private IPv6, `fd…`): Pi-hole doesn't
answer on its public IPv6 address (`2…`), so it can't be used from the internet. Pi-hole's [guide](https://docs.pi-hole.net/routers/) has notes for many routers.

## Using the app

| Row | Enter | Panel |
| --- | --- | --- |
| **Ethernet** | Turns Pi-hole on, answering on the Ethernet port, or off | Today's queries, how many were blocked, how many devices, and the address to give your router |
| **Wi-Fi** | The same, answering on Wi-Fi | The same |
| **Blocking** | Pauses blocking for 5 minutes, or blocks again | How long until ads are blocked again |
| **Web admin** | (nothing) | The web admin's address, its password and a QR code of the address |
| **Blocklists** | Downloads the lists again | How many names are blocked, and when the lists were last downloaded |

**1** to **5** choose a row, as Enter on it does (so **2** turns Pi-hole on over Wi-Fi). Turning a
running Pi-hole off asks first, from the row or the menu. **Tab** opens the menu, and **Ctrl** with the letter runs an item
straight away:

| Menu | Does |
| --- | --- |
| P: Pause 5 minutes | Ads load again for 5 minutes, then blocking comes back by itself |
| H: Pause 1 hour | The same, for an hour |
| U: Pause until resumed | Until you resume it |
| R: Resume blocking | Block again now |
| G: Update blocklists | Download the lists again (`pihole -g`) |
| N: New web admin password | Asks first. The old password stops working |
| O: Turn Pi-hole off | Stops answering DNS. Turn your router's DNS setting back first, or devices can't look up names |

Pausing is for a site that blocking breaks, such as a shop's checkout or an email link that goes
through a tracker. To stop that happening every time, allow the name in the web admin (**Domains**).

Pi-hole answers on **one** network: Ethernet or Wi-Fi. Turning one on turns the other off. It
**stays on after a restart**, and comes back by itself when the Cardputer starts.

## The web admin

Open the address from the **Web admin** row in a browser on any device on your network, or scan its
QR code with a phone. The address is `http://<address>/admin`, or `http://pi.hole/admin` once the
device uses Pi-hole for DNS. Sign in with the password on the same row.

Everything Pi-hole can do is in there: the query log, adding and removing blocklists, allowing or
blocking single names, groups for different devices, local DNS names, the DHCP server and the
upstream servers. It is Pi-hole's own web admin, so
[Pi-hole's documentation](https://docs.pi-hole.net) applies.

Two settings belong to this app and are set again each time you turn Pi-hole on in it:

- **Settings > DNS > Interface settings**: the app sets **None** and tells Pi-hole which network to
  answer on (`misc.dnsmasq_lines`: `interface=eth0` or `interface=wlan*`, with `bind-dynamic`).
  This means Pi-hole never answers on a network it shouldn't, such as a café's Wi-Fi when you're
  answering on Ethernet. It also leaves the DNS port free on the other networks, so
  [Router](../router/README.md) can share the USB-C port with a laptop at the same time.
- **Updates**: Pi-hole updates come with the app, from **Apps**. `pihole -up` says so, and the web
  admin doesn't offer updates.

## The `pihole` command

In Terminal, `pihole` works as Pi-hole documents it. Some examples: `pihole status`, `pihole -q
example.com` (which list blocks a name), `pihole allow example.com`, `pihole deny example.com`,
`sudo pihole -g` (update the lists) and `sudo pihole setpassword`. A password set this way isn't
the one the app shows. Use **N** in the app to get a new one it can show.

## When something is wrong

| The app says | What to do |
| --- | --- |
| Router is using the Ethernet port: turn it off first | The [Router](../router/README.md) app is sharing the Ethernet port with a laptop. One job at a time: turn that off, or use Pi-hole on Wi-Fi. The same goes for [Net Tools](../net/README.md)' Share, which the app can't see: turn Share off before Pi-hole on Ethernet. |
| Plug the Ethernet cable into your router | Pi-hole is on, but there is no cable link. Check the cable and the **Host** switch. |
| Waiting for an address on Ethernet... | The router hasn't given the Cardputer an address yet. Check that the router's DHCP is on, or give the Cardputer a fixed address (above). |
| Failed | Pi-hole didn't start. Over SSH, `journalctl -u pihole-FTL` says why. |
| Update failed | The lists couldn't be downloaded. Check that the Cardputer is online, then **G** again. The old lists stay in use meanwhile. |
| Devices still show ads | They still use another DNS server. Check the router's setting, reconnect the device, and see IPv6 above. Some apps (YouTube's, for example) show ads from the same servers as their videos, and DNS can't block those. |
| A site doesn't work | Pause blocking (Enter on **Blocking**). If that fixes it, allow the name it needs in the web admin's **Query log**. |

`pihole status` and `cat /run/zeroos/pihole.state` show what the app sees.
`systemctl status pihole-FTL` and `journalctl -u zeroos-pihole@ethernet` show what happened.

## How it works

| Piece | What it does |
| --- | --- |
| `pihole-FTL` (`/usr/bin`) | Pi-hole's DNS server, with the web server and the API built in. Pi-hole's own arm64 release, unchanged. It runs as the `pihole` user, from Pi-hole's own `pihole-FTL.service` |
| The core scripts | `/etc/.pihole`, `/opt/pihole` and `/usr/local/bin/pihole`, as Pi-hole's installer lays them out. Two changes: `pihole -up`, `repair`, `checkout` and `uninstall` point to the Apps app, and the logrotate file is filled in as the installer does it |
| The web admin | `/var/www/html/admin`, served by FTL on port 80 (and 443 with its own certificate) |
| `zeroos-pihole-setup.service` | At boot (and when the app is installed): makes the `pihole` user, Pi-hole's first settings (the [StevenBlack](https://github.com/StevenBlack/hosts) blocklist, Cloudflare upstream, a random password), and starts Pi-hole if it was on |
| `zeroos-pihole-firewall` (`/usr/lib/zeroos/pihole-firewall`) | Run by `pihole-FTL.service`'s ZeroOS drop-in before FTL starts (FTL doesn't start without it): an nftables table (`inet zeroos_pihole`) lets DNS (53) and the web admin (80, 443) be reached only from this device, private IPv4, link-local, IPv6's private range (`fc00::/7`) and the tailnet. On a network that gives out public IPv6 addresses, Pi-hole would otherwise answer the whole internet: an open resolver, and the web admin's login. Removed when FTL stops |
| `zeroos-pihole@ethernet`, `@wifi`, `@off`, `@password` | What the app asks for, run as root by `/usr/lib/zeroos/pihole`. polkit (`92-zeroos-pihole.rules`) lets the app start these, and nothing else |
| `zeroos-pihole-gravity.service` and `.timer` | `pihole -g`: the first time Pi-hole is on, once a week (Sunday night, as Pi-hole's cron job does), and from the app |
| `zeroos-pihole-clipw.path` | FTL writes a new password for the command line each time it starts (`/etc/pihole/cli_pw`). This hands a copy to the app, read as the `pihole` user, so the app can read the numbers and pause blocking. That password can't change Pi-hole's settings |
| `zeroos-pihole-upgrade.path` | After an update from Apps, restarts FTL so the new one answers |

Removing the app stops Pi-hole and removes its programs. Your settings, lists and query history stay
in `/etc/pihole`, so installing it again carries on where you left off. Delete that folder for a
fresh start.

### How it is built and tested

- [`prepare.sh`](prepare.sh) fetches FTL's release binary (checked against its SHA-256) and Pi-hole's
  core and web admin at fixed commits.
- [`tests/pihole-test.sh`](tests/pihole-test.sh) runs the helper on a PC, with stand-ins for
  `pihole-FTL`, `systemctl` and the API: setup, on and off, the listening settings, the boot,
  the numbers, pausing, the blocklists and the password.
- [`tests/pihole-live.sh`](tests/pihole-live.sh) runs in CI's Debian trixie arm64 container,
  after every app has been installed and removed there. It installs this package with the real apt,
  starts the real FTL as the `pihole` user and downloads the real blocklist. Then it checks that FTL
  listens only on `eth0` and loopback, that a listed name comes back as `0.0.0.0` (and not while
  paused), that the helper works as the home-screen user, and that the web admin accepts the
  password the app shows.
- [`tests/status_test.cpp`](tests/status_test.cpp) checks how the screen reads the helper's lines
  and writes the numbers.

## Not checked on a device yet

- Pi-hole on a real Cardputer Zero, over Ethernet and over Wi-Fi, for a whole day.
- How much battery it uses with the screen off. A charger is recommended either way.
- Pi-hole on Wi-Fi with **Settings > Battery > Wi-Fi off with screen** on: that setting turns Wi-Fi
  off 10 minutes after the screen goes off, and Pi-hole with it. It is off by default; leave it off
  for Pi-hole on Wi-Fi.
- Pi-hole as the network's DHCP server.

## Limits

- Pi-hole blocks by name. Ads served from the same name as the content (YouTube, some streaming
  apps) can't be blocked this way.
- Devices set to their own DNS (DNS over HTTPS in a browser, or Android's Private DNS) skip it.
- One network at a time: Ethernet or Wi-Fi.
- Port 80 is the web admin's. Nothing else on ZeroOS uses it.
