// zeroos-grove-inputd: M5Stack's Unit Scroll and Unit Dual Button as keys
// for ZeroShell (apps/grove/README.md). Runs as root, started at boot and by
// its systemd socket when the Grove app (or a script) connects to
// /run/zeroos-grove-inputd.sock.
//
// It types through a uinput keyboard, "ZeroOS Grove controls", which ZeroShell
// picks up like a USB keyboard. The settings are in apps/grove/controls.h.
//
// Talk to it one line at a time; each line gets one reply, "ok ..." or
// "error <why>":
//   set scroll=on scroll_port=cap wheel=volume push=enter light=battery
//   set buttons=on red=esc blue=tab
//   status   -> ok <settings> scroll_unit=off|found|missing|error
//               buttons_unit=off|ready|noisy|busy|error keyboard=on|off
//               [firmware=N] [error=<why>]
//
// The Scroll (I2C address 0x40) is read on I2C bus 1, which the Zero's
// built-in parts share. In the Cap LoRa-1262's Grove port it needs the cap's
// 5 V (ext_5v_out); in the Zero's own port, the port switched to I2C
// (grove_fun) and its 5 V (grove_5v_out). Both are switched on again every
// two seconds while the Scroll is in use, as other apps turn them off.
//
// The Dual Button is two GPIO pins, 14 (yellow wire, red button) and 15
// (white wire, blue button), so only on the Zero's own Grove port, with the
// port on its UART side. A lit LED strip has those pins; the buttons wait
// until it is off. The pins get their old function back when the buttons
// are turned off.
#include <fcntl.h>
#include <glob.h>
#include <grp.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <linux/uinput.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "../controls.h"

namespace {
using namespace zs;
using Clock = std::chrono::steady_clock;

volatile sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

struct Options {
    std::string socket = "/run/zeroos-grove-inputd.sock";
    std::string state = "/var/lib/zeroos-grove-inputd/state";   // "" keeps nothing
    std::string i2c = "/dev/i2c-1";
    bool dry_run = false;   // no hardware (tests)
};

uint32_t now_ms() {
    static const auto start = Clock::now();
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
}

controls::Settings load_state(const std::string& path) {
    controls::Settings s;
    std::string line;
    if (!path.empty()) std::getline(std::ifstream(path), line);
    controls::Settings n = s;
    if (!line.empty() && controls::apply_line(line, &n).empty()) s = n;
    return s;
}
void save_state(const std::string& path, const controls::Settings& s) {
    if (path.empty()) return;
    std::string line = controls::to_line(s), old;
    std::getline(std::ifstream(path), old);
    if (old == line) return;
    std::string tmp = path + ".new";
    {
        std::ofstream f(tmp);
        if (!(f << line << "\n")) return;
    }
    std::rename(tmp.c_str(), path.c_str());
}

// ---- Power and the Grove port's switch (M5's device tree LEDs) ----------
int read_led(const std::string& name) {
    int v = -1;
    std::ifstream("/sys/class/leds/" + name + "/brightness") >> v;
    return v;
}
void write_led(const std::string& name, int v) {
    std::ofstream("/sys/class/leds/" + name + "/brightness") << v;
}
// Switch a 5 V output on if it is off (an image without it: nothing).
void power_on(const std::string& name) {
    if (read_led(name) == 0) {
        int max = 1;
        std::ifstream("/sys/class/leds/" + name + "/max_brightness") >> max;
        write_led(name, max > 0 ? max : 1);
    }
}

// ---- The keyboard ZeroShell sees -----------------------------------------
class Keyboard {
public:
    ~Keyboard() { close(); }
    bool open() {
        if (fd_ >= 0) return true;
        fd_ = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd_ < 0) {
            error_ = std::string("can't open /dev/uinput: ") + std::strerror(errno);
            return false;
        }
        ioctl(fd_, UI_SET_EVBIT, EV_KEY);
        ioctl(fd_, UI_SET_EVBIT, EV_SYN);
        // The letters, so ZeroShell takes it for a keyboard (it looks for A
        // and Z), and the keys we type. Nothing else: no power key.
        for (int k = KEY_Q; k <= KEY_P; ++k) ioctl(fd_, UI_SET_KEYBIT, k);
        for (int k = KEY_A; k <= KEY_L; ++k) ioctl(fd_, UI_SET_KEYBIT, k);
        for (int k = KEY_Z; k <= KEY_M; ++k) ioctl(fd_, UI_SET_KEYBIT, k);
        for (int k : {KEY_ESC, KEY_BACKSPACE, KEY_TAB, KEY_ENTER, KEY_SPACE, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
                      KEY_VOLUMEUP, KEY_VOLUMEDOWN})
            ioctl(fd_, UI_SET_KEYBIT, k);
        uinput_setup u{};
        u.id.bustype = BUS_VIRTUAL;
        u.id.vendor = 0x5a4f;   // "ZO"
        u.id.product = 0x0001;
        std::snprintf(u.name, sizeof u.name, "ZeroOS Grove controls");
        if (ioctl(fd_, UI_DEV_SETUP, &u) < 0 || ioctl(fd_, UI_DEV_CREATE) < 0) {
            error_ = std::string("can't make the keyboard: ") + std::strerror(errno);
            ::close(fd_);
            fd_ = -1;
            return false;
        }
        error_.clear();
        return true;
    }
    void close() {
        if (fd_ < 0) return;
        ioctl(fd_, UI_DEV_DESTROY);
        ::close(fd_);
        fd_ = -1;
    }
    bool is_open() const { return fd_ >= 0; }
    const std::string& error() const { return error_; }

