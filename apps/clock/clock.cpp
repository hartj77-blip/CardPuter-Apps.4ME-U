// Clock: a dial with the time and date, a stopwatch with laps, and a timer,
// on three tabs (Left / Right). Time comes from the RX8130CE RTC, so it is
// right even with no network.
//
// The look is a museum-style watch: a black dial with no numerals, one gold
// dot at 12, slim silver hands and a fine gold seconds hand; spaced capitals
// for labels, one gold hairline. Gold is the only colour, and the app's own.
//
// The stopwatch and the timer live outside the screen (Watch, Countdown), so
// they keep going when you leave the app. A finished timer rings from an LVGL
// timer of its own: a message and beeps (hal().beep(), which plays through
// sox) even while another app is open. App modules are never unloaded while
// ZeroShell runs, so that timer can't outlive its code.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <string>
#include <vector>

#include "apps/common.h"
#include "apps/kit/look.h"
#include "ui/prefs.h"

namespace zs {
namespace {
using namespace theme;

constexpr uint32_t kGold = 0xc8a45a;
constexpr uint32_t kSilver = 0xd9d9d9;
constexpr uint32_t kTrack = 0x1f1f1f;
constexpr uint32_t kTickDim = 0x2c2c2c;
constexpr uint32_t kTickMajor = 0x5a5a5a;

constexpr int kRing = 110;   // dial and rings: diameter
constexpr int kCol = 140;    // the right-hand column

enum Tab { kClock, kStopwatch, kTimer };

// ---- Stopwatch -----------------------------------------------------------

struct Watch {
    bool running = false;
    uint32_t start = 0;            // lv tick when it last started
    uint32_t base = 0;             // ms counted before that
    std::vector<uint32_t> laps;    // the total at each lap, oldest first

    uint32_t now() const { return base + (running ? lv_tick_elaps(start) : 0); }
    void start_stop() {
        if (running) base += lv_tick_elaps(start);
        else start = lv_tick_get();
        running = !running;
    }
    void lap() {
        if (running && laps.size() < 999) laps.push_back(now());
    }
    void reset() { *this = Watch{}; }
    uint32_t split(size_t i) const { return laps[i] - (i ? laps[i - 1] : 0); }
};
Watch g_watch;

// ---- Timer ---------------------------------------------------------------

struct Countdown {
    enum Phase { kIdle, kRunning, kPaused, kRinging } phase = kIdle;
    std::string digits;            // typed, up to hhmmss, filling from the right
    uint32_t total = 0;            // ms, what it was set to (+ added minutes)
    uint32_t left_at_start = 0;    // ms left when it last started or resumed
    uint32_t start = 0;            // lv tick then
    uint32_t paused_left = 0;
    time_t rang_at = 0;
    int pips = 0;                  // ringing: 250 ms steps so far
    bool silent = false;           // done beeping (it still says so on screen)
    lv_timer_t* bell = nullptr;

