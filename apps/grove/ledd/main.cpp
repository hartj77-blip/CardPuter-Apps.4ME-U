// zeroos-grove-ledd: lights a NeoPixel (WS2812 / SK6812) strip on the Grove
// port (apps/grove/README.md). Runs as root, started by its systemd socket when the
// Grove app (or a script) connects to /run/zeroos-grove-ledd.sock.
//
// Talk to it one line at a time; each line gets one reply, "ok ..." or
// "error <why>":
//   set effect=rainbow color=ff0000 brightness=25 speed=5 count=15
//   set effect=pixels pixels=ff0000,00ff00,0000ff
//   set timer=15m          (off in 15 minutes; timer=off cancels)
//   set on_at=19:00 off_at=23:30   (every day; off cancels)
//   on                     (the last look it had)
//   off
//   status      -> ok <settings> <timers> hardware=on|off|error [error=<why>]
//
// The strip keeps its effect after the client goes. With the strip off, the
// Grove pins go back to the UART (for a Grove GPS) within two seconds, and
// the service exits after a minute with no one connected, unless it has an
// on_at time to keep. The last look and the daily times are saved in
// /var/lib/zeroos-grove-ledd/state, and the service also starts at boot to
// pick them up.
#include <fcntl.h>
#include <glob.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <grp.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "../leds.h"
#include "smi_ws2812.h"