    void key(uint16_t code, bool down) {
        if (fd_ < 0 || code == 0) return;
        emit(EV_KEY, code, down ? 1 : 0);
        emit(EV_SYN, SYN_REPORT, 0);
    }
    void tap(uint16_t code) {
        key(code, true);
        key(code, false);
    }

private:
    void emit(uint16_t type, uint16_t code, int value) {
        input_event e{};
        e.type = type;
        e.code = code;
        e.value = value;
        if (write(fd_, &e, sizeof e) != ssize_t(sizeof e)) {}
    }
    int fd_ = -1;
    std::string error_;
};

// ---- Unit Scroll on I2C --------------------------------------------------
// Registers from M5Stack's M5Unit-Scroll library (MIT): the wheel's count
// (int16, little-endian), the button (0 = pressed), the light (index, R, G,
// B) and the firmware version. A read is the register, then a repeated start.
class Scroll {
public:
    static constexpr uint8_t kAddr = 0x40, kEncoder = 0x10, kButton = 0x20, kLight = 0x30, kFirmware = 0xFE;

    ~Scroll() { close(); }
    void close() {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
        found_ = false;
    }
    bool found() const { return found_; }
    int firmware() const { return firmware_; }
    const std::string& error() const { return error_; }

    // Look for it. True when it answers.
    bool probe(const std::string& bus) {
        found_ = false;
        if (fd_ < 0) {
            fd_ = ::open(bus.c_str(), O_RDWR | O_CLOEXEC);
            if (fd_ < 0) {
                error_ = "can't open " + bus + ": " + std::strerror(errno);
                return false;
            }
            // Not I2C_SLAVE_FORCE: if a driver has 0x40, that isn't a Scroll.
            if (ioctl(fd_, I2C_SLAVE, kAddr) < 0) {
                error_ = errno == EBUSY ? "address 0x40 belongs to another device" : std::strerror(errno);
                ::close(fd_);
                fd_ = -1;
                return false;
            }
        }
        uint8_t fw = 0;
        int16_t count = 0;
        if (!read(kFirmware, &fw, 1) || !read(kEncoder, &count, 2)) {
            error_.clear();   // nothing there: plugged out, or no power
            return false;
        }
        firmware_ = fw;
        last_count_ = count;
        fails_ = 0;
        found_ = true;
        light_known_ = false;
        error_.clear();
        return true;
    }

