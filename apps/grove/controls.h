// Grove controls (apps/grove/README.md): M5Stack's Unit Scroll (a wheel you
// turn and push, with a light) and Unit Dual Button (a red and a blue button)
// as keys for ZeroShell.
//
// Header only, with no LVGL in it: zeroos-grove-inputd (inputd/) reads the
// units and types the keys, the Grove app shows and changes the settings, and
// tests/controls_test.cpp checks the parts that need no hardware. The settings
// travel as one text line, which is also what scripts send to the service's
// socket and what it keeps in /var/lib/zeroos-grove-inputd/state:
//   scroll=off scroll_port=cap wheel=updown flip=off push=enter light=battery
//   buttons=off red=esc blue=space
#pragma once

#include <cstdint>
#include <string>

namespace zs::controls {

// Linux key codes (linux/input-event-codes.h), so this header needs no
// kernel headers.
constexpr uint16_t kEsc = 1, kBackspace = 14, kTab = 15, kEnter = 28, kSpace = 57, kUp = 103, kLeft = 105,
                   kRight = 106, kDown = 108, kVolumeDown = 114, kVolumeUp = 115;

// What the wheel types: Up/Down (turning clockwise is Down, as a list
// scrolls), Left/Right (clockwise is Right), or the volume (clockwise is up).
enum class Wheel { UpDown, LeftRight, Volume };
// What a button (or the wheel's push) types.
enum class Key { Enter, Esc, Space, Tab, Backspace, None };
// Where the Scroll is plugged in: the Cap LoRa-1262's Grove port, or the
// Zero's own (which then has to be switched to I2C).
enum class Port { Cap, Grove };
// The Scroll's light: the battery's charge as a colour, or dark.
enum class Light { Battery, Off };

struct Settings {
    bool scroll = false;   // off until asked: it keeps the cap (or the Grove port) powered
    Port scroll_port = Port::Cap;
    Wheel wheel = Wheel::UpDown;
    bool flip = false;   // the other way round
    Key push = Key::Enter;
    Light light = Light::Battery;
    bool buttons = false;   // off until asked: its pins are the Grove UART's (and a strip's)
    Key red = Key::Esc;
    Key blue = Key::Space;
};

inline const char* wheel_name(Wheel w) {
    switch (w) {
    case Wheel::LeftRight: return "leftright";
    case Wheel::Volume: return "volume";
    case Wheel::UpDown: break;
    }
    return "updown";
}
inline const char* key_name(Key k) {
    switch (k) {
    case Key::Esc: return "esc";
    case Key::Space: return "space";
    case Key::Tab: return "tab";
    case Key::Backspace: return "backspace";
    case Key::None: return "none";
    case Key::Enter: break;
    }
    return "enter";
}
inline const char* port_name(Port p) { return p == Port::Grove ? "grove" : "cap"; }
inline const char* light_name(Light l) { return l == Light::Off ? "off" : "battery"; }

// Every key choice, in the order the app lists them.
constexpr Key kAllKeys[] = {Key::Enter, Key::Esc, Key::Space, Key::Tab, Key::Backspace, Key::None};
constexpr Wheel kAllWheels[] = {Wheel::UpDown, Wheel::LeftRight, Wheel::Volume};

inline uint16_t key_code(Key k) {
    switch (k) {
    case Key::Enter: return kEnter;
    case Key::Esc: return kEsc;
    case Key::Space: return kSpace;
    case Key::Tab: return kTab;
    case Key::Backspace: return kBackspace;
    case Key::None: break;
    }
    return 0;
}

// The key one notch of the wheel types; dir is +1 for clockwise.
inline uint16_t wheel_key(const Settings& s, int dir) {
    bool cw = (dir > 0) != s.flip;
    switch (s.wheel) {
    case Wheel::LeftRight: return cw ? kRight : kLeft;
    case Wheel::Volume: return cw ? kVolumeUp : kVolumeDown;
    case Wheel::UpDown: break;
    }
    return cw ? kDown : kUp;
}

inline std::string to_line(const Settings& s) {
    std::string l = std::string("scroll=") + (s.scroll ? "on" : "off") + " scroll_port=" + port_name(s.scroll_port) +
                    " wheel=" + wheel_name(s.wheel) + " flip=" + (s.flip ? "on" : "off") + " push=" + key_name(s.push) +
                    " light=" + light_name(s.light) + " buttons=" + (s.buttons ? "on" : "off") +
                    " red=" + key_name(s.red) + " blue=" + key_name(s.blue);
    return l;
}

inline bool parse_key(const std::string& v, Key* k) {
    for (Key c : kAllKeys)
        if (v == key_name(c)) {
            *k = c;
            return true;
        }
    return false;
}
inline bool parse_onoff(const std::string& v, bool* b) {
    if (v == "on" || v == "1" || v == "yes") *b = true;
    else if (v == "off" || v == "0" || v == "no") *b = false;
    else return false;
    return true;
}

// key=value words (any of them, in any order) onto s. "" when all is well,
// else what was wrong; s is left alone then.
inline std::string apply_line(const std::string& line, Settings* s) {
    Settings n = *s;
    size_t p = 0;
    while (p < line.size()) {
        while (p < line.size() && line[p] == ' ') ++p;
        size_t q = line.find(' ', p);
        if (q == std::string::npos) q = line.size();
        std::string w = line.substr(p, q - p);
        p = q;
        if (w.empty()) continue;
        size_t eq = w.find('=');
        if (eq == std::string::npos) return "'" + w + "' is not key=value";
        std::string k = w.substr(0, eq), v = w.substr(eq + 1);
        if (k == "scroll" || k == "buttons" || k == "flip") {
            if (!parse_onoff(v, k == "scroll" ? &n.scroll : k == "buttons" ? &n.buttons : &n.flip))
                return k + " must be on or off";
        } else if (k == "scroll_port") {
            if (v == "cap") n.scroll_port = Port::Cap;
            else if (v == "grove") n.scroll_port = Port::Grove;
            else return "scroll_port must be cap or grove";
        } else if (k == "wheel") {
            bool ok = false;
            for (Wheel c : kAllWheels)
                if (v == wheel_name(c)) {
                    n.wheel = c;
                    ok = true;
                }
            if (!ok) return "wheel must be updown, leftright or volume";
        } else if (k == "push" || k == "red" || k == "blue") {
            if (!parse_key(v, k == "push" ? &n.push : k == "red" ? &n.red : &n.blue))
                return k + " must be enter, esc, space, tab, backspace or none";
        } else if (k == "light") {
            if (v == "battery") n.light = Light::Battery;
            else if (v == "off") n.light = Light::Off;
            else return "light must be battery or off";
        } else {
            return "unknown setting '" + k + "'";
        }
    }
    *s = n;
    return "";
}

// The wheel's count is a 16-bit number that wraps: how far it moved.
inline int encoder_delta(int16_t before, int16_t now) { return int16_t(uint16_t(now) - uint16_t(before)); }

// The battery's charge as the Scroll's light: green, then yellow below 50 %,
// orange below 25 %, red below 10 %; blue while charging. Dim, as a light
// you look at from a foot away.
struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};
inline Rgb battery_color(int percent, bool charging) {
    if (charging) return {0, 0, 40};
    if (percent < 0) return {};
    if (percent < 10) return {40, 0, 0};
    if (percent < 25) return {40, 12, 0};
    if (percent < 50) return {32, 24, 0};
    return {0, 40, 0};
}