namespace {
using namespace zs;
using Clock = std::chrono::steady_clock;

volatile sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

struct Options {
    std::string socket = "/run/zeroos-grove-ledd.sock";
    ledd::SmiOptions smi;
    int max_ma = 500;
    bool dry_run = false;   // no hardware: print frames (tests, the simulator)
    std::string state = "/var/lib/zeroos-grove-ledd/state";   // "" keeps nothing
};

// The local time of day in minutes. ZEROOS_LEDD_TIME=HH:MM:SS (tests) makes
// the clock start there.
long g_clock_offset = 0;
int local_minute() {
    time_t now = std::time(nullptr) + g_clock_offset;
    tm t{};
    localtime_r(&now, &t);
    return t.tm_hour * 60 + t.tm_min;
}
void fake_clock(const char* hms) {
    int h = 0, m = 0, sec = 0;
    if (!hms || std::sscanf(hms, "%d:%d:%d", &h, &m, &sec) != 3) return;
    time_t now = std::time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    g_clock_offset = long(h * 3600 + m * 60 + sec) - long(t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
}

// The last look and the daily times, kept across restarts: one settings line.
leds::Settings load_state(const std::string& path) {
    leds::Settings s;
    s.effect = leds::Effect::Rainbow;
    std::string line;
    if (!path.empty()) {
        std::ifstream f(path);
        std::getline(f, line);
    }
    leds::Settings n = s;
    if (!line.empty() && leds::apply_line(line, &n).empty()) s = n;
    s.timer = 0;
    if (s.effect == leds::Effect::Off) s.effect = leds::Effect::Rainbow;
    return s;
}
void save_state(const std::string& path, const leds::Settings& look, const leds::Settings& now) {
    if (path.empty()) return;
    leds::Settings k = look;
    k.on_at = now.on_at;
    k.off_at = now.off_at;
    k.timer = 0;
    std::string line = leds::to_line(k) + " on_at=" + (k.on_at < 0 ? "off" : leds::hhmm(k.on_at)) +
                       " off_at=" + (k.off_at < 0 ? "off" : leds::hhmm(k.off_at));
    std::string old;
    std::getline(std::ifstream(path), old);
    if (old == line) return;
    std::string tmp = path + ".new";
    {
        std::ofstream f(tmp);
        if (!(f << line << "\n")) return;
    }
    std::rename(tmp.c_str(), path.c_str());
}

// The strip: the SMI driver, or for --dry-run a log on stdout.
class Strip {
public:
    explicit Strip(const Options& o) : o_(o) {}
    bool ready() const { return o_.dry_run ? dry_open_ : smi_.is_open(); }
    bool open() {
        if (o_.dry_run) {
            dry_open_ = true;
            std::printf("strip: open\n");
            std::fflush(stdout);
            return true;
        }
        ext_5v_on();
        grove_to_uart();
        if (smi_.open(o_.smi)) {
            std::fprintf(stderr, "zeroos-grove-ledd: lit, on DMA channel %d\n", smi_.dma_channel());
            return true;
        }
        grove_restore();
        return false;
    }
    // Lit: keep the Grove 5 V on (Maps and Mesh switch it off when you leave them).
    void keep_power() {
        if (!o_.dry_run) ext_5v_on();
    }
    bool show(const std::vector<leds::Rgb>& px) {
        if (o_.dry_run) {
            std::string l;
            for (auto& p : px) l += leds::hex(p) + " ";
            if (l != last_) std::printf("strip: %s\n", l.c_str());
            last_ = l;
            std::fflush(stdout);
            return true;
        }
        grb_.clear();
        for (auto& p : px) {   // WS2812 and SK6812 take green, red, blue
            grb_.push_back(p.g);
            grb_.push_back(p.r);
            grb_.push_back(p.b);
        }
        return smi_.show(grb_);
    }
    void close() {
        if (o_.dry_run) {
            if (dry_open_) std::printf("strip: closed\n");
            std::fflush(stdout);
            dry_open_ = false;
            last_.clear();
            return;
        }
        smi_.close();
        grove_restore();
    }
    std::string error() const { return o_.dry_run ? "" : smi_.error(); }

private:
    // The Grove port's own 5 V (grove_5v_out, on M5's IO expander): on
    // whenever the strip is lit, and left on afterwards; ZeroShell turns it
    // off. Only that one: ext_5v_out powers the EXT header, where the Cap
    // LoRa-1262's GPS would then send on GPIO 15, the strip's data wire.
    // An image without grove_5v_out gets every */5v* switch, as before.
    static void ext_5v_on() {
        glob_t g{};
        if (glob("/sys/class/leds/grove_5v_out", 0, nullptr, &g) != 0) {
            globfree(&g);
            g = glob_t{};
            if (glob("/sys/class/leds/*5v*", 0, nullptr, &g) != 0) {
                globfree(&g);
                return;
            }
        }
        for (size_t i = 0; i < g.gl_pathc; ++i) {
            std::string d = g.gl_pathv[i];
            int now = 0;
            std::ifstream(d + "/brightness") >> now;
            if (now > 0) continue;
            std::string max = "1";
            std::ifstream(d + "/max_brightness") >> max;
            std::ofstream(d + "/brightness") << max;
        }
        globfree(&g);
    }

    // GPIO 4 switches the Grove port between the UART pins (GPIO 14 and 15,
    // off) and I2C1 (on). M5's device tree makes it an LED, grove_fun. The
    // strip needs the UART side; whatever it was is put back afterwards.
    static constexpr const char* kGroveFun = "/sys/class/leds/grove_fun/brightness";
    void grove_to_uart() {
        if (o_.dry_run) return;
        int was = -1;
        if (std::ifstream f(kGroveFun); f) f >> was;
        if (was < 0) return;   // no such LED: the port is wired some other way
        if (fun_saved_ < 0) fun_saved_ = was;
        if (was > 0) std::ofstream(kGroveFun) << 0;
    }
    void grove_restore() {
        if (o_.dry_run || fun_saved_ < 0) return;
        if (fun_saved_ > 0) std::ofstream(kGroveFun) << fun_saved_;
        fun_saved_ = -1;
    }

    const Options& o_;
    ledd::SmiStrip smi_;
    std::vector<uint8_t> grb_;
    bool dry_open_ = false;
    std::string last_;
    int fun_saved_ = -1;   // grove_fun before the strip took the port, or -1
};

struct Client {
    int fd;
    std::string in;
};

bool send_all(int fd, const std::string& s) {
    size_t off = 0;
    while (off < s.size()) {
        ssize_t n = send(fd, s.data() + off, s.size() - off, MSG_NOSIGNAL);
        if (n <= 0) return false;
        off += size_t(n);
    }
    return true;
}

int listen_socket(const Options& o, bool* activated) {
    // systemd socket activation: our listening socket is fd 3.
    const char* pid = std::getenv("LISTEN_PID");
    const char* fds = std::getenv("LISTEN_FDS");
    if (pid && fds && std::atoi(pid) == getpid() && std::atoi(fds) >= 1) {
        *activated = true;
        fcntl(3, F_SETFD, FD_CLOEXEC);
        return 3;
    }
    *activated = false;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (fd < 0 || o.socket.size() >= sizeof a.sun_path) return -1;
    std::strcpy(a.sun_path, o.socket.c_str());
    unlink(o.socket.c_str());
    if (bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0 || listen(fd, 4) < 0) return -1;
    // Started by hand as root: let the gpio group (ZeroShell's user) in.
    if (group* g = getgrnam("gpio"); g && geteuid() == 0) {
        if (chown(o.socket.c_str(), 0, g->gr_gid) == 0) chmod(o.socket.c_str(), 0660);
    }
    return fd;
}

void usage() {
    std::fprintf(stderr,
                 "usage: zeroos-grove-ledd [--socket PATH] [--state PATH] [--pins 14,15] [--dma N] [--max-ma N] [--dry-run]\n"
                 "--dma N uses DMA channel N; by default it picks a free one.\n"
                 "Lights a NeoPixel strip on the Cardputer Zero's Grove port (apps/grove/README.md).\n");
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                usage();
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--socket") o.socket = next();
        else if (a == "--dma") o.smi.dma_channel = std::atoi(next().c_str());
        else if (a == "--max-ma") o.max_ma = std::atoi(next().c_str());
        else if (a == "--dry-run") o.dry_run = true;
        else if (a == "--state") o.state = next();
        else if (a == "--pins") {
            o.smi.pins.clear();
            std::string v = next();
            for (size_t p = 0; p < v.size();) {
                size_t q = v.find(',', p);
                if (q == std::string::npos) q = v.size();
                o.smi.pins.push_back(std::atoi(v.substr(p, q - p).c_str()));
                p = q + 1;
            }
        } else {
            usage();
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }
    o.smi.max_leds = leds::kMaxLeds;
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);

    bool activated = false;
    int lfd = listen_socket(o, &activated);
    if (lfd < 0) {
        std::fprintf(stderr, "zeroos-grove-ledd: can't listen on %s: %s\n", o.socket.c_str(), std::strerror(errno));
        return 1;
    }

    fake_clock(std::getenv("ZEROOS_LEDD_TIME"));
    Strip strip(o);
    // The look the strip had when it was last lit, for "on" and on_at.
    leds::Settings last = load_state(o.state);
    leds::Settings s;
    s.on_at = last.on_at;
    s.off_at = last.off_at;
    s.count = last.count;
    Clock::time_point off_at_deadline{};   // the timer: when to turn off, or {} for none
    int last_minute = local_minute();
    std::vector<leds::Rgb> px;
    std::vector<Client> clients;
    std::string hw_error;
    auto start = Clock::now();
    auto last_show = Clock::time_point{}, last_power = Clock::now(), off_since = Clock::now(), alone_since = Clock::now(),
         retry_at = Clock::time_point{};
    bool dirty = true;

    auto ms_since = [](Clock::time_point t) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
    };
    auto remember = [&]() {
        if (s.effect != leds::Effect::Off) {
            last = s;
            last.timer = 0;
        }
        save_state(o.state, last, s);
    };
    auto status = [&]() {
        s.timer = 0;
        if (off_at_deadline != Clock::time_point{}) {
            auto left = std::chrono::duration_cast<std::chrono::milliseconds>(off_at_deadline - Clock::now()).count();
            s.timer = int(std::max<long long>(1, (left + 999) / 1000));
        }
        std::string l = "ok " + leds::to_line(s) + " " + leds::timers_line(s) + " hardware=" +
                        (strip.ready() ? "on" : hw_error.empty() ? "off" : "error");
        if (!hw_error.empty()) l += " error=" + hw_error;
        return l;
    };
    auto handle = [&](const std::string& line) -> std::string {
        std::string cmd = line.substr(0, line.find(' '));
        std::string rest = line.size() > cmd.size() ? line.substr(cmd.size() + 1) : "";
        if (cmd == "set") {
            leds::Settings n = s;
            std::string e = leds::apply_line(rest, &n);
            if (!e.empty()) return "error " + e;
            bool timer_given = (" " + rest).find(" timer=") != std::string::npos;
            s = n;
            if (timer_given)
                off_at_deadline = s.timer > 0 ? Clock::now() + std::chrono::seconds(s.timer) : Clock::time_point{};
            if (s.effect == leds::Effect::Off) off_at_deadline = {};
            dirty = true;
            if (s.effect != leds::Effect::Off) retry_at = {};   // try the hardware again now
            remember();
            return status();
        }
        if (cmd == "on") {
            if (s.effect == leds::Effect::Off) {
                leds::Settings n = last;
                n.on_at = s.on_at;
                n.off_at = s.off_at;
                s = n;
                dirty = true;
                retry_at = {};
            }
            return status();
        }
        if (cmd == "off") {
            s.effect = leds::Effect::Off;
            off_at_deadline = {};
            dirty = true;
            remember();
            return status();
        }
        if (cmd == "status") return status();
        if (cmd == "help") return "ok commands: set key=value..., on, off, status";
        return "error unknown command '" + cmd + "' (set, on, off, status)";
    };