    // How far the wheel turned since last time, and the button. False when
    // it has stopped answering (five reads in a row).
    bool poll(int* turned, bool* pressed) {
        int16_t count = 0;
        uint8_t b = 1;
        if (!read(kEncoder, &count, 2) || !read(kButton, &b, 1)) {
            if (++fails_ >= 5) found_ = false;
            *turned = 0;
            return found_;
        }
        fails_ = 0;
        *turned = controls::encoder_delta(last_count_, count);
        last_count_ = count;
        *pressed = b == 0;
        return true;
    }

    void light(controls::Rgb c) {
        if (!found_ || (light_known_ && c == light_)) return;
        uint8_t m[5] = {kLight, 0, c.r, c.g, c.b};
        if (write(fd_, m, sizeof m) == ssize_t(sizeof m)) {
            light_ = c;
            light_known_ = true;
        }
    }

private:
    bool read(uint8_t reg, void* out, uint16_t n) {
        i2c_msg m[2] = {{kAddr, 0, 1, &reg}, {kAddr, I2C_M_RD, n, static_cast<uint8_t*>(out)}};
        i2c_rdwr_ioctl_data d{m, 2};
        return ioctl(fd_, I2C_RDWR, &d) == 2;
    }

    int fd_ = -1;
    bool found_ = false, light_known_ = false;
    int firmware_ = -1, fails_ = 0;
    int16_t last_count_ = 0;
    controls::Rgb light_;
    std::string error_;
};

// ---- Unit Dual Button on GPIO 14 and 15 ------------------------------------
// The BCM2837's GPIO registers, through /dev/gpiomem (or /dev/mem): the
// function select (GPFSEL1), the levels (GPLEV0) and the pull-up clock
// (GPPUD, GPPUDCLK0). GPIO 14 and 15 are in GPFSEL1 bits 12-17.
class Pins {
public:
    static constexpr int kPins[2] = {14, 15};
    ~Pins() { release(); unmap(); }

    bool taken() const { return taken_; }
    const std::string& error() const { return error_; }

    // A pin's function: 0 input, 1 output, 4 ALT0 (the UART), 5 ALT1 (SMI,
    // the LED strip's). -1 without the registers.
    int fsel(int pin) {
        if (!map()) return -1;
        return int((gpio_[1] >> ((pin - 10) * 3)) & 7);
    }