// One button on a GPIO pin, read every few milliseconds. The Dual Button's
// level when idle isn't written down anywhere we found, so the pin's level
// over its first 100 ms is taken as idle, and pressed is the other one.
// Debounced: a new level counts once it has held for 20 ms. A pin that keeps
// changing (more than 40 times a second: something else talks on that wire,
// such as the Cap LoRa-1262's GPS) is ignored as noisy until it has been
// quiet for two seconds.
class Button {
public:
    enum class Event { None, Down, Up };

    void reset() { *this = Button{}; }
    bool learned() const { return idle_ >= 0; }
    bool pressed() const { return pressed_; }
    bool noisy() const { return noisy_; }

    // The pin's level now, at time t in milliseconds.
    Event feed(bool level, uint32_t t) {
        int l = level ? 1 : 0;
        if (raw_ < 0) {
            raw_ = l;
            raw_since_ = t;
            window_ = t;
        }
        if (l != raw_) {
            raw_ = l;
            raw_since_ = t;
            ++changes_;
        }
        if (t - window_ >= 1000) {
            if (changes_ > 40) noisy_ = true;
            changes_ = 0;
            window_ = t;
        }
        if (noisy_) {
            if (t - raw_since_ < 2000) return release();
            noisy_ = false;
            idle_ = -1;   // learn the idle level again
        }
        if (idle_ < 0) {
            if (t - raw_since_ >= 100) idle_ = raw_;
            return Event::None;
        }
        if (t - raw_since_ < 20) return Event::None;
        bool down = raw_ != idle_;
        if (down == pressed_) return Event::None;
        pressed_ = down;
        return down ? Event::Down : Event::Up;
    }

    // Let go (the pins were taken, or it went noisy): Up if it was down.
    Event release() {
        if (!pressed_) return Event::None;
        pressed_ = false;
        return Event::Up;
    }

private:
    int idle_ = -1, raw_ = -1;
    bool pressed_ = false, noisy_ = false;
    uint32_t raw_since_ = 0, window_ = 0;
    int changes_ = 0;
};

}  // namespace zs::controls
