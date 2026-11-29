// Pi-hole (README.md): what the helper's "status" says (files/zeroos-pihole),
// read into one struct, and the few ways the screen writes numbers. No LVGL,
// so tests/status_test.cpp checks it without a screen.
#pragma once

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>

namespace zs::pihole {

struct Status {
    std::string mode = "off";      // ethernet, wifi or off
    std::string state = "off";     // on, starting, stopped, error, off
    std::string error;
    std::string iface, address, mac;
    bool carrier = false;
    std::string password;
    std::string api = "off";       // ok, noauth (no CLI password yet), down, off
    long long queries = 0, blocked = 0, domains = 0;
    std::string percent;           // "12.3"
    int clients = 0;
    std::string blocking;          // enabled, disabled, failed, unknown, ""
    int timer = -1;                // seconds until blocking is back; -1: none
    std::string gravity = "never"; // running, done, failed, never
    long long gravity_at = 0;      // when it last ran (Unix time)
    std::string gravity_error;
    std::string router;            // Router's mode: ethernet, usb or ""
};

inline Status parse_status(const std::string& text) {
    Status s;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        auto eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string k = l.substr(0, eq), v = l.substr(eq + 1);
        if (k == "mode") s.mode = v;
        else if (k == "state") s.state = v;
        else if (k == "error") s.error = v;
        else if (k == "iface") s.iface = v;
        else if (k == "address") s.address = v;
        else if (k == "mac") s.mac = v;
        else if (k == "carrier") s.carrier = v == "1";
        else if (k == "password") s.password = v;
        else if (k == "api") s.api = v;
        else if (k == "queries") s.queries = std::atoll(v.c_str());
        else if (k == "blocked") s.blocked = std::atoll(v.c_str());
        else if (k == "domains") s.domains = std::atoll(v.c_str());
        else if (k == "percent") s.percent = v;
        else if (k == "clients") s.clients = std::atoi(v.c_str());
        else if (k == "blocking") s.blocking = v;
        else if (k == "timer") s.timer = v.empty() ? -1 : std::atoi(v.c_str());
        else if (k == "gravity") s.gravity = v;
        else if (k == "gravity_at") s.gravity_at = std::atoll(v.c_str());
        else if (k == "gravity_error") s.gravity_error = v;
        else if (k == "router") s.router = v;
    }
    return s;
}

// 950, 12.3k, 1.2M: a count short enough for the value column.
inline std::string short_count(long long n) {
    char b[32];
    if (n < 1000) std::snprintf(b, sizeof b, "%lld", n);
    else if (n < 10000) std::snprintf(b, sizeof b, "%.1fk", double(n) / 1000);
    else if (n < 1000000) std::snprintf(b, sizeof b, "%lldk", n / 1000);
    else std::snprintf(b, sizeof b, "%.1fM", double(n) / 1e6);
    return b;
}

// 4:59, 59:00, 2h: how long blocking stays paused.
inline std::string short_time(int s) {
    char b[32];
    if (s >= 3600) std::snprintf(b, sizeof b, "%dh%02d", s / 3600, (s % 3600) / 60);
    else std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

// "3 days ago", "2 h ago", "just now": when the lists were last downloaded.
inline std::string ago(long long then, long long now) {
    if (then <= 0) return "never";
    long long d = now - then;
    char b[32];
    if (d < 120) return "just now";
    if (d < 7200) std::snprintf(b, sizeof b, "%lld min ago", d / 60);
    else if (d < 2 * 86400) std::snprintf(b, sizeof b, "%lld h ago", d / 3600);
    else std::snprintf(b, sizeof b, "%lld days ago", d / 86400);
    return b;
}

}  // namespace zs::pihole