    // Make both pins inputs with pull-ups, remembering their functions.
    bool take() {
        if (taken_) return true;
        if (!map()) return false;
        // Their functions before we first took them: kept while a strip
        // borrows the pins, so turning the buttons off still gives the UART back.
        if (!saved_valid_)
            for (int i = 0; i < 2; ++i) saved_[i] = uint32_t(fsel(kPins[i]));
        saved_valid_ = true;
        uint32_t v = gpio_[1];
        for (int p : kPins) v &= ~(7u << ((p - 10) * 3));
        gpio_[1] = v;
        // Pull-ups (the BCM2837 way: set GPPUD, clock it into the pins, clear).
        // They stay on afterwards: harmless on a UART, whose wires idle high.
        gpio_[37] = 2;
        usleep(10);
        gpio_[38] = (1u << 14) | (1u << 15);
        usleep(10);
        gpio_[37] = 0;
        gpio_[38] = 0;
        taken_ = true;
        return true;
    }
    // Still ours: both still inputs (a strip or a UART may take them back).
    bool still_ours() { return taken_ && fsel(14) == 0 && fsel(15) == 0; }
    // Someone else (a lit strip) has them now: touch nothing.
    void lost() { taken_ = false; }
    // Give the pins their old functions back.
    void release() {
        if (!taken_ || !gpio_) return;
        uint32_t v = gpio_[1];
        for (int i = 0; i < 2; ++i) {
            int shift = (kPins[i] - 10) * 3;
            v = (v & ~(7u << shift)) | (saved_[i] << shift);
        }
        gpio_[1] = v;
        taken_ = false;
        saved_valid_ = false;
    }
    bool level(int pin) { return (gpio_[13] >> pin) & 1; }

private:
    bool map() {
        if (gpio_) return true;
        int fd = ::open("/dev/gpiomem", O_RDWR | O_SYNC | O_CLOEXEC);
        off_t at = 0;
        if (fd < 0) {
            fd = ::open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
            at = off_t(periph_base()) + 0x200000;
        }
        if (fd < 0) {
            error_ = std::string("can't open /dev/gpiomem: ") + std::strerror(errno);
            return false;
        }
        void* p = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, at);
        ::close(fd);
        if (p == MAP_FAILED) {
            error_ = std::string("can't map the GPIO registers: ") + std::strerror(errno);
            return false;
        }
        gpio_ = static_cast<volatile uint32_t*>(p);
        return true;
    }
    void unmap() {
        if (gpio_) munmap(const_cast<uint32_t*>(gpio_), 4096);
        gpio_ = nullptr;
    }
    static uint32_t periph_base() {
        unsigned char b[12] = {};
        FILE* f = std::fopen("/proc/device-tree/soc/ranges", "rb");
        size_t n = f ? std::fread(b, 1, sizeof b, f) : 0;
        if (f) std::fclose(f);
        if (n >= 8) {
            uint32_t a = (uint32_t(b[4]) << 24) | (uint32_t(b[5]) << 16) | (uint32_t(b[6]) << 8) | b[7];
            if (a) return a;
        }
        return 0x3F000000;
    }

    volatile uint32_t* gpio_ = nullptr;
    uint32_t saved_[2] = {4, 4};
    bool taken_ = false, saved_valid_ = false;
    std::string error_;
};

// The battery's charge and whether it is charging, or -1.
int battery(bool* charging) {
    *charging = false;
    glob_t g{};
    int pct = -1;
    if (glob("/sys/class/power_supply/*", 0, nullptr, &g) == 0) {
        for (size_t i = 0; i < g.gl_pathc && pct < 0; ++i) {
            std::string d = g.gl_pathv[i], type, status;
            std::ifstream(d + "/type") >> type;
            if (type != "Battery") continue;
            std::ifstream(d + "/capacity") >> pct;
            std::ifstream(d + "/status") >> status;
            *charging = status == "Charging";
        }
    }
    globfree(&g);
    return pct;
}

// ---- The socket ------------------------------------------------------------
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
    if (group* g = getgrnam("gpio"); g && geteuid() == 0) {
        if (chown(o.socket.c_str(), 0, g->gr_gid) == 0) chmod(o.socket.c_str(), 0660);
    }
    return fd;
}

