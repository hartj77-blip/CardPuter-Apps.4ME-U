// LED strip effects for the Grove app (apps/grove/README.md).
//
// Header only, with no LVGL in it: the Grove app draws its on-screen preview
// with it, and zeroos-grove-ledd (shell/ledd/) lights the real strip with the
// same code, so the two always match. The settings travel between them as one
// text line ("effect=rainbow color=ff0000 brightness=25 speed=5 count=15"),
// which is also what scripts send to the service's socket. The timers
// (timer, on_at, off_at) travel in the same words but on their own
// (timers_line), so sending a look never restarts a countdown.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace zs::leds {

constexpr int kMaxLeds = 144;
constexpr int kMaxSpeed = 10;

enum class Effect { Off, Solid, Breathe, Rainbow, Chase, Sparkle, Wipe, Theater, Fire, Police, Gradient, Pixels };
// Every effect, in the order the app lists them.
constexpr Effect kAllEffects[] = {Effect::Solid, Effect::Breathe, Effect::Rainbow, Effect::Chase,
                                  Effect::Sparkle, Effect::Wipe,  Effect::Theater, Effect::Fire,
                                  Effect::Police,  Effect::Gradient, Effect::Pixels};

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};

struct Settings {
    Effect effect = Effect::Off;
    Rgb color{255, 80, 0};       // orange: every effect but Rainbow, Fire and Pixels uses it
    Rgb color2{0, 0, 255};       // second colour: Wipe, Police and Gradient (black: off)
    int brightness = 25;         // percent, 1..100
    int speed = 5;               // 1..10
    int count = 15;              // LEDs on the strip (M5's Grove strips have 10, 15 or 20)
    std::vector<Rgb> pixels;     // Effect::Pixels: painted LED by LED (the app or a script)
    // Timers, kept by the service. timer: seconds until the strip turns off
    // (0 none; the service reports what is left). on_at, off_at: a time of
    // day in minutes after midnight (-1 none) to turn it on (with the last
    // look it had) or off, every day.
    int timer = 0;
    int on_at = -1, off_at = -1;
};

inline const char* effect_name(Effect e) {
    switch (e) {
    case Effect::Off: return "off";
    case Effect::Solid: return "solid";
    case Effect::Breathe: return "breathe";
    case Effect::Rainbow: return "rainbow";
    case Effect::Chase: return "chase";
    case Effect::Sparkle: return "sparkle";
    case Effect::Wipe: return "wipe";
    case Effect::Theater: return "theater";
    case Effect::Fire: return "fire";
    case Effect::Police: return "police";
    case Effect::Gradient: return "gradient";
    case Effect::Pixels: return "pixels";
    }
    return "off";
}

inline bool effect_from_name(const std::string& s, Effect* out) {
    if (s == "off") {
        *out = Effect::Off;
        return true;
    }
    for (Effect e : kAllEffects) {
        if (s == effect_name(e)) {
            *out = e;
            return true;
        }
    }
    return false;
}

// Does the strip change over time (the service redraws ~50 times a second)?
inline bool animated(Effect e) {
    return e == Effect::Breathe || e == Effect::Rainbow || e == Effect::Chase || e == Effect::Sparkle ||
           e == Effect::Wipe || e == Effect::Theater || e == Effect::Fire || e == Effect::Police;
}

// "07:30" for 450 minutes after midnight.
inline std::string hhmm(int minutes) {
    char b[8];
    std::snprintf(b, sizeof b, "%02d:%02d", (minutes / 60) % 24, minutes % 60);
    return b;
}

// "7:30" or "07:30" -> 450; "off" or "none" -> -1. False if neither.
inline bool parse_hhmm(const std::string& s, int* out) {
    if (s == "off" || s == "none") {
        *out = -1;
        return true;
    }
    int h = 0, m = 0;
    char extra = 0;
    if (std::sscanf(s.c_str(), "%d:%d%c", &h, &m, &extra) != 2 || h < 0 || h > 23 || m < 0 || m > 59)
        return false;
    *out = h * 60 + m;
    return true;
}