    uint32_t left() const {
        if (phase == kPaused) return paused_left;
        if (phase != kRunning) return 0;
        uint32_t gone = lv_tick_elaps(start);
        return gone >= left_at_start ? 0 : left_at_start - gone;
    }
};
Countdown g_timer;
class ClockApp;
ClockApp* g_open = nullptr;   // the Clock screen, while it is open
Tab g_tab = kClock;           // the tab it was left on

uint32_t last_timer_ms() { return uint32_t(std::max(1, prefs::get_int("clock.timer_s", 300))) * 1000; }

// The typed digits as seconds: "500" is 5 minutes, "90" is 90 seconds.
uint32_t digits_seconds(const std::string& d) {
    std::string p = std::string(6 - d.size(), '0') + d;
    return std::stoi(p.substr(0, 2)) * 3600 + std::stoi(p.substr(2, 2)) * 60 + std::stoi(p.substr(4, 2));
}

std::string duration(uint32_t s) {   // 5:00, 1:05:00
    if (s >= 3600) return fmt("%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60);
    return fmt("%u:%02u", s / 60, s % 60);
}

std::string clock_time(time_t t, bool with_ampm) {
    tm lt{};
    localtime_r(&t, &lt);
    char buf[16];
    if (prefs::get_int("clock.24h", 1)) strftime(buf, sizeof buf, "%H:%M", &lt);
    else strftime(buf, sizeof buf, with_ampm ? "%-I:%M %p" : "%-I:%M", &lt);
    return buf;
}

void bell_tick(lv_timer_t*);

void bell_stop() {
    if (g_timer.bell) lv_timer_delete(g_timer.bell);
    g_timer.bell = nullptr;
}

void bell_start() {
    if (!g_timer.bell) g_timer.bell = lv_timer_create(bell_tick, 250, nullptr);
}

void timer_start(uint32_t ms) {
    g_timer.total = g_timer.left_at_start = ms;
    g_timer.start = lv_tick_get();
    g_timer.phase = Countdown::kRunning;
    g_timer.digits.clear();
    prefs::set_int("clock.timer_s", int(ms / 1000));
    bell_start();
}

void timer_reset() {
    bell_stop();
    g_timer.phase = Countdown::kIdle;
    g_timer.digits.clear();
}

void show_timer_tab();   // ClockApp, below

// Every 250 ms while the timer runs or rings: notices the end, then beeps
// two pips a second, for a minute with Clock open or 10 s in another app.
void bell_tick(lv_timer_t*) {
    Countdown& t = g_timer;
    if (t.phase == Countdown::kRunning && t.left() == 0) {
        t.phase = Countdown::kRinging;
        t.rang_at = ::time(nullptr);
        t.pips = 0;
        t.silent = false;
        if (g_open) show_timer_tab();
        else shell_toast("Timer " + duration(t.total / 1000) + " is up · open Clock to stop");
    }
    if (t.phase != Countdown::kRinging) {
        if (t.phase != Countdown::kRunning) bell_stop();
        return;
    }
    if (t.silent) return;
    int limit = g_open ? 60 * 4 : 10 * 4;
    if (t.pips >= limit) {
        t.silent = true;
        return;
    }
    if (t.pips % 4 < 2) hal().beep(1760, 90);
    ++t.pips;
}

// ---- Drawing helpers -------------------------------------------------------

lv_obj_t* text(lv_obj_t* parent, const lv_font_t* font, uint32_t color, int spacing = 0) {
    lv_obj_t* l = label(parent, "", font, color);
    if (spacing) lv_obj_set_style_text_letter_space(l, spacing, 0);
    return l;
}

// Spaced capitals: tab names and small headings.
lv_obj_t* caps(lv_obj_t* parent, uint32_t color = kMuted, int spacing = 2) {
    return text(parent, &zs_font_12, color, spacing);
}

lv_obj_t* circle(lv_obj_t* parent, int d, int cx, int cy) {
    lv_obj_t* o = lv_obj_create(parent);
    style_plain(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(o, d, d);
    lv_obj_set_pos(o, cx - d / 2, cy - d / 2);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

void gradient(lv_obj_t* o, uint32_t top, uint32_t bottom, lv_grad_dir_t dir = LV_GRAD_DIR_VER) {
    lv_obj_set_style_bg_color(o, look::col(top), 0);
    lv_obj_set_style_bg_grad_color(o, look::col(bottom), 0);
    lv_obj_set_style_bg_grad_dir(o, dir, 0);
}

// The short gold line under the big type.
lv_obj_t* hairline(lv_obj_t* parent, int x, int y) {
    lv_obj_t* o = lv_obj_create(parent);
    style_plain(o);
    lv_obj_set_size(o, 36, 1);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    gradient(o, kGold, kBg, LV_GRAD_DIR_HOR);
    return o;
}

// Minute marks round a ring, inside it: 60 fine ones, every fifth longer.
lv_obj_t* minute_marks(lv_obj_t* parent, int d, uint32_t minor, uint32_t major, int minor_len, int major_len) {
    lv_obj_t* s = lv_scale_create(parent);
    lv_obj_set_size(s, d, d);
    lv_obj_center(s);
    lv_scale_set_mode(s, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(s, 0, 60);
    lv_scale_set_total_tick_count(s, 61);
    lv_scale_set_major_tick_every(s, 5);
    lv_scale_set_label_show(s, false);
    lv_scale_set_angle_range(s, 360);
    lv_scale_set_rotation(s, 270);
    lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s, 0, 0);
    lv_obj_set_style_pad_all(s, 0, 0);
    lv_obj_set_style_arc_width(s, 0, LV_PART_MAIN);
    lv_obj_set_style_line_width(s, minor_len ? 1 : 0, LV_PART_ITEMS);
    lv_obj_set_style_line_color(s, look::col(minor), LV_PART_ITEMS);
    lv_obj_set_style_length(s, minor_len, LV_PART_ITEMS);
    lv_obj_set_style_line_width(s, 1, LV_PART_INDICATOR);
    lv_obj_set_style_line_color(s, look::col(major), LV_PART_INDICATOR);
    lv_obj_set_style_length(s, major_len, LV_PART_INDICATOR);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_CLICKABLE);
    return s;
}

// A ring for the stopwatch and the timer: a dark track, a silver arc from
// 12 o'clock (0..1000), a gold bead on its tip, minute marks inside.
struct Ring {
    lv_obj_t* arc = nullptr;
    lv_obj_t* centre = nullptr;   // a flex row in the middle, for the time
    lv_obj_t* sub = nullptr;      // a line of capitals under it

    void build(lv_obj_t* parent, int x, int y) {
        lv_obj_t* box = lv_obj_create(parent);
        style_plain(box);
        lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(box, kRing, kRing);
        lv_obj_set_pos(box, x, y);
        minute_marks(box, kRing - 14, kTickDim, kTickMajor, 3, 6);
        arc = lv_arc_create(box);
        lv_obj_set_size(arc, kRing - 4, kRing - 4);
        lv_obj_center(arc);
        lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
        lv_arc_set_rotation(arc, 270);
        lv_arc_set_bg_angles(arc, 0, 360);
        lv_arc_set_range(arc, 0, 1000);
        lv_arc_set_value(arc, 0);
        lv_obj_set_style_arc_width(arc, 3, LV_PART_MAIN);
        lv_obj_set_style_arc_color(arc, look::col(kTrack), LV_PART_MAIN);
        lv_obj_set_style_arc_width(arc, 3, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(arc, look::col(kSilver), LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(arc, look::col(kGold), LV_PART_KNOB);
        lv_obj_set_style_pad_all(arc, 2, LV_PART_KNOB);
        lv_obj_set_style_shadow_width(arc, 0, LV_PART_KNOB);
        lv_obj_set_style_border_width(arc, 0, LV_PART_KNOB);
        lv_obj_set_style_outline_width(arc, 0, LV_PART_KNOB);

        centre = lv_obj_create(box);
        style_plain(centre);
        lv_obj_set_size(centre, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(centre, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(centre, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        lv_obj_align(centre, LV_ALIGN_CENTER, 0, -2);
        sub = caps(box, kDisabled, 3);
        lv_obj_align(sub, LV_ALIGN_CENTER, 0, 18);
    }

    // frac 0..1; bead: show the gold bead on the tip.
    void set(float frac, uint32_t colour, bool bead) {
        lv_arc_set_value(arc, int(std::lround(std::clamp(frac, 0.f, 1.f) * 1000)));
        lv_obj_set_style_arc_color(arc, look::col(colour), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(arc, bead && frac > 0 ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_KNOB);
    }
};

// A big figure with a smaller one after it on the same baseline ("21:44" "07").
struct Figure {
    lv_obj_t* row = nullptr;
    lv_obj_t* main = nullptr;
    lv_obj_t* small = nullptr;

    void build(lv_obj_t* parent, const lv_font_t* big, const lv_font_t* little, int gap) {
        row = lv_obj_create(parent);
        style_plain(row);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        lv_obj_set_style_pad_column(row, gap, 0);
        main = text(row, big, kText, 1);
        small = text(row, little, kMuted, 1);
        // Line up the baselines: bottom-aligned, the smaller font sits lower.
        lv_obj_set_style_translate_y(small, -(big->base_line - little->base_line), 0);
    }
    void set(const std::string& a, const std::string& b, uint32_t colour = kText) {
        lv_label_set_text(main, a.c_str());
        lv_obj_set_style_text_color(main, look::col(colour), 0);
        lv_label_set_text(small, b.c_str());
        if (b.empty()) lv_obj_add_flag(small, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(small, LV_OBJ_FLAG_HIDDEN);
    }
};

// ---- The screen --------------------------------------------------------------

class ClockApp : public App {
public:
    ~ClockApp() override {
        if (g_open == this) g_open = nullptr;
    }

    void build(lv_obj_t* root) override {
        g_open = this;
        std::string arg = shell_app_arg();
        if (arg == "stopwatch") g_tab = kStopwatch;
        else if (arg == "timer" || g_timer.phase == Countdown::kRinging) g_tab = kTimer;

        static const char* names[] = {"CLOCK", "STOPWATCH", "TIMER"};
        int x = 10;
        for (int i = 0; i < 3; ++i) {
            tab_[i] = caps(root, kDisabled, 2);
            lv_label_set_text(tab_[i], names[i]);
            lv_obj_set_pos(tab_[i], x, 2);
            lv_obj_update_layout(tab_[i]);
            tab_w_[i] = lv_obj_get_width(tab_[i]);
            // Room for the running mark after the name.
            x += tab_w_[i] + (i == 0 ? 16 : 34);
        }
        lv_obj_t* hint = label(root, LV_SYMBOL_LEFT " " LV_SYMBOL_RIGHT, &zs_font_12, kBorder);
        lv_obj_align(hint, LV_ALIGN_TOP_RIGHT, -10, 2);
        underline_ = lv_obj_create(root);
        style_plain(underline_);
        lv_obj_set_style_bg_opa(underline_, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(underline_, look::col(kGold), 0);
        lv_obj_set_height(underline_, 1);

        for (int i = 0; i < 3; ++i) {
            page_[i] = lv_obj_create(root);
            style_plain(page_[i]);
            lv_obj_remove_flag(page_[i], LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_size(page_[i], kScreenW, kBodyH - 20);
            lv_obj_set_pos(page_[i], 0, 20);
        }
        build_clock(page_[kClock]);
        build_stopwatch(page_[kStopwatch]);
        build_timer(page_[kTimer]);
        show(g_tab);
    }

    void tick() override {
        if (g_timer.phase == Countdown::kRinging && g_tab != kTimer) show(kTimer);
        draw_tabs();
        switch (g_tab) {
            case kClock: draw_clock(); break;
            case kStopwatch: draw_stopwatch(); break;
            case kTimer: draw_timer(); break;
        }
        set_actions();
    }

    bool on_key(uint32_t key) override {
        if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) {
            show(Tab((g_tab + (key == LV_KEY_RIGHT ? 1 : 2)) % 3));
            return true;
        }
        bool done = false;
        switch (g_tab) {
            case kClock: done = clock_key(key); break;
            case kStopwatch: done = stopwatch_key(key); break;
            case kTimer: done = timer_key(key); break;
        }
        if (done) tick();
        return done;
    }

    bool on_back() override {
        if (g_timer.phase != Countdown::kRinging) return false;
        timer_reset();
        tick();
        return true;
    }

    void show(Tab t) {
        g_tab = t;
        lap_scroll_ = 0;
        for (int i = 0; i < 3; ++i) {
            if (i == t) lv_obj_remove_flag(page_[i], LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(page_[i], LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_set_width(underline_, tab_w_[t] - 2);
        lv_obj_set_pos(underline_, lv_obj_get_x(tab_[t]), 17);
        actions_key_.clear();
        tick();
    }

private:
    // ---- Tabs and keys ----

    void draw_tabs() {
        static const char* names[] = {"CLOCK", "STOPWATCH", "TIMER"};
        bool live[] = {false, g_watch.running, g_timer.phase == Countdown::kRunning};
        for (int i = 0; i < 3; ++i) {
            std::string s = names[i];
            if (live[i]) s += " " LV_SYMBOL_PLAY;
            if (s != lv_label_get_text(tab_[i])) lv_label_set_text(tab_[i], s.c_str());
            uint32_t c = i == g_tab ? kText : live[i] ? kMuted : kDisabled;
            lv_obj_set_style_text_color(tab_[i], look::col(c), 0);
        }
    }

    // The soft-key bar and menu for what is on screen; set only when it changes.
    void set_actions() {
        std::vector<Action> a;
        std::string key;
        Action tabs{"Tabs", 0, LV_SYMBOL_LEFT LV_SYMBOL_RIGHT, nullptr};
        if (g_tab == kClock) {
            bool h24 = prefs::get_int("clock.24h", 1);
            a = {{h24 ? "12-hour" : "24-hour", 'h', "H", [this] { toggle_24h(); }}, tabs};
            key = h24 ? "c24" : "c12";
        } else if (g_tab == kStopwatch) {
            bool r = g_watch.running;
            a = {{r ? "Stop" : "Start", 's', "Space", [this] { g_watch.start_stop(); tick(); }},
                 {"Lap", 'l', "L", [this] { g_watch.lap(); tick(); }, r},
                 {"Reset", 'r', "R", [this] { g_watch.reset(); tick(); }, g_watch.now() > 0},
                 tabs};
            key = fmt("s%d%d", r, g_watch.now() > 0);
        } else {
            auto start = [this] { timer_space(); tick(); };
            auto reset = [this] { timer_reset(); tick(); };
            auto more = [this] { add_minute(); tick(); };
            switch (g_timer.phase) {
                case Countdown::kIdle:
                    a = {{"Start", 's', "Space", start}, {"Time", 0, "0-9", nullptr},
                         {"Delete", 0, "Bksp", nullptr}, tabs};
                    break;
                case Countdown::kRunning:
                case Countdown::kPaused:
                    a = {{g_timer.phase == Countdown::kRunning ? "Pause" : "Resume", 's', "Space", start},
                         {"Reset", 'r', "R", reset}, {"1 min", 'm', "+", more}, tabs};
                    break;
                case Countdown::kRinging:
                    a = {{"Stop", 's', "Space", reset},
                         {"Again", 'a', "Enter", [this] { timer_start(g_timer.total); tick(); }}, tabs};
                    break;
            }
            key = fmt("t%d", int(g_timer.phase));
        }
        if (key == actions_key_) return;
        actions_key_ = key;
        shell_set_actions(std::move(a));
    }

    bool clock_key(uint32_t key) {
        if (key != 'h' && key != 'H') return false;
        toggle_24h();
        return true;
    }

    void toggle_24h() {
        prefs::set_int("clock.24h", prefs::get_int("clock.24h", 1) ? 0 : 1);
        actions_key_.clear();
        tick();
    }

    bool stopwatch_key(uint32_t key) {
        switch (key) {
            case ' ':
            case LV_KEY_ENTER: g_watch.start_stop(); return true;
            case 'l': case 'L': g_watch.lap(); lap_scroll_ = 0; return true;
            case 'r': case 'R': g_watch.reset(); lap_scroll_ = 0; return true;
            case LV_KEY_DOWN: ++lap_scroll_; return true;
            case LV_KEY_UP: lap_scroll_ = std::max(0, lap_scroll_ - 1); return true;
        }
        return false;
    }

    bool timer_key(uint32_t key) {
        Countdown& t = g_timer;
        if (t.phase == Countdown::kRinging) {
            if (key == LV_KEY_ENTER) timer_start(t.total);
            else if (key == ' ' || key == 'r' || key == 'R') timer_reset();
            else return false;
            return true;
        }
        if (t.phase == Countdown::kIdle) {
            if (key >= '0' && key <= '9') {
                if (t.digits.size() < 6 && !(t.digits.empty() && key == '0')) t.digits += char(key);
                return true;
            }
            if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL) {
                if (!t.digits.empty()) t.digits.pop_back();
                return true;
            }
            if (key == 'r' || key == 'R') {
                t.digits.clear();
                return true;
            }
        } else {
            if (key == '+' || key == '=') {
                add_minute();
                return true;
            }
            if (key == 'r' || key == 'R') {
                timer_reset();
                return true;
            }
        }
        if (key == ' ' || key == LV_KEY_ENTER) {
            timer_space();
            return true;
        }
        return false;
    }

    // Space on the timer: start what was typed (or the last time), pause, resume.
    void timer_space() {
        Countdown& t = g_timer;
        switch (t.phase) {
            case Countdown::kIdle: {
                uint32_t s = t.digits.empty() ? last_timer_ms() / 1000 : digits_seconds(t.digits);
                if (s == 0) return;
                timer_start(s * 1000);
                break;
            }
            case Countdown::kRunning:
                t.paused_left = t.left();
                t.phase = Countdown::kPaused;
                break;
            case Countdown::kPaused:
                t.left_at_start = t.paused_left;
                t.start = lv_tick_get();
                t.phase = Countdown::kRunning;
                bell_start();
                break;
            case Countdown::kRinging: timer_reset(); break;
        }
    }

    void add_minute() {
        Countdown& t = g_timer;
        if (t.phase == Countdown::kRunning) t.left_at_start += 60000;
        else if (t.phase == Countdown::kPaused) t.paused_left += 60000;
        else return;
        t.total += 60000;
    }

    // ---- Clock ----

    void build_clock(lv_obj_t* p) {
        lv_obj_t* dial = lv_obj_create(p);
        style_plain(dial);
        lv_obj_remove_flag(dial, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(dial, kRing, kRing);
        lv_obj_set_pos(dial, 10, 3);
        const int c = kRing / 2;
        gradient(circle(dial, kRing, c, c), 0xd0d0d0, 0x4a4a4a);   // the bezel
        gradient(circle(dial, kRing - 5, c, c), 0x161616, 0x050505);   // the face
        minute_marks(dial, kRing - 14, kBg, 0x4a4a4a, 0, 4);
        lv_obj_t* dot = circle(dial, 9, c, 15);   // the gold dot at 12
        gradient(dot, 0xe6c98a, kGold);
        hour_ = hand(dial, 4, kSilver);
        minute_ = hand(dial, 3, kSilver);
        second_ = hand(dial, 1, kGold);
        lv_obj_set_style_bg_color(circle(dial, 7, c, c), look::col(kGold), 0);
        lv_obj_set_style_bg_color(circle(dial, 3, c, c), look::col(kBg), 0);

        day_ = caps(p, kMuted, 3);
        lv_obj_set_pos(day_, kCol, 8);
        time_.build(p, &zs_font_28, &zs_font_14, 5);
        lv_obj_set_pos(time_.row, kCol - 1, 24);
        hairline(p, kCol, 62);
        date_ = text(p, &zs_font_14, kText);
        lv_obj_set_pos(date_, kCol, 70);
        zone_ = caps(p, kDisabled, 2);
        lv_obj_set_pos(zone_, kCol, 94);
    }

    lv_obj_t* hand(lv_obj_t* dial, int width, uint32_t colour) {
        lv_obj_t* l = lv_line_create(dial);
        lv_obj_set_pos(l, 0, 0);
        lv_obj_set_style_line_width(l, width, 0);
        lv_obj_set_style_line_color(l, look::col(colour), 0);
        lv_obj_set_style_line_rounded(l, true, 0);
        return l;
    }

    // Points a hand at `deg` (0 = 12 o'clock, clockwise): from `tail` behind
    // the centre to `len` in front. The points live in pts (LVGL keeps the pointer).
    static void aim(lv_obj_t* line, lv_point_precise_t* pts, float deg, float len, float tail) {
        const float c = kRing / 2.f, a = deg * float(M_PI) / 180.f;
        float sx = std::sin(a), cy = std::cos(a);
        auto at = [](float v) { return lv_value_precise_t(std::lround(v)); };
        pts[0] = {at(c - sx * tail), at(c + cy * tail)};
        pts[1] = {at(c + sx * len), at(c - cy * len)};
        lv_line_set_points(line, pts, 2);
    }

    void draw_clock() {
        time_t now = ::time(nullptr);
        tm lt{};
        localtime_r(&now, &lt);
        if (now == drawn_) return;
        drawn_ = now;
        float s = lt.tm_sec, m = lt.tm_min + s / 60, h = (lt.tm_hour % 12) + m / 60;
        aim(hour_, hour_pts_, h * 30, 26, 0);
        aim(minute_, minute_pts_, m * 6, 41, 0);
        aim(second_, second_pts_, s * 6, 45, 10);

        bool h24 = prefs::get_int("clock.24h", 1);
        char sec[16];
        strftime(sec, sizeof sec, h24 ? "%S" : "%S %p", &lt);
        time_.set(clock_time(now, false), sec);
        char buf[64];
        strftime(buf, sizeof buf, "%A", &lt);
        std::string day = buf;
        for (char& ch : day) ch = char(std::toupper((unsigned char)ch));
        lv_label_set_text(day_, day.c_str());
        strftime(buf, sizeof buf, "%-d %B %Y", &lt);
        lv_label_set_text(date_, buf);
        strftime(buf, sizeof buf, "WEEK %V · %Z", &lt);
        lv_label_set_text(zone_, buf);
    }

    // ---- Stopwatch ----

    static constexpr int kLapRows = 4;

    void build_stopwatch(lv_obj_t* p) {
        sw_ring_.build(p, 10, 3);
        sw_fig_.build(sw_ring_.centre, &zs_font_20, &zs_font_14, 0);
        lv_obj_t* h = caps(p, kMuted, 3);
        lv_label_set_text(h, "LAPS");
        lv_obj_set_pos(h, kCol, 8);
        for (int r = 0; r < kLapRows; ++r) {
            int y = 26 + r * 17;
            lap_n_[r] = text(p, &zs_font_12, kMuted);
            lv_obj_set_pos(lap_n_[r], kCol, y);
            lap_split_[r] = text(p, &zs_font_14, kText);
            lv_obj_set_width(lap_split_[r], 62);
            lv_obj_set_style_text_align(lap_split_[r], LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_set_pos(lap_split_[r], kCol + 18, y - 2);
            lap_total_[r] = text(p, &zs_font_12, kMuted);
            lv_obj_set_width(lap_total_[r], 64);
            lv_obj_set_style_text_align(lap_total_[r], LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_set_pos(lap_total_[r], kCol + 86, y);
            lap_mark_[r] = text(p, &zs_font_12, kGold);
            lv_obj_set_pos(lap_mark_[r], kCol + 158, y);
        }
        legend_dot_ = text(p, &zs_font_12, kGold);
        lv_obj_set_pos(legend_dot_, kCol, 96);
        legend_ = text(p, &zs_font_12, kDisabled);
        lv_obj_set_pos(legend_, kCol + 7, 96);
    }

    static std::string stamp(uint32_t ms) {   // 01:23.4, 1:02:03.4
        uint32_t s = ms / 1000;
        if (s >= 3600) return fmt("%u:%02u:%02u.%u", s / 3600, s / 60 % 60, s % 60, ms / 100 % 10);
        return fmt("%02u:%02u.%u", s / 60, s % 60, ms / 100 % 10);
    }

    void draw_stopwatch() {
        const Watch& w = g_watch;
        uint32_t ms = w.now();
        sw_ring_.set((ms % 60000) / 60000.f, kSilver, ms > 0);
        std::string st = stamp(ms);
        size_t dot = st.rfind('.');
        sw_fig_.set(st.substr(0, dot), st.substr(dot), w.running || ms == 0 ? kText : kMuted);
        lv_label_set_text(sw_ring_.sub, w.laps.empty() && !w.running ? (ms ? "STOPPED" : "") :
                                        fmt("LAP %zu", w.laps.size() + 1).c_str());

        // The rows, newest first: the lap under way (while running), then the laps.
        struct Row { int n; uint32_t split, total; bool current; };
        std::vector<Row> rows;
        if (!w.laps.empty() && w.running) rows.push_back({int(w.laps.size()) + 1, ms - w.laps.back(), ms, true});
        for (size_t i = w.laps.size(); i-- > 0;) rows.push_back({int(i) + 1, w.split(i), w.laps[i], false});
        lap_scroll_ = std::clamp(lap_scroll_, 0, std::max(0, int(rows.size()) - kLapRows));

        size_t best = 0, worst = 0;
        for (size_t i = 1; i < w.laps.size(); ++i) {
            if (w.split(i) < w.split(best)) best = i;
            if (w.split(i) > w.split(worst)) worst = i;
        }
        bool marks = w.laps.size() >= 2;
        for (int r = 0; r < kLapRows; ++r) {
            size_t i = size_t(lap_scroll_ + r);
            if (i >= rows.size()) {
                for (lv_obj_t* o : {lap_n_[r], lap_split_[r], lap_total_[r], lap_mark_[r]}) lv_label_set_text(o, "");
                continue;
            }
            const Row& row = rows[i];
            lv_label_set_text(lap_n_[r], fmt("%d", row.n).c_str());
            lv_label_set_text(lap_split_[r], stamp(row.split).c_str());
            lv_label_set_text(lap_total_[r], stamp(row.total).c_str());
            bool is_best = marks && !row.current && size_t(row.n - 1) == best;
            bool is_worst = marks && !row.current && size_t(row.n - 1) == worst;
            lv_obj_set_style_text_color(lap_split_[r], look::col(row.current ? kMuted : is_best ? kGold : kText), 0);
            lv_label_set_text(lap_mark_[r], is_best ? "\xE2\x80\xA2" : is_worst ? "\xE2\x80\x93" : "");
            lv_obj_set_style_text_color(lap_mark_[r], look::col(is_best ? kGold : kMuted), 0);
        }
        std::string legend;
        if (w.laps.empty()) legend = w.running ? "L takes a lap" : "";
        else if (marks) legend = " fastest  \xE2\x80\x93 slowest";
        if (marks && rows.size() > kLapRows) legend += fmt("  " LV_SYMBOL_DOWN " %d", int(rows.size()) - kLapRows);
        lv_label_set_text(legend_dot_, marks ? "\xE2\x80\xA2" : "");
        lv_obj_set_x(legend_, marks ? kCol + 6 : kCol);
        lv_label_set_text(legend_, legend.c_str());
    }

    // ---- Timer ----

    void build_timer(lv_obj_t* p) {
        tm_ring_.build(p, 10, 3);
        tm_fig_.build(tm_ring_.centre, &zs_font_20, &zs_font_14, 0);
        tm_head_ = caps(p, kMuted, 3);
        lv_obj_set_pos(tm_head_, kCol, 8);
        tm_big_.build(p, &zs_font_28, &zs_font_14, 4);
        lv_obj_set_pos(tm_big_.row, kCol - 1, 24);
        // While setting: three figures with h, m, s after them.
        tm_set_ = lv_obj_create(p);
        style_plain(tm_set_);
        lv_obj_set_size(tm_set_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(tm_set_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(tm_set_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
        lv_obj_set_style_pad_column(tm_set_, 2, 0);
        lv_obj_set_pos(tm_set_, kCol - 1, 24);
        static const char* units[] = {"h", "m", "s"};
        for (int i = 0; i < 3; ++i) {
            tm_part_[i] = text(tm_set_, &zs_font_28, kText, 1);
            lv_obj_t* u = text(tm_set_, &zs_font_14, kDisabled);
            lv_label_set_text(u, units[i]);
            lv_obj_set_style_translate_y(u, -(zs_font_28.base_line - zs_font_14.base_line), 0);
            if (i < 2) lv_obj_set_style_pad_right(u, 5, 0);
        }
        hairline(p, kCol, 62);
        tm_note_ = text(p, &zs_font_12, kMuted);
        lv_obj_set_pos(tm_note_, kCol, 70);
        tm_note2_ = text(p, &zs_font_12, kDisabled);
        lv_obj_set_pos(tm_note2_, kCol, 86);
    }

    void draw_timer() {
        const Countdown& t = g_timer;
        bool setting = t.phase == Countdown::kIdle;
        if (setting) {
            lv_obj_remove_flag(tm_set_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(tm_big_.row, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(tm_set_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(tm_big_.row, LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_set_style_text_color(tm_head_, look::col(t.phase == Countdown::kRinging ? kGold : kMuted), 0);
        lv_obj_set_style_text_letter_space(tm_note_, setting ? 0 : 2, 0);

        switch (t.phase) {
            case Countdown::kIdle: {
                tm_ring_.set(0, kSilver, false);
                tm_fig_.set("", "");
                lv_label_set_text(tm_ring_.sub, "SET");
                lv_label_set_text(tm_head_, "TIMER");
                std::string d = std::string(6 - t.digits.size(), '0') + t.digits;
                for (int i = 0; i < 3; ++i) {
                    lv_label_set_text(tm_part_[i], d.substr(i * 2, 2).c_str());
                    bool typed = int(t.digits.size()) > 4 - i * 2;   // a digit of this pair was typed
                    lv_obj_set_style_text_color(tm_part_[i], look::col(typed ? kText : kBorder), 0);
                }
                lv_label_set_text(tm_note_, "Type the time, Bksp deletes");
                lv_label_set_text(tm_note2_, t.digits.empty() ? fmt("Space alone: %s", duration(last_timer_ms() / 1000).c_str()).c_str()
                                                              : "Space starts");
                break;
            }
            case Countdown::kRunning:
            case Countdown::kPaused: {
                uint32_t left = t.left();
                bool paused = t.phase == Countdown::kPaused;
                tm_ring_.set(t.total ? float(left) / t.total : 0, paused ? kMuted : kSilver, true);
                uint32_t s = (left + 999) / 1000;   // 0.1 s left still reads 0:01
                tm_fig_.set(s >= 3600 ? duration(s) : fmt("%02u:%02u", s / 60, s % 60), "", paused ? kMuted : kText);
                lv_label_set_text(tm_ring_.sub, paused ? "PAUSED" : "");
                lv_label_set_text(tm_head_, paused ? "PAUSED" : "RINGS AT");
                if (paused) tm_big_.set(duration(s), "", kMuted);
                else {
                    time_t at = ::time(nullptr) + time_t(s);
                    bool h24 = prefs::get_int("clock.24h", 1);
                    tm lt{};
                    localtime_r(&at, &lt);
                    char ap[4];
                    strftime(ap, sizeof ap, "%p", &lt);
                    tm_big_.set(clock_time(at, false), h24 ? "" : ap);
                }
                lv_label_set_text(tm_note_, fmt("OF %s", duration(t.total / 1000).c_str()).c_str());
                lv_label_set_text(tm_note2_, "");
                break;
            }
            case Countdown::kRinging: {
                bool lit = (lv_tick_get() / 500) % 2 == 0 || t.silent;
                tm_ring_.set(1, lit ? kGold : 0x6b5a32, false);
                tm_fig_.set("00:00", "", kGold);
                lv_label_set_text(tm_ring_.sub, "");
                lv_label_set_text(tm_head_, t.silent ? "DONE" : "RINGING");
                tm_big_.set("Time's up", "", kGold);
                lv_label_set_text(tm_note_, fmt("%s · RANG %s", duration(t.total / 1000).c_str(),
                                                clock_time(t.rang_at, true).c_str()).c_str());
                lv_label_set_text(tm_note2_, "");
                break;
            }
        }
    }

    friend void show_timer_tab();

    lv_obj_t* tab_[3] = {};
    int tab_w_[3] = {};
    lv_obj_t* underline_ = nullptr;
    lv_obj_t* page_[3] = {};
    std::string actions_key_;

    lv_obj_t *hour_ = nullptr, *minute_ = nullptr, *second_ = nullptr;
    lv_point_precise_t hour_pts_[2], minute_pts_[2], second_pts_[2];
    lv_obj_t *day_ = nullptr, *date_ = nullptr, *zone_ = nullptr;
    Figure time_;
    time_t drawn_ = -1;

    Ring sw_ring_;
    Figure sw_fig_;
    lv_obj_t *lap_n_[kLapRows] = {}, *lap_split_[kLapRows] = {}, *lap_total_[kLapRows] = {}, *lap_mark_[kLapRows] = {};
    lv_obj_t *legend_ = nullptr, *legend_dot_ = nullptr;
    int lap_scroll_ = 0;

    Ring tm_ring_;
    Figure tm_fig_, tm_big_;
    lv_obj_t *tm_head_ = nullptr, *tm_set_ = nullptr, *tm_note_ = nullptr, *tm_note2_ = nullptr;
    lv_obj_t* tm_part_[3] = {};
};

void show_timer_tab() {
    if (g_open) g_open->show(kTimer);
}

}  // namespace

std::unique_ptr<App> make_clock_app() { return std::make_unique<ClockApp>(); }

}  // namespace zs
