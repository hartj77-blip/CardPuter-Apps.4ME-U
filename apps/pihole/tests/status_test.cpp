// Pi-hole's status lines and number formats (status.h), with no screen.
#include <cstdio>
#include <string>

#include "apps/pihole/status.h"

using namespace zs::pihole;

static int fails = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++fails;
}

int main() {
    Status s = parse_status(
        "mode=ethernet\nstate=on\nerror=\niface=eth0\naddress=192.168.1.50\nmac=aa:bb:cc:dd:ee:ff\n"
        "carrier=1\npassword=abc23\napi=ok\nqueries=12345\nblocked=2345\npercent=19.0\ndomains=81234\n"
        "clients=7\nblocking=disabled\ntimer=299\ngravity=done\ngravity_at=1700000000\nrouter=usb\n"
        "garbage line\nunknown=1\n");
    check(s.mode == "ethernet" && s.state == "on", "mode and state");
    check(s.address == "192.168.1.50" && s.iface == "eth0" && s.carrier, "interface");
    check(s.queries == 12345 && s.blocked == 2345 && s.percent == "19.0", "numbers");
    check(s.domains == 81234 && s.clients == 7, "lists and clients");
    check(s.blocking == "disabled" && s.timer == 299, "paused blocking");
    check(s.gravity == "done" && s.gravity_at == 1700000000, "blocklists");
    check(s.router == "usb" && s.password == "abc23", "router and password");

    Status off = parse_status("mode=off\nstate=off\ntimer=\n");
    check(off.state == "off" && off.timer == -1 && off.api == "off", "off, no timer");
    check(parse_status("").gravity == "never", "nothing at all");

    check(short_count(950) == "950", "950");
    check(short_count(1234) == "1.2k", "1.2k");
    check(short_count(81234) == "81k", "81k");
    check(short_count(1234567) == "1.2M", "1.2M");
    check(short_time(299) == "4:59", "4:59");
    check(short_time(3600) == "1h00", "1h00");
    check(ago(0, 100) == "never", "never");
    check(ago(1000, 1030) == "just now", "just now");
    check(ago(1000, 1000 + 600) == "10 min ago", "10 min ago");
    check(ago(1000, 1000 + 3 * 86400) == "3 days ago", "3 days ago");

    if (fails) std::printf("%d failed\n", fails);
    return fails ? 1 : 0;
}