// "90s", "15m", "15" (minutes), "2h", "0" or "off" (none) -> seconds.
inline bool parse_duration(const std::string& s, int* out) {
    if (s == "off" || s == "none") {
        *out = 0;
        return true;
    }
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (s.empty() || end == s.c_str() || v < 0) return false;
    std::string unit = end;
    long mul = unit == "s" ? 1 : unit.empty() || unit == "m" ? 60 : unit == "h" ? 3600 : 0;
    if (!mul || v > 24L * 3600 / mul) return false;   // a day at most
    *out = int(v * mul);
    return true;
}

inline std::string hex(Rgb c) {
    char b[8];
    std::snprintf(b, sizeof b, "%02x%02x%02x", c.r, c.g, c.b);
    return b;
}

// "ff8000" or "#ff8000".
inline bool parse_hex(std::string s, Rgb* out) {
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() != 6) return false;
    for (char ch : s)
        if (!std::isxdigit(static_cast<unsigned char>(ch))) return false;
    unsigned long v = std::strtoul(s.c_str(), nullptr, 16);
    *out = {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
    return true;
}

// The whole state as one line of key=value words.
inline std::string to_line(const Settings& s) {
    std::string l = std::string("effect=") + effect_name(s.effect) + " color=" + hex(s.color) +
                    " color2=" + hex(s.color2) + " brightness=" + std::to_string(s.brightness) + " speed=" + std::to_string(s.speed) +
                    " count=" + std::to_string(s.count);
    if (s.effect == Effect::Pixels && !s.pixels.empty()) {
        l += " pixels=";
        for (size_t i = 0; i < s.pixels.size(); ++i) l += (i ? "," : "") + hex(s.pixels[i]);
    }
    return l;
}

// The timers as key=value words ("timer=600s on_at=19:00 off_at=off").
inline std::string timers_line(const Settings& s) {
    return "timer=" + std::to_string(s.timer) + "s on_at=" + (s.on_at < 0 ? "off" : hhmm(s.on_at)) +
           " off_at=" + (s.off_at < 0 ? "off" : hhmm(s.off_at));
}

// Apply the key=value words in a line to s; keys left out keep their value.
// Returns "" on success, else what was wrong (and s is unchanged).
inline std::string apply_line(const std::string& line, Settings* s) {
    Settings n = *s;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
        size_t j = i;
        while (j < line.size() && !std::isspace(static_cast<unsigned char>(line[j]))) ++j;
        if (j == i) break;
        std::string word = line.substr(i, j - i);
        i = j;
        size_t eq = word.find('=');
        if (eq == std::string::npos) return "expected key=value, got '" + word + "'";
        std::string k = word.substr(0, eq), v = word.substr(eq + 1);
        auto number = [&](int lo, int hi, int* out) {
            char* end = nullptr;
            long x = std::strtol(v.c_str(), &end, 10);
            if (v.empty() || *end || x < lo || x > hi) return false;
            *out = int(x);
            return true;
        };
        if (k == "effect") {
            if (!effect_from_name(v, &n.effect)) return "unknown effect '" + v + "'";
        } else if (k == "color" || k == "colour") {
            if (!parse_hex(v, &n.color)) return "color must be 6 hex digits, like ff8000";
        } else if (k == "color2" || k == "colour2") {
            if (!parse_hex(v, &n.color2)) return "color2 must be 6 hex digits, like 0000ff";
        } else if (k == "timer") {
            if (!parse_duration(v, &n.timer)) return "timer must be like 90s, 15m or 2h (a day at most), or off";
        } else if (k == "on_at" || k == "off_at") {
            if (!parse_hhmm(v, k == "on_at" ? &n.on_at : &n.off_at)) return k + " must be a time like 19:30, or off";
        } else if (k == "brightness") {
            if (!number(1, 100, &n.brightness)) return "brightness must be 1 to 100";
        } else if (k == "speed") {
            if (!number(1, kMaxSpeed, &n.speed)) return "speed must be 1 to 10";
        } else if (k == "count") {
            if (!number(1, kMaxLeds, &n.count)) return "count must be 1 to " + std::to_string(kMaxLeds);
        } else if (k == "pixels") {
            n.pixels.clear();
            size_t p = 0;
            while (p <= v.size()) {
                size_t q = v.find(',', p);
                if (q == std::string::npos) q = v.size();
                Rgb c;
                if (!parse_hex(v.substr(p, q - p), &c)) return "pixels must be hex colours separated by commas";
                if (int(n.pixels.size()) >= kMaxLeds) return "too many pixels";
                n.pixels.push_back(c);
                p = q + 1;
            }
        } else {
            return "unknown setting '" + k + "'";
        }
    }
    *s = n;
    return "";
}