void usage() {
    std::fprintf(stderr,
                 "usage: zeroos-grove-inputd [--socket PATH] [--state PATH] [--i2c /dev/i2c-1] [--dry-run]\n"
                 "M5Stack's Unit Scroll and Unit Dual Button as keys (apps/grove/README.md).\n");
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
        else if (a == "--state") o.state = next();
        else if (a == "--i2c") o.i2c = next();
        else if (a == "--dry-run") o.dry_run = true;
        else {
            usage();
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);

    bool activated = false;
    int lfd = listen_socket(o, &activated);
    if (lfd < 0) {
        std::fprintf(stderr, "zeroos-grove-inputd: can't listen on %s: %s\n", o.socket.c_str(), std::strerror(errno));
        return 1;
    }

    controls::Settings s = load_state(o.state);
    Keyboard kb;
    Scroll scroll;
    Pins pins;
    controls::Button red, blue;
    bool scroll_down = false;           // the wheel's push, as we last typed it
    int fun_saved = -1;                 // grove_fun before the Scroll took the port, or -1
    std::string scroll_state = s.scroll ? "missing" : "off", buttons_state = "off", scroll_err, buttons_err;
    uint32_t next_probe = 0, next_power = 0, next_light = 0, next_pins = 0, none_since = now_ms(),
             alone_since = now_ms();
    std::vector<Client> clients;

    auto press = [&](uint16_t code, bool down) { kb.key(code, down); };
    auto let_go_buttons = [&]() {
        if (red.release() == controls::Button::Event::Up) press(controls::key_code(s.red), false);
        if (blue.release() == controls::Button::Event::Up) press(controls::key_code(s.blue), false);
        red.reset();
        blue.reset();
    };
    auto let_go_scroll = [&]() {
        if (scroll_down) press(controls::key_code(s.push), false);
        scroll_down = false;
    };
    auto grove_back = [&]() {   // the Zero's port back to whatever it was
        if (fun_saved >= 0 && read_led("grove_fun") != fun_saved) write_led("grove_fun", fun_saved);
        fun_saved = -1;
    };
    auto stop_scroll = [&]() {
        let_go_scroll();
        if (scroll.found()) scroll.light({});
        scroll.close();
        grove_back();
    };
    auto stop_buttons = [&]() {
        let_go_buttons();
        pins.release();
    };
    // A strip lit on the Zero's port has GPIO 14 and 15 on ALT1.
    auto strip_lit = [&]() { return pins.fsel(14) == 5 || pins.fsel(15) == 5; };

    auto status = [&]() {
        std::string l = "ok " + controls::to_line(s) + " scroll_unit=" + scroll_state + " buttons_unit=" +
                        buttons_state + " keyboard=" + (kb.is_open() ? "on" : "off");
        if (scroll.found()) l += " firmware=" + std::to_string(scroll.firmware());
        std::string e = !kb.error().empty() ? kb.error() : !scroll_err.empty() ? scroll_err : buttons_err;
        if (!e.empty()) l += " error=" + e;
        return l;
    };
    auto handle = [&](const std::string& line) -> std::string {
        std::string cmd = line.substr(0, line.find(' '));
        std::string rest = line.size() > cmd.size() ? line.substr(cmd.size() + 1) : "";
        if (cmd == "set") {
            controls::Settings n = s;
            std::string e = controls::apply_line(rest, &n);
            if (!e.empty()) return "error " + e;
            // Keys held down are let go under their old names.
            let_go_scroll();
            let_go_buttons();
            bool restart_scroll = n.scroll != s.scroll || n.scroll_port != s.scroll_port;
            bool restart_buttons = n.buttons != s.buttons;
            s = n;
            if (restart_scroll) {
                stop_scroll();
                scroll_state = s.scroll ? "missing" : "off";
                scroll_err.clear();
                next_probe = 0;
            }
            if (restart_buttons) {
                stop_buttons();
                buttons_state = "off";
                buttons_err.clear();
                next_pins = 0;
            }
            next_light = 0;
            save_state(o.state, s);
            return status();
        }
        if (cmd == "status") return status();
        if (cmd == "help") return "ok commands: set key=value..., status";
        return "error unknown command '" + cmd + "' (set, status)";
    };

    while (!g_stop) {
        uint32_t t = now_ms();
        bool hw = !o.dry_run;

        // The Scroll: powered, found, read.
        if (s.scroll && hw) {
            bool on_grove = s.scroll_port == controls::Port::Grove;
            if (on_grove && s.buttons) {
                scroll_state = "error";
                scroll_err = "the Dual Button has the Zero's Grove port";
            } else if (on_grove && strip_lit()) {
                scroll_state = "error";
                scroll_err = "the LED strip has the Zero's Grove port";
            } else {
                if (scroll_state == "error") scroll_state = "missing";
                scroll_err.clear();
                if (t >= next_power) {
                    if (on_grove) {
                        int f = read_led("grove_fun");
                        if (f >= 0 && fun_saved < 0) fun_saved = f;
                        if (f == 0) write_led("grove_fun", 1);
                        power_on("grove_5v_out");
                    } else {
                        power_on("ext_5v_out");
                    }
                    next_power = t + 2000;
                }
                if (!scroll.found() && t >= next_probe) {
                    if (scroll.probe(o.i2c)) {
                        scroll_state = "found";
                        next_light = 0;
                        std::fprintf(stderr, "zeroos-grove-inputd: Scroll found, firmware %d\n", scroll.firmware());
                    } else {
                        scroll_state = "missing";
                        scroll_err = scroll.error();
                    }
                    next_probe = t + 2000;
                }
                if (scroll.found()) {
                    int turned = 0;
                    bool down = false;
                    if (scroll.poll(&turned, &down)) {
                        for (int i = 0; i < std::abs(turned) && i < 24; ++i)
                            kb.tap(controls::wheel_key(s, turned > 0 ? 1 : -1));
                        if (down != scroll_down) {
                            scroll_down = down;
                            press(controls::key_code(s.push), down);
                        }
                        if (t >= next_light) {
                            bool charging = false;
                            int pct = battery(&charging);
                            scroll.light(s.light == controls::Light::Battery ? controls::battery_color(pct, charging)
                                                                              : controls::Rgb{});
                            next_light = t + 30000;
                        }
                    } else {
                        let_go_scroll();
                        scroll_state = "missing";
                        std::fprintf(stderr, "zeroos-grove-inputd: the Scroll stopped answering\n");
                        next_probe = t + 2000;
                    }
                }
            }
            if (scroll_state == "error" && (scroll.found() || fun_saved >= 0)) stop_scroll();
        }

        // The Dual Button: the pins taken, read, debounced.
        if (s.buttons && hw) {
            if (pins.taken() && !pins.still_ours()) {
                let_go_buttons();
                pins.lost();
                buttons_state = "busy";
                buttons_err = "something else took GPIO 14 and 15";
                next_pins = t + 2000;
            }
            if (!pins.taken() && t >= next_pins) {
                next_pins = t + 2000;
                // With the Scroll set to the Zero's port too, the buttons win
                // and the Scroll says why it waits.
                if (strip_lit()) {
                    buttons_state = "busy";
                    buttons_err = "the LED strip has GPIO 14 and 15";
                } else if (pins.take()) {
                    // The Grove port on its UART side (GPIO 14, 15), and its 5 V.
                    if (read_led("grove_fun") > 0) write_led("grove_fun", 0);
                    power_on("grove_5v_out");
                    buttons_state = "ready";
                    buttons_err.clear();
                    red.reset();
                    blue.reset();
                } else {
                    buttons_state = "error";
                    buttons_err = pins.error();
                }
            }
            if (pins.taken()) {
                auto ev = red.feed(pins.level(14), t);
                if (ev != controls::Button::Event::None) press(controls::key_code(s.red), ev == controls::Button::Event::Down);
                ev = blue.feed(pins.level(15), t);
                if (ev != controls::Button::Event::None) press(controls::key_code(s.blue), ev == controls::Button::Event::Down);
                buttons_state = red.noisy() || blue.noisy() ? "noisy" : "ready";
                if (t >= next_power) {
                    power_on("grove_5v_out");
                    next_power = t + 2000;
                }
            }
        }

        // The keyboard exists while a unit is there to type on it.
        bool want_kb = hw && (scroll.found() || pins.taken());
        if (want_kb) {
            none_since = t;
            if (!kb.is_open() && kb.open()) std::fprintf(stderr, "zeroos-grove-inputd: keyboard ready\n");
        } else if (kb.is_open() && t - none_since > 5000) {
            kb.close();
        }

        if (!s.scroll && !s.buttons && clients.empty() && activated && t - alone_since > 60000) break;

        int timeout = pins.taken() ? 5 : scroll.found() ? 20 : (s.scroll || s.buttons) && hw ? 500 : 2000;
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
            char buf[1024];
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
            if (c.in.size() > 4096) gone = true;
            if (gone) {
                close(c.fd);
                clients.erase(clients.begin() + long(i - 1));
                if (clients.empty()) alone_since = now_ms();
            }
        }
    }

    stop_scroll();
    stop_buttons();
    kb.close();
    for (auto& c : clients) close(c.fd);
    if (!activated) unlink(o.socket.c_str());
    return 0;
}