    while (!g_stop) {
        // The timer, then the daily times (checked each new minute).
        if (off_at_deadline != Clock::time_point{} && Clock::now() >= off_at_deadline) {
            s.effect = leds::Effect::Off;
            off_at_deadline = {};
            dirty = true;
        }
        if (int m = local_minute(); m != last_minute) {
            last_minute = m;
            if (m == s.on_at && s.effect == leds::Effect::Off) {
                handle("on");
            }
            if (m == s.off_at && s.effect != leds::Effect::Off) {
                s.effect = leds::Effect::Off;
                off_at_deadline = {};
                dirty = true;
            }
        }
        bool lit = s.effect != leds::Effect::Off;
        if (lit) off_since = Clock::now();

        // Draw: animations at ~50 fps, still pictures again every 2 s (a
        // strip plugged in late, or a glitch, puts itself right).
        if (lit && !strip.ready() && Clock::now() >= retry_at) {
            if (strip.open()) {
                hw_error.clear();
            } else {
                hw_error = strip.error();
                std::fprintf(stderr, "zeroos-grove-ledd: %s\n", hw_error.c_str());
                retry_at = Clock::now() + std::chrono::seconds(5);
            }
            dirty = true;
        }
        if (strip.ready()) {
            if (lit && ms_since(last_power) > 2000) {
                strip.keep_power();
                last_power = Clock::now();
            }
            if (dirty || leds::animated(s.effect) || ms_since(last_show) > 2000) {
                leds::render(s, uint32_t(ms_since(start)), &px, o.max_ma);
                if (!lit) px.assign(px.size(), leds::Rgb{});
                if (!strip.show(px)) {
                    hw_error = strip.error();
                    std::fprintf(stderr, "zeroos-grove-ledd: %s\n", hw_error.c_str());
                }
                last_show = Clock::now();
                dirty = false;
            }
            // Off for 2 s: dark strip, pins back to the UART.
            if (!lit && ms_since(off_since) > 2000) strip.close();
        }
        if (!lit && clients.empty() && activated && s.on_at < 0 && ms_since(alone_since) > 60000 &&
            ms_since(off_since) > 60000)
            break;   // systemd starts us again on the next connection (or at boot)

        int timeout = strip.ready() && leds::animated(s.effect) ? 20 : strip.ready() || lit ? 500 : 2000;
        std::vector<pollfd> pf{{lfd, POLLIN, 0}};
        for (auto& c : clients) pf.push_back({c.fd, POLLIN, 0});
        if (poll(pf.data(), pf.size(), timeout) < 0) continue;

        if (pf[0].revents & POLLIN) {
            int c = accept4(lfd, nullptr, nullptr, SOCK_CLOEXEC);
            if (c >= 0) {
                if (clients.size() >= 8) close(c);
                else clients.push_back({c, ""});
            }
        }
        for (size_t i = pf.size() - 1; i >= 1; --i) {
            if (!pf[i].revents) continue;
            Client& c = clients[i - 1];
            char buf[2048];
            ssize_t n = recv(c.fd, buf, sizeof buf, 0);
            bool gone = n <= 0;
            if (n > 0) c.in.append(buf, size_t(n));
            size_t nl;
            while (!gone && (nl = c.in.find('\n')) != std::string::npos) {
                std::string line = c.in.substr(0, nl);
                c.in.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) continue;
                gone = !send_all(c.fd, handle(line) + "\n");
            }
            if (c.in.size() > 8192) gone = true;   // no line that long is ours
            if (gone) {
                close(c.fd);
                clients.erase(clients.begin() + long(i - 1));
                if (clients.empty()) alone_since = Clock::now();
            }
        }
    }

    // Stopping: dark strip, pins back.
    if (strip.ready()) {
        leds::Settings dark = s;
        dark.effect = leds::Effect::Off;
        leds::render(dark, 0, &px);
        strip.show(px);
    }
    strip.close();
    for (auto& c : clients) close(c.fd);
    if (!activated) unlink(o.socket.c_str());
    return 0;
}