// Hue 0..255 around the colour wheel, full saturation and value.
inline Rgb wheel(int h) {
    h &= 255;
    int region = h / 43, rem = (h - region * 43) * 6;
    uint8_t up = uint8_t(std::min(255, rem)), down = uint8_t(255 - std::min(255, rem));
    switch (region) {
    case 0: return {255, up, 0};
    case 1: return {down, 255, 0};
    case 2: return {0, 255, up};
    case 3: return {0, down, 255};
    case 4: return {up, 0, 255};
    default: return {255, 0, down};
    }
}

inline Rgb scale(Rgb c, float f) {
    f = std::clamp(f, 0.0f, 1.0f);
    return {uint8_t(std::lround(c.r * f)), uint8_t(std::lround(c.g * f)), uint8_t(std::lround(c.b * f))};
}

// A small fixed hash, so Sparkle looks random but needs no state.
inline uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

// The colours at time t (milliseconds), before brightness. out gets s.count entries.
inline void render_full(const Settings& s, uint32_t t, std::vector<Rgb>* out) {
    int n = std::clamp(s.count, 1, kMaxLeds);
    out->assign(size_t(n), Rgb{});
    float sp = float(std::clamp(s.speed, 1, kMaxSpeed));
    switch (s.effect) {
    case Effect::Off: break;
    case Effect::Solid:
        for (auto& p : *out) p = s.color;
        break;
    case Effect::Breathe: {
        float period = 6000.0f / sp;   // 6 s slowest, 0.6 s fastest
        float ph = std::fmod(float(t), period) / period;
        float level = 0.08f + 0.92f * (0.5f - 0.5f * std::cos(ph * 6.2831853f));
        for (auto& p : *out) p = scale(s.color, level);
        break;
    }
    case Effect::Rainbow: {
        int shift = int(float(t) * sp * 0.03f);   // one turn in ~8.5 s at speed 1
        for (int i = 0; i < n; ++i) (*out)[size_t(i)] = wheel(i * 256 / n + shift);
        break;
    }
    case Effect::Chase: {
        float pos = std::fmod(float(t) * sp * 0.004f, float(n));   // LEDs per ms
        for (int i = 0; i < n; ++i) {
            float d = pos - float(i);
            if (d < 0) d += float(n);   // how far behind the head this LED is
            float level = d < 1.0f ? 1.0f : std::max(0.0f, 1.0f - (d - 1.0f) / 4.0f) * 0.6f;
            (*out)[size_t(i)] = scale(s.color, level);
        }
        break;
    }
    case Effect::Sparkle: {
        uint32_t period = uint32_t(3000.0f / sp);
        for (int i = 0; i < n; ++i) {
            uint32_t phase = mix(uint32_t(i) * 2654435761U) % period;
            uint32_t cycle = (t + phase) / period, at = (t + phase) % period;
            bool lit = mix(uint32_t(i) ^ (cycle * 40503U)) % 3 == 0;   // a third flash each cycle
            float level = lit ? 1.0f - float(at) / float(period) : 0.0f;
            (*out)[size_t(i)] = scale(s.color, level * level);
        }
        break;
    }
    case Effect::Wipe: {
        // The colour fills the strip LED by LED, then the second colour does.
        int k = int(float(t) * sp * 0.004f) % (2 * n);
        for (int i = 0; i < n; ++i) {
            bool first = k < n ? i <= k : i > k - n;
            (*out)[size_t(i)] = first ? s.color : s.color2;
        }
        break;
    }
    case Effect::Theater: {
        // Every third LED lit, the gaps marching along.
        int step = int(float(t) * sp * 0.0015f);
        for (int i = 0; i < n; ++i) (*out)[size_t(i)] = (i + step) % 3 == 0 ? s.color : Rgb{};
        break;
    }
    case Effect::Fire: {
        // Each LED flickers on its own between dark red and yellow: random
        // heat (from mix, so no state) blended smoothly between steps.
        float steps = float(t) * sp * 0.004f;
        uint32_t k = uint32_t(steps);
        float f = steps - float(k);
        f = f * f * (3 - 2 * f);
        for (int i = 0; i < n; ++i) {
            auto heat = [&](uint32_t at) { return float(mix(uint32_t(i) * 7919U + at * 104729U) % 1000) / 999.0f; };
            float h = heat(k) * (1 - f) + heat(k + 1) * f;
            float r = 0.35f + 0.65f * h, g = h * h * 0.75f, b = h > 0.92f ? (h - 0.92f) * 2.0f : 0.0f;
            (*out)[size_t(i)] = {uint8_t(std::lround(255 * std::min(1.0f, r))), uint8_t(std::lround(255 * g)),
                                 uint8_t(std::lround(255 * b))};
        }
        break;
    }
    case Effect::Police: {
        // Two quick flashes on the first half in the colour, then two on the
        // second half in the second colour.
        float period = 4000.0f / sp;
        float ph = std::fmod(float(t), period) / period;
        int slot = int(ph * 8.0f);
        bool on = std::fmod(ph * 8.0f, 1.0f) < 0.5f && (slot % 4) < 2;
        bool first = slot < 4;
        int half = (n + 1) / 2;
        for (int i = 0; i < n; ++i) {
            bool mine = first ? i < half : i >= half;
            (*out)[size_t(i)] = on && mine ? (first ? s.color : s.color2) : Rgb{};
        }
        if (n == 1 && on) (*out)[0] = first ? s.color : s.color2;
        break;
    }
    case Effect::Gradient:
        // From the colour at the first LED to the second colour at the last.
        for (int i = 0; i < n; ++i) {
            float f = n > 1 ? float(i) / float(n - 1) : 0.0f;
            auto lerp = [f](uint8_t a, uint8_t b) { return uint8_t(std::lround(float(a) + (float(b) - float(a)) * f)); };
            (*out)[size_t(i)] = {lerp(s.color.r, s.color2.r), lerp(s.color.g, s.color2.g), lerp(s.color.b, s.color2.b)};
        }
        break;
    case Effect::Pixels:
        for (int i = 0; i < n && i < int(s.pixels.size()); ++i) (*out)[size_t(i)] = s.pixels[size_t(i)];
        break;
    }
}

// What the strip shows: render_full at the brightness, then held under a
// current budget (max_ma for the whole strip, about 20 mA per colour channel
// at full) so a long white strip can't overload the expansion port's 5 V.
inline void render(const Settings& s, uint32_t t, std::vector<Rgb>* out, int max_ma = 0) {
    render_full(s, t, out);
    float f = float(std::clamp(s.brightness, 1, 100)) / 100.0f;
    float sum = 0;
    for (auto& p : *out) {
        p = scale(p, f);
        sum += float(p.r) + float(p.g) + float(p.b);
    }
    float ma = sum / 255.0f * 20.0f;
    if (max_ma > 0 && ma > float(max_ma)) {
        float g = float(max_ma) / ma;
        for (auto& p : *out) p = scale(p, g);
    }
}

}  // namespace zs::leds
