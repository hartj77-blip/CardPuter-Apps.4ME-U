// Grove: use things plugged into the Grove port (apps/grove/README.md):
// a NeoPixel (WS2812 / SK6812) LED strip such as M5Stack's Grove RGB LED
// strip, and M5Stack's Unit Scroll and Unit Dual Button as keys. The first
// page lists them.
//
// LED strip page: a list of settings rows (Left / Right or Enter change
// the one in focus), and Space turns the lights on or off. The soft-key bar
// and the Tab menu say so. Its last rows open the colour mixer, the paint
// page (one LED at a time), saved scenes and the timers.
// The strip itself is driven by zeroos-grove-ledd (shell/ledd/), a small
// root service, because the Grove pins need SMI and DMA for the strip's
// timing. This page tells it what to show over a socket; the lights keep
// going after you leave. The preview on screen runs the same effect code.
//
// The Scroll and Dual Button pages set up zeroos-grove-inputd (inputd/), the
// root service that reads the units and types their keys, the same way.
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>

#include "apps/common.h"
#include "apps/kit/ui.h"
#include "controls.h"
#include "leds.h"
#include "platform/keys.h"
#include "ui/list_view.h"
#include "ui/prefs.h"
#include "ui/tracker.h"
#include "apps/kit/look.h"

namespace zs {
namespace {
using namespace theme;

constexpr const char* kLeddSocket = "/run/zeroos-grove-ledd.sock";
constexpr const char* kInputdSocket = "/run/zeroos-grove-inputd.sock";
constexpr const char* kInputdState = "/var/lib/zeroos-grove-inputd/state";

// One line out, one line back, to zeroos-grove-ledd (or -inputd). Never
// blocks: a missing service just leaves connected() false, and it tries again.
class LeddClient {
public:
    explicit LeddClient(const char* path) : path_(path) {}
    ~LeddClient() { drop(); }
    bool connected() const { return fd_ >= 0; }

    // Connect if we aren't (at most every two seconds). True on a new connection.
    bool ensure() {
        if (fd_ >= 0) return false;
        time_t now = std::time(nullptr);
        if (now < next_try_) return false;
        next_try_ = now + 2;
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return false;
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::strncpy(a.sun_path, path_, sizeof a.sun_path - 1);
        if (connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0) {
            close(fd);
            return false;
        }
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        fd_ = fd;
        return true;
    }

    void send_line(const std::string& l) {
        if (fd_ < 0) return;
        std::string s = l + "\n";
        if (::send(fd_, s.data(), s.size(), MSG_NOSIGNAL) != ssize_t(s.size())) drop();
    }

    // The replies that came in since last time.
    std::vector<std::string> replies() {
        std::vector<std::string> out;
        if (fd_ < 0) return out;
        char buf[1024];
        for (;;) {
            ssize_t n = recv(fd_, buf, sizeof buf, 0);
            if (n > 0) {
                in_.append(buf, size_t(n));
                continue;
            }
            if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) drop();
            break;
        }
        size_t nl;
        while ((nl = in_.find('\n')) != std::string::npos) {
            out.push_back(in_.substr(0, nl));
            in_.erase(0, nl + 1);
        }
        return out;
    }

private:
    void drop() {
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
        in_.clear();
    }
    const char* path_;
    int fd_ = -1;
    std::string in_;
    time_t next_try_ = 0;
};


struct Named {
    const char* name;
    uint32_t rgb;
};
const Named kColors[] = {
    {"Red", 0xff0000},    {"Orange", 0xff5000}, {"Yellow", 0xffb000}, {"Green", 0x00ff00},
    {"Cyan", 0x00ffd0},   {"Blue", 0x0000ff},   {"Purple", 0x8000ff}, {"Pink", 0xff0070},
    {"White", 0xffffff},  {"Warm white", 0xff9840},
};
constexpr int kNColors = int(sizeof kColors / sizeof kColors[0]);
constexpr int kNEffects = int(sizeof leds::kAllEffects / sizeof leds::kAllEffects[0]);
const int kBrightness[] = {2, 5, 10, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100};
constexpr int kNBrightness = int(sizeof kBrightness / sizeof kBrightness[0]);
constexpr int kPreviewMax = 30;   // dots drawn; a longer strip shows its first 30
// Turn off after: minutes (0 never).
const int kTimerMin[] = {0, 5, 10, 15, 20, 30, 45, 60, 90, 120, 180, 240, 360, 480, 720};
constexpr int kNTimer = int(sizeof kTimerMin / sizeof kTimerMin[0]);
constexpr int kSlotMin = 15;   // daily times in steps of 15 minutes

leds::Rgb rgb(uint32_t c) { return {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; }
uint32_t packed(leds::Rgb c) { return (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | c.b; }

const char* effect_title(leds::Effect e) {
    switch (e) {
    case leds::Effect::Solid: return "Solid";
    case leds::Effect::Breathe: return "Breathe";
    case leds::Effect::Rainbow: return "Rainbow";
    case leds::Effect::Chase: return "Chase";
    case leds::Effect::Sparkle: return "Sparkle";
    case leds::Effect::Wipe: return "Colour wipe";
    case leds::Effect::Theater: return "Theatre chase";
    case leds::Effect::Fire: return "Fire";
    case leds::Effect::Police: return "Police lights";
    case leds::Effect::Gradient: return "Gradient";
    case leds::Effect::Pixels: return "Painted";
    case leds::Effect::Off: break;
    }
    return "Off";
}

// A colour channel's steps on the mixer: 0, 5, ... 250, 255.
constexpr int kNLevels = 52;
int level_value(int i) { return i >= kNLevels - 1 ? 255 : i * 5; }
int level_index(int v) { return v >= 253 ? kNLevels - 1 : (v + 2) / 5; }

std::string scenes_path() { return home_dir() + "/.config/zeroos/grove-scenes.txt"; }

class GroveApp : public App {
public:
    ~GroveApp() override {
        if (timer_) lv_timer_delete(timer_);
    }

    void build(lv_obj_t* root) override {
        root_ = root;
        load();
        load_scenes();
        // The units' settings as the service keeps them (it says again on their pages).
        std::string line;
        std::getline(std::ifstream(kInputdState), line);
        controls::apply_line(line, &controls_);
        show_devices();
    }

    void tick() override {
        if (prompt_ != Prompt::None && submitted_) {
            submitted_ = false;
            Prompt p = prompt_;
            prompt_ = Prompt::None;
            on_typed(p, typed_);
            return;
        }
        if (page_kind_ == Page::Devices || page_kind_ == Page::Prompt) return;
        if (page_kind_ == Page::Scroll || page_kind_ == Page::Buttons) {
            controls_tick();
            return;
        }
        if (client_.ensure()) {
            client_.send_line("status");
            adopt_ = true;   // take on what the strip is already doing
            last_poll_ = lv_tick_get();
        } else if (client_.connected() && lv_tick_elaps(last_poll_) > 5000) {
            client_.send_line("status");   // the timers count down, and may turn it off
            last_poll_ = lv_tick_get();
        }
        for (auto& r : client_.replies()) on_reply(r);
        update_status();
    }

    bool on_key(uint32_t key) override {
        if (page_kind_ == Page::Prompt) return false;   // the text box has the keys
        if (page_kind_ == Page::Paint) return paint_key(key);
        if (page_kind_ != Page::Devices && key == ' ' && list_.filter().empty()) {
            set_on(!on_);
            return true;
        }
        if (page_kind_ == Page::Strip && (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) &&
            list_.focused() == lights_row_) {
            set_on(!on_);
            return true;
        }
        if (page_kind_ == Page::Scenes && (key == LV_KEY_DEL || key == kKeyDel) && list_.filter().empty()) {
            ask_delete_scene();
            return true;
        }
        return list_.key(key);
    }

    bool on_back() override {
        switch (page_kind_) {
        case Page::Devices: return false;
        case Page::Strip:
        case Page::Scroll:
        case Page::Buttons: show_devices(); return true;
        case Page::Prompt:
            prompt_ = Prompt::None;
            back_from_prompt();
            return true;
        default: show_strip(); return true;
        }
    }

private:
    enum class Page { Devices, Strip, Mix, Paint, Scenes, Timers, Prompt, Scroll, Buttons };
    enum class Prompt { None, Hex1, Hex2, SceneName };

    // ---- First page: what's on the port --------------------------------
    void show_devices() {
        clear();
        page_kind_ = Page::Devices;
        shell_set_actions({{"Open", 0, "Enter", nullptr}});
        page_ = make_page();
        list_.build(page_, 4, 4, kScreenW - 8, 72);
        list_.add(LV_SYMBOL_CHARGE, "LED strip (NeoPixel)", "", [this] { show_strip(); });
        list_.add(LV_SYMBOL_UP, "Scroll unit (wheel)", on_off(controls_.scroll), [this] { show_scroll(); });
        list_.add(LV_SYMBOL_OK, "Dual Button unit", on_off(controls_.buttons), [this] { show_buttons(); });
        list_.finish();
        lv_obj_t* note = label(page_,
                               "Power the Cardputer off before plugging in.\n"
                               "One thing at a time in the Zero's Grove port.",
                               &zs_font_12, kMuted);
        lv_obj_set_pos(note, 8, 80);
    }

    static std::string on_off(bool on) { return on ? "On" : "Off"; }

    // ---- Scroll and Dual Button: keys, typed by zeroos-grove-inputd ------
    // A list of settings rows and a status line saying what the service sees.
    void controls_page(Page kind) {
        clear();
        page_kind_ = kind;
        shell_set_actions({{"Change", 0, "Enter", nullptr}});
        page_ = make_page();
        list_.build(page_, 4, 4, kScreenW - 8, kBodyH - 4 - 34);
    }
    void finish_controls_page() {
        list_.finish();
        status_text_.clear();
        status_ = label(page_, "", &zs_font_12, kMuted);
        lv_obj_set_width(status_, kScreenW - 16);
        lv_label_set_long_mode(status_, LV_LABEL_LONG_WRAP);
        lv_obj_set_pos(status_, 8, kBodyH - 32);
        controls_status_.clear();
        controls_adopt_ = true;
        controls_tick();
    }

    static std::vector<std::string> key_titles() {
        std::vector<std::string> v;
        for (controls::Key k : controls::kAllKeys) {
            switch (k) {
            case controls::Key::Enter: v.push_back("Enter"); break;
            case controls::Key::Esc: v.push_back("Esc (back)"); break;
            case controls::Key::Space: v.push_back("Space"); break;
            case controls::Key::Tab: v.push_back("Tab (menu)"); break;
            case controls::Key::Backspace: v.push_back("Backspace"); break;
            case controls::Key::None: v.push_back("Nothing"); break;
            }
        }
        return v;
    }
    static int key_index(controls::Key k) {
        int i = 0;
        for (controls::Key c : controls::kAllKeys) {
            if (c == k) return i;
            ++i;
        }
        return 0;
    }

    void show_scroll() {
        controls_page(Page::Scroll);
        auto& cs = controls_;
        list_.add_choice(LV_SYMBOL_POWER, "Use the Scroll", {"Off", "On"}, cs.scroll, [this](int i) {
            controls_.scroll = i == 1;
            send_controls();
        });
        list_.add_choice(LV_SYMBOL_USB, "Plugged into", {"LoRa cap's port", "Zero's own port"},
                         cs.scroll_port == controls::Port::Grove, [this](int i) {
                             controls_.scroll_port = i ? controls::Port::Grove : controls::Port::Cap;
                             send_controls();
                         });
        int at = 0;
        for (int i = 0; i < 3; ++i)
            if (controls::kAllWheels[i] == cs.wheel) at = i;
        list_.add_choice(LV_SYMBOL_LOOP, "Wheel turns", {"Up / Down", "Left / Right", "Volume"}, at, [this](int i) {
            controls_.wheel = controls::kAllWheels[i];
            send_controls();
        });
        list_.add_choice(LV_SYMBOL_SHUFFLE, "Direction", {"Normal", "Reversed"}, cs.flip, [this](int i) {
            controls_.flip = i == 1;
            send_controls();
        });
        list_.add_choice(LV_SYMBOL_DOWN, "Wheel push", key_titles(), key_index(cs.push), [this](int i) {
            controls_.push = controls::kAllKeys[i];
            send_controls();
        });
        list_.add_choice(LV_SYMBOL_BATTERY_FULL, "Its light", {"Battery level", "Off"},
                         cs.light == controls::Light::Off, [this](int i) {
                             controls_.light = i ? controls::Light::Off : controls::Light::Battery;
                             send_controls();
                         });
        finish_controls_page();
    }

    void show_buttons() {
        controls_page(Page::Buttons);
        auto& cs = controls_;
        list_.add_choice(LV_SYMBOL_POWER, "Use the Dual Button", {"Off", "On"}, cs.buttons, [this](int i) {
            controls_.buttons = i == 1;
            send_controls();
        });
        list_.add_choice(LV_SYMBOL_STOP, "Red button", key_titles(), key_index(cs.red), [this](int i) {
            controls_.red = controls::kAllKeys[i];
            send_controls();
        });
        list_.add_choice(LV_SYMBOL_STOP, "Blue button", key_titles(), key_index(cs.blue), [this](int i) {
            controls_.blue = controls::kAllKeys[i];
            send_controls();
        });
        finish_controls_page();
        lv_obj_t* note = label(page_, "Zero's own Grove port only, never the LoRa cap's.", &zs_font_12, kMuted);
        lv_obj_set_pos(note, 8, 80);
    }

    void send_controls() {
        inputd_.send_line("set " + controls::to_line(controls_));
        last_controls_push_ = lv_tick_get();
    }

    void controls_tick() {
        if (inputd_.ensure()) {
            inputd_.send_line("status");
            last_controls_poll_ = lv_tick_get();
        } else if (inputd_.connected() && lv_tick_elaps(last_controls_poll_) > 1000) {
            inputd_.send_line("status");
            last_controls_poll_ = lv_tick_get();
        }
        for (auto& r : inputd_.replies()) on_controls_reply(r);
        show_controls_status();
    }

    void on_controls_reply(const std::string& r) {
        if (r.rfind("error ", 0) == 0) {
            controls_status_ = "error=" + r.substr(6);
            return;
        }
        if (r.rfind("ok ", 0) != 0) return;
        std::string body = r.substr(3);
        size_t u = body.find(" scroll_unit=");
        controls_status_ = u == std::string::npos ? "" : body.substr(u + 1);
        controls::Settings now = controls_;
        if (!controls::apply_line(body.substr(0, u), &now).empty()) return;
        // The service's settings, the first time (a script may have changed them).
        if (controls_adopt_ && lv_tick_elaps(last_controls_push_) > 1500) {
            controls_adopt_ = false;
            if (controls::to_line(now) != controls::to_line(controls_)) {
                controls_ = now;
                int keep = list_.focused();
                page_kind_ == Page::Scroll ? show_scroll() : show_buttons();
                list_.focus(keep);
                controls_adopt_ = false;
            }
        }
    }

    // A word from the service's status line ("" when it isn't there).
    std::string controls_word(const std::string& key) const {
        std::string l = " " + controls_status_;
        size_t p = l.find(" " + key + "=");
        if (p == std::string::npos) return "";
        p += key.size() + 2;
        if (key == "error") return l.substr(p);
        return l.substr(p, l.find(' ', p) - p);
    }

    void show_controls_status() {
        if (!status_) return;
        std::string text;
        uint32_t color = kMuted;
        bool scroll = page_kind_ == Page::Scroll;
        std::string unit = controls_word(scroll ? "scroll_unit" : "buttons_unit"), err = controls_word("error");
        if (!inputd_.connected()) {
#if ZS_BACKEND_DEVICE
            text = "Controls service isn't running (is the Grove app installed?)";
            color = kWarn;
#else
            text = "Simulator: settings only";
#endif
        } else if (unit.empty() && !err.empty()) {
            text = err;
            color = kBad;
        } else if ((unit == "off" || unit.empty()) && (scroll ? controls_.scroll : controls_.buttons)) {
            text = "Starting...";
        } else if (unit == "off" || unit.empty()) {
            text = scroll ? "Off. Turn it on to use the wheel as keys." : "Off. Turn it on to use the buttons as keys.";
        } else if (unit == "found") {
            text = "Found (firmware " + controls_word("firmware") + "). Turn the wheel to try it.";
            color = kGood;
        } else if (unit == "missing") {
            text = controls_.scroll_port == controls::Port::Cap
                       ? "Not found. Is it in the LoRa cap's Grove port, and the cap on?"
                       : "Not found. Is it in the Zero's Grove port?";
            if (!err.empty()) text = "Not found: " + err;
            color = kWarn;
        } else if (unit == "ready") {
            text = "Ready. Press a button to try it.";
            color = kGood;
        } else if (unit == "noisy") {
            text = "A wire keeps changing: is the LoRa cap on? Its GPS shares these pins.";
            color = kWarn;
        } else {
            text = err.empty() ? unit : err;
            color = unit == "busy" ? kWarn : kBad;
        }
        if (text != status_text_) {
            status_text_ = text;
            lv_label_set_text(status_, text.c_str());
            lv_obj_set_style_text_color(status_, c(color), 0);
        }
    }

    lv_obj_t* make_page() {
        lv_obj_t* p = lv_obj_create(root_);
        style_plain(p);
        lv_obj_set_size(p, kScreenW, kBodyH);
        lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);
        return p;
    }

    // A page with the preview dots on top, a list under them and a status
    // line at the bottom (the strip, mixer, scenes and timers pages).
    void list_page(Page kind, std::vector<Action> actions) {
        clear();
        page_kind_ = kind;
        actions.push_back({"Lights on/off", 'l', "Space", [this] { set_on(!on_); }});
        shell_set_actions(std::move(actions));
        page_ = make_page();
        dots_box_ = lv_obj_create(page_);
        lv_obj_remove_style_all(dots_box_);
        lv_obj_set_size(dots_box_, kScreenW, 18);
        lv_obj_remove_flag(dots_box_, LV_OBJ_FLAG_SCROLLABLE);
        draw_dots();
        list_.build(page_, 4, 20, kScreenW - 8, kBodyH - 20 - 18);
    }

    void finish_list_page(int focus) {
        list_.finish();
        if (focus >= 0) list_.focus(focus);
        status_text_.clear();
        status_ = label(page_, "", &zs_font_12, kMuted);
        lv_obj_set_width(status_, kScreenW - 16);
        lv_label_set_long_mode(status_, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(status_, 8, kBodyH - 16);
        timer_ = lv_timer_create([](lv_timer_t* t) {
            static_cast<GroveApp*>(lv_timer_get_user_data(t))->animate();
        }, 40, this);
        animate();
        tick();
    }

    // ---- LED strip page --------------------------------------------------
    // The settings are value rows (ListView): Left / Right step them, Enter
    // steps forward. The last rows open the other pages. Rebuilt whole when
    // the strip's state comes from outside, keeping the row in focus.
    void show_strip() {
        int keep = page_kind_ == Page::Strip ? list_.focused() : strip_focus_;
        list_page(Page::Strip, {{"Change", 0, "Enter", nullptr}});

        lights_row_ = list_.add(LV_SYMBOL_POWER, "Lights", "", [this] { set_on(!on_); });
        std::vector<std::string> names;
        int at = 0;
        for (int i = 0; i < kNEffects; ++i) {
            names.push_back(effect_title(leds::kAllEffects[i]));
            if (leds::kAllEffects[i] == effect_) at = i;
        }
        int effect_row = list_.add_choice(LV_SYMBOL_SHUFFLE, "Effect", names, at, [this](int i) {
            set_effect(leds::kAllEffects[i]);
        });
        names.clear();
        for (auto& col : kColors) names.push_back(col.name);
        names.push_back("Your colour");
        list_.add_choice(LV_SYMBOL_IMAGE, "Colour", names, color_, [this](int i) {
            color_ = i;
            changed();
        });
        names.clear();
        names.push_back("Off");
        for (auto& col : kColors) names.push_back(col.name);
        names.push_back("Your colour 2");
        list_.add_choice(LV_SYMBOL_IMAGE, "Second colour", names, color2_, [this](int i) {
            color2_ = i;
            changed();
        });
        names.clear();
        at = 0;
        for (int i = 0; i < kNBrightness; ++i) {
            names.push_back(fmt("%d%%", kBrightness[i]));
            if (kBrightness[i] <= s_.brightness) at = i;
        }
        list_.add_choice(LV_SYMBOL_EYE_OPEN, "Brightness", names, at, [this](int i) {
            s_.brightness = kBrightness[i];
            changed();
        });
        names.clear();
        for (int i = 1; i <= leds::kMaxSpeed; ++i) names.push_back(std::to_string(i));
        list_.add_choice(LV_SYMBOL_LOOP, "Speed", names, s_.speed - 1, [this](int i) {
            s_.speed = i + 1;
            changed();
        });
        names.clear();
        for (int i = 1; i <= leds::kMaxLeds; ++i) names.push_back(std::to_string(i));
        list_.add_choice(LV_SYMBOL_LIST, "LEDs", names, s_.count - 1, [this](int i) {
            s_.count = i + 1;
            save();
            draw_dots();   // the new length
            push();
        });
        mix_row_ = list_.add(LV_SYMBOL_EDIT, "Mix your colours", "", [this] { show_mix(); });
        list_.add(LV_SYMBOL_EDIT, "Paint the LEDs", "", [this] { show_paint(); });
        list_.add(LV_SYMBOL_DIRECTORY, "Scenes", fmt("%d", int(scenes_.size())), [this] { show_scenes(); });
        timers_row_ = list_.add(LV_SYMBOL_BELL, "Timers", timers_summary(), [this] { show_timers(); });
        finish_list_page(keep >= 0 ? keep : effect_row);
        show_lights();
        show_mix_value();
    }

    // ---- Your colours: red, green and blue, or a code typed in ----------
    void show_mix() {
        list_page(Page::Mix, {{"Change", 0, "Enter", nullptr}});
        for (int k = 0; k < 2; ++k) {
            std::vector<std::string> names;
            for (int i = 0; i < kNLevels; ++i) names.push_back(std::to_string(level_value(i)));
            const char* who = k == 0 ? "Colour" : "Colour 2";
            uint8_t leds::Rgb::*ch[3] = {&leds::Rgb::r, &leds::Rgb::g, &leds::Rgb::b};
            const char* chname[3] = {"red", "green", "blue"};
            for (int c = 0; c < 3; ++c) {
                auto m = ch[c];
                list_.add_choice(LV_SYMBOL_IMAGE, fmt("%s: %s", who, chname[c]), names,
                                 level_index(custom_[k].*m), [this, k, m](int i) {
                                     custom_[k].*m = uint8_t(level_value(i));
                                     use_custom(k);
                                 });
            }
            hex_row_[k] = list_.add(LV_SYMBOL_KEYBOARD, fmt("%s: type a code", who), "#" + leds::hex(custom_[k]),
                                    [this, k] { ask_hex(k); });
        }
        finish_list_page(mix_focus_);
    }

    // A mixed colour was changed: the strip uses it.
    void use_custom(int k) {
        if (k == 0) color_ = kNColors;
        else color2_ = kNColors + 1;
        if (page_kind_ == Page::Mix) list_.set_value(hex_row_[k], "#" + leds::hex(custom_[k]));
        changed();
    }

    void ask_hex(int k) {
        mix_focus_ = list_.focused();
        prompt(k == 0 ? Prompt::Hex1 : Prompt::Hex2, k == 0 ? "Your colour" : "Your colour 2", "ff8000",
               leds::hex(custom_[k]), "6 hex digits: red, green, blue (ff0000 is red)", "Use");
    }

    // ---- Paint: one LED at a time ----------------------------------------
    // Left / Right pick the LED, 1 to 9 and 0 paint it a colour from the
    // list, C your colour, X off, F fills the strip with the LED's colour.
    void show_paint() {
        clear();
        page_kind_ = Page::Paint;
        shell_set_actions({{"Move", 0, "Left/Right", nullptr},
                           {"Colour", 0, "1-0, C", nullptr},
                           {"Off", 'x', "X", [this] { paint(leds::Rgb{}); }},
                           {"Fill all", 'f', "F", [this] { fill(); }},
                           {"Lights on/off", 'l', "Space", [this] { set_on(!on_); }}});
        page_ = make_page();
        if (effect_ != leds::Effect::Pixels) {
            // Start from what the strip shows now.
            leds::Settings w = wanted();
            w.effect = on_ ? effect_ : leds::Effect::Solid;
            leds::render_full(w, lv_tick_get(), &s_.pixels);
            effect_ = leds::Effect::Pixels;
        }
        s_.pixels.resize(size_t(s_.count));
        cursor_ = std::clamp(cursor_, 0, s_.count - 1);

        cells_box_ = lv_obj_create(page_);
        lv_obj_remove_style_all(cells_box_);
        lv_obj_set_size(cells_box_, kScreenW, 34);
        lv_obj_set_pos(cells_box_, 0, 4);
        lv_obj_remove_flag(cells_box_, LV_OBJ_FLAG_SCROLLABLE);
        paint_info_ = label(page_, "", &zs_font_14, kText);
        lv_obj_set_pos(paint_info_, 8, 42);

        // The colour keys: a numbered swatch for each.
        for (int i = 0; i <= kNColors; ++i) {
            int x = 8 + i * 28, y = 66;
            lv_obj_t* sw = lv_obj_create(page_);
            lv_obj_remove_style_all(sw);
            lv_obj_set_size(sw, 22, 14);
            lv_obj_set_pos(sw, x, y);
            lv_obj_set_style_radius(sw, 3, 0);
            lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0);
            leds::Rgb c = i < kNColors ? rgb(kColors[i].rgb) : custom_[0];
            lv_obj_set_style_bg_color(sw, lv_color_make(c.r, c.g, c.b), 0);
            lv_obj_t* k = label(page_, i < kNColors ? fmt("%d", (i + 1) % 10).c_str() : "C", &zs_font_12, kMuted);
            lv_obj_set_pos(k, x + 7, y + 16);
        }
        lv_obj_t* help = label(page_, "X off   F fill the strip with this LED's colour", &zs_font_12, kMuted);
        lv_obj_set_pos(help, 8, 100);
        status_text_.clear();
        status_ = label(page_, "", &zs_font_12, kMuted);
        lv_obj_set_width(status_, kScreenW - 16);
        lv_label_set_long_mode(status_, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(status_, 8, kBodyH - 16);
        if (!on_) set_on(true);
        else push();
        save();
        draw_cells();
        tick();
    }

    bool paint_key(uint32_t key) {
        if (key == LV_KEY_LEFT || key == ',') {
            cursor_ = (cursor_ + s_.count - 1) % s_.count;
        } else if (key == LV_KEY_RIGHT || key == '.' || key == LV_KEY_ENTER) {
            cursor_ = (cursor_ + 1) % s_.count;
        } else if (key >= '0' && key <= '9') {
            paint(rgb(kColors[key == '0' ? 9 : int(key - '1')].rgb));
            return true;
        } else if (key == 'c' || key == 'C') {
            paint(custom_[0]);
            return true;
        } else if (key == 'x' || key == 'X' || key == LV_KEY_BACKSPACE || key == kKeyBackspace ||
                   key == LV_KEY_DEL || key == kKeyDel) {
            paint(leds::Rgb{});
            return true;
        } else if (key == 'f' || key == 'F') {
            fill();
            return true;
        } else if (key == ' ') {
            set_on(!on_);
            return true;
        } else {
            return false;
        }
        draw_cells();
        return true;
    }

    // Paint the LED under the cursor, then move on to the next one.
    void paint(leds::Rgb c) {
        if (page_kind_ != Page::Paint) return;
        s_.pixels[size_t(cursor_)] = c;
        if (cursor_ < s_.count - 1) ++cursor_;
        painted();
    }

    void fill() {
        if (page_kind_ != Page::Paint) return;
        leds::Rgb c = s_.pixels[size_t(cursor_)];
        for (auto& p : s_.pixels) p = c;
        painted();
    }

    void painted() {
        effect_ = leds::Effect::Pixels;
        changed();
        draw_cells();
    }

    // The LEDs as squares, scrolled so the cursor shows, with its number.
    void draw_cells() {
        lv_obj_clean(cells_box_);
        constexpr int kCell = 22, kPitch = 26;
        int fit = (kScreenW - 16) / kPitch;
        int first = std::clamp(cursor_ - fit / 2, 0, std::max(0, s_.count - fit));
        int shown = std::min(fit, s_.count - first);
        int x0 = (kScreenW - shown * kPitch) / 2;
        for (int i = 0; i < shown; ++i) {
            int led = first + i;
            leds::Rgb px = s_.pixels[size_t(led)];
            lv_obj_t* d = lv_obj_create(cells_box_);
            lv_obj_remove_style_all(d);
            lv_obj_set_size(d, kCell, kCell);
            lv_obj_set_pos(d, x0 + i * kPitch + 2, 4);
            lv_obj_set_style_radius(d, 4, 0);
            lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(d, lv_color_make(px.r, px.g, px.b), 0);
            bool here = led == cursor_;
            lv_obj_set_style_border_width(d, here ? 3 : 1, 0);
            lv_obj_set_style_border_color(d, c(here ? kText : kSurface2), 0);
        }
        leds::Rgb at = s_.pixels[size_t(cursor_)];
        std::string info = fmt("LED %d of %d   ", cursor_ + 1, s_.count) +
                           (at == leds::Rgb{} ? std::string("off") : "#" + leds::hex(at));
        if (first > 0) info = "< " + info;
        if (first + shown < s_.count) info += "   >";
        lv_label_set_text(paint_info_, info.c_str());
    }

    // ---- Scenes: whole looks saved by name ---------------------------------
    void show_scenes() {
        list_page(Page::Scenes, {{"Use", 0, "Enter", nullptr},
                                 {"Delete", 'd', "Del", [this] { ask_delete_scene(); }, !scenes_.empty()}});
        list_.add(LV_SYMBOL_SAVE, "Save this look as a scene", "", [this] {
            prompt(Prompt::SceneName, "Name the scene", "Evening", "", "Saving one with the same name replaces it",
                   "Save");
        });
        for (size_t i = 0; i < scenes_.size(); ++i) {
            leds::Settings t;
            leds::apply_line(scenes_[i].second, &t);
            list_.add(LV_SYMBOL_IMAGE, scenes_[i].first, effect_title(t.effect), [this, i] { use_scene(i); });
        }
        list_.set_empty_text("No scenes match");
        finish_list_page(scenes_.empty() ? 0 : 1);
    }

    void use_scene(size_t i) {
        if (i >= scenes_.size()) return;
        leds::Settings t = wanted();
        if (!leds::apply_line(scenes_[i].second, &t).empty()) return;
        take_look(t);
        on_ = true;
        save();
        push();
        shell_toast("Scene: " + scenes_[i].first);
        show_strip();
    }

    void ask_delete_scene() {
        int row = list_.focused();   // row 0 is "Save..."
        if (row < 1 || size_t(row - 1) >= scenes_.size()) return;
        std::string name = scenes_[size_t(row - 1)].first;
        shell_confirm("Delete " + name + "?", "The strip keeps what it's showing.", "Delete", [this, name] {
            scenes_.erase(std::remove_if(scenes_.begin(), scenes_.end(),
                                         [&](auto& s) { return s.first == name; }),
                          scenes_.end());
            save_scenes();
            show_scenes();
        });
    }

    void load_scenes() {
        scenes_.clear();
        std::ifstream f(scenes_path());
        std::string l;
        while (std::getline(f, l)) {
            size_t tab = l.find('\t');
            if (tab == std::string::npos || tab == 0) continue;
            scenes_.push_back({l.substr(0, tab), l.substr(tab + 1)});
        }
    }

    void save_scenes() {
        std::string p = scenes_path();
        std::ofstream f(p + ".new");
        for (auto& s : scenes_) f << s.first << '\t' << s.second << '\n';
        f.close();
        if (f) std::rename((p + ".new").c_str(), p.c_str());
    }

    // ---- Timers ------------------------------------------------------------
    // Kept by the strip service, so they work with the app closed.
    void show_timers() {
        list_page(Page::Timers, {{"Change", 0, "Enter", nullptr}});
        std::vector<std::string> names;
        for (int m : kTimerMin) {
            names.push_back(m == 0 ? std::string("Never") : m < 60 ? fmt("%d min", m)
                                 : m % 60 ? fmt("%d h %d min", m / 60, m % 60) : fmt("%d h", m / 60));
        }
        list_.add_choice(LV_SYMBOL_BELL, "Turn off after", names, timer_choice_, [this](int i) {
            timer_choice_ = i;
            if (kTimerMin[i] && !on_) set_on(true);   // first: the service drops a timer for a dark strip
            client_.send_line(kTimerMin[i] ? fmt("set timer=%dm", kTimerMin[i]) : "set timer=off");
        });
        names.clear();
        names.push_back("Never");
        for (int m = 0; m < 24 * 60; m += kSlotMin) names.push_back(leds::hhmm(m));
        list_.add_choice(LV_SYMBOL_BELL, "Turn on every day at", names, slot_index(on_at_), [this](int i) {
            on_at_ = i == 0 ? -1 : (i - 1) * kSlotMin;
            client_.send_line("set on_at=" + (on_at_ < 0 ? std::string("off") : leds::hhmm(on_at_)));
        });
        list_.add_choice(LV_SYMBOL_BELL, "Turn off every day at", names, slot_index(off_at_), [this](int i) {
            off_at_ = i == 0 ? -1 : (i - 1) * kSlotMin;
            client_.send_line("set off_at=" + (off_at_ < 0 ? std::string("off") : leds::hhmm(off_at_)));
        });
        finish_list_page(0);
        lv_obj_t* note = label(page_, "It turns on with the look it had last.", &zs_font_12, kMuted);
        lv_obj_set_pos(note, 8, kBodyH - 32);
    }

    static int slot_index(int minutes) { return minutes < 0 ? 0 : minutes / kSlotMin + 1; }

    std::string timers_summary() const {
        std::string t;
        if (timer_left_ > 0) t = fmt("off in %d min", (timer_left_ + 59) / 60);
        auto add = [&](const std::string& w) { t += (t.empty() ? "" : ", ") + w; };
        if (on_at_ >= 0) add("on " + leds::hhmm(on_at_));
        if (off_at_ >= 0) add("off " + leds::hhmm(off_at_));
        return t.empty() ? "None" : t;
    }

    // ---- A line of text typed in ------------------------------------------
    void prompt(Prompt p, const char* title, const char* placeholder, const std::string& initial,
                const char* help, const char* ok) {
        prompt_back_ = page_kind_;
        clear();
        page_kind_ = Page::Prompt;
        prompt_ = p;
        submitted_ = false;
        page_ = make_page();
        kit::input_screen(page_, group, title, placeholder, initial, [this](const std::string& t) {
            typed_ = t;
            submitted_ = true;
        }, help, ok);
    }

    void back_from_prompt() {
        if (prompt_back_ == Page::Mix) show_mix();
        else if (prompt_back_ == Page::Scenes) show_scenes();
        else show_strip();
    }

    void on_typed(Prompt p, std::string t) {
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
        while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(0, 1);
        if (p == Prompt::Hex1 || p == Prompt::Hex2) {
            int k = p == Prompt::Hex1 ? 0 : 1;
            leds::Rgb c;
            if (!leds::parse_hex(t, &c)) {
                shell_toast("Type 6 hex digits, like ff8000");
                prompt_ = p;   // stay on the box
                prompt(p, k == 0 ? "Your colour" : "Your colour 2", "ff8000", t,
                       "6 hex digits: red, green, blue (ff0000 is red)", "Use");
                prompt_back_ = Page::Mix;
                return;
            }
            custom_[k] = c;
            show_mix();
            use_custom(k);
            return;
        }
        if (p == Prompt::SceneName) {
            for (char& ch : t)
                if (ch == '\t' || ch == '\n') ch = ' ';
            if (!t.empty()) {
                leds::Settings w = wanted();
                w.effect = effect_;
                std::string line = leds::to_line(w);   // with the painted LEDs, for Painted
                bool found = false;
                for (auto& s : scenes_)
                    if (s.first == t) {
                        s.second = line;
                        found = true;
                    }
                if (!found) scenes_.push_back({t, line});
                save_scenes();
                shell_toast("Saved " + t);
            }
            show_scenes();
        }
    }

    // ---- The preview ---------------------------------------------------------
    // The strip on screen: one dot per LED.
    void draw_dots() {
        lv_obj_clean(dots_box_);
        int n = std::min(s_.count, kPreviewMax);
        int pitch = std::min(16, (kScreenW - 16) / n);
        int size = std::max(4, pitch - 3);
        int x0 = (kScreenW - pitch * n) / 2;
        dots_.clear();
        for (int i = 0; i < n; ++i) {
            lv_obj_t* d = lv_obj_create(dots_box_);
            lv_obj_remove_style_all(d);
            lv_obj_set_size(d, size, size);
            lv_obj_set_pos(d, x0 + i * pitch + (pitch - size) / 2, 4 + (14 - size) / 2);
            lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(d, 1, 0);
            lv_obj_set_style_border_color(d, c(kSurface2), 0);
            dots_.push_back(d);
        }
        animate();
    }

    void clear() {
        if (page_kind_ == Page::Strip) strip_focus_ = list_.focused();
        if (page_kind_ == Page::Mix) mix_focus_ = list_.focused();
        if (timer_) lv_timer_delete(timer_);
        timer_ = nullptr;
        if (group) lv_group_remove_all_objs(group);
        if (page_) lv_obj_delete(page_);
        list_.reset();
        page_ = dots_box_ = status_ = cells_box_ = paint_info_ = nullptr;
        dots_.clear();
    }

    void animate() {
        // The preview at full brightness (dim LEDs are bright to the eye; a
        // dim dot on the LCD would just look off), but black when off.
        leds::Settings w = wanted();
        w.brightness = 100;
        leds::render(w, lv_tick_get(), &px_);
        for (size_t i = 0; i < dots_.size() && i < px_.size(); ++i) {
            auto p = px_[i];
            lv_obj_set_style_bg_color(dots_[i], lv_color_make(p.r, p.g, p.b), 0);
        }
    }

    // ---- The look --------------------------------------------------------------
    void set_effect(leds::Effect e) {
        effect_ = e;
        if (e == leds::Effect::Pixels && s_.pixels.empty()) s_.pixels.assign(size_t(s_.count), custom_[0]);
        changed();
    }

    // A look was changed: that turns the lights on, so you see what you chose.
    void changed() {
        on_ = true;   // the service switches the Grove port's 5 V on
        save();
        show_lights();
        show_mix_value();
        push();
    }

    void set_on(bool on) {
        on_ = on;
        show_lights();
        push();
        // The 5 V stays on for the mesh, a GPS track or a Scroll in the cap's port.
        if (!on && !hal().mesh().running && !track_state().recording && !scroll_on_cap()) hal().set_ext_power(false);
    }

    // The Scroll in use in the LoRa cap's Grove port (which needs the cap's 5 V).
    bool scroll_on_cap() const {
        controls::Settings t;
        std::string line;
        std::getline(std::ifstream(kInputdState), line);
        return controls::apply_line(line, &t).empty() && t.scroll && t.scroll_port == controls::Port::Cap;
    }

    leds::Rgb color1() const { return color_ < kNColors ? rgb(kColors[color_].rgb) : custom_[0]; }
    leds::Rgb color2() const {
        if (color2_ <= 0) return {};
        return color2_ <= kNColors ? rgb(kColors[color2_ - 1].rgb) : custom_[1];
    }

    // What to send: the strip's settings, with the effect off while it's off.
    leds::Settings wanted() const {
        leds::Settings w = s_;
        w.effect = on_ ? effect_ : leds::Effect::Off;
        w.color = color1();
        w.color2 = color2();
        return w;
    }

    void push() {
        leds::Settings w = wanted();
        client_.send_line(w.effect == leds::Effect::Off ? "off" : "set " + leds::to_line(w));
        last_push_ = lv_tick_get();
    }

    // Take on a look from outside (a scene, or what the strip already shows).
    void take_look(const leds::Settings& t) {
        if (t.effect != leds::Effect::Off) effect_ = t.effect;
        s_.brightness = t.brightness;
        s_.speed = t.speed;
        s_.count = t.count;
        if (!t.pixels.empty()) s_.pixels = t.pixels;
        color_ = kNColors;
        for (int i = 0; i < kNColors; ++i)
            if (kColors[i].rgb == packed(t.color)) color_ = i;
        if (color_ == kNColors) custom_[0] = t.color;
        if (t.color2 == leds::Rgb{}) {
            color2_ = 0;
        } else {
            color2_ = kNColors + 1;
            for (int i = 0; i < kNColors; ++i)
                if (kColors[i].rgb == packed(t.color2)) color2_ = i + 1;
            if (color2_ == kNColors + 1) custom_[1] = t.color2;
        }
    }

    void show_lights() {
        if (page_kind_ != Page::Strip) return;
        list_.set_value(lights_row_, on_ ? "On" : "Off");
        list_.set_value_color(lights_row_, on_ ? kGood : kMuted);
    }

    void show_mix_value() {
        if (page_kind_ != Page::Strip) return;
        list_.set_value(mix_row_, "#" + leds::hex(custom_[0]) + " #" + leds::hex(custom_[1]));
    }

    // ---- The service's replies -----------------------------------------
    void on_reply(const std::string& r) {
        if (r.rfind("error ", 0) == 0) {
            reply_error_ = r.substr(6);
            return;
        }
        if (r.rfind("ok ", 0) != 0) return;
        reply_error_.clear();
        std::string body = r.substr(3);
        size_t hw = body.find(" hardware=");
        std::string settings = body.substr(0, hw);
        hardware_ = hw == std::string::npos ? "" : body.substr(hw + 10, body.find(' ', hw + 10) - hw - 10);
        size_t e = body.find(" error=");
        hw_error_ = e == std::string::npos ? "" : body.substr(e + 7);
        leds::Settings now = s_;
        now.pixels.clear();
        if (!leds::apply_line(settings, &now).empty()) return;

        // The timers, as the service keeps them.
        std::string before = timers_summary();
        timer_left_ = now.timer;
        if (timer_left_ == 0) timer_choice_ = 0;
        on_at_ = now.on_at;
        off_at_ = now.off_at;
        if (page_kind_ == Page::Strip && timers_summary() != before) list_.set_value(timers_row_, timers_summary());

        bool lit = now.effect != leds::Effect::Off;
        if (adopt_) {
            adopt_ = false;
            if (lit) {
                // The strip is already lit (by us earlier, a script or a timer): show that.
                on_ = true;
                take_look(now);
                if (page_kind_ == Page::Strip) show_strip();   // every row shows it
                return;
            }
        }
        if (lit != on_ && settled()) {
            // A timer (or a script) turned it on or off.
            on_ = lit;
            if (lit) take_look(now);
            if (page_kind_ == Page::Strip) show_strip();
        }
    }

    // No change of ours is still on its way to the service (its reply would
    // show the old state): replies only count once the keys have been still.
    bool settled() const { return lv_tick_elaps(last_push_) > 1500; }

    void update_status() {
        if (!status_) return;
        std::string text;
        uint32_t color = kMuted;
        if (!client_.connected()) {
#if ZS_BACKEND_DEVICE
            text = "Strip service isn't running (is the Grove app installed?)";
            color = kWarn;
#else
            text = "Simulator: the preview only";
#endif
        } else if (!reply_error_.empty()) {
            text = reply_error_;
            color = kBad;
        } else if (hardware_ == "error") {
            text = "Strip: " + hw_error_;
            color = kBad;
        } else if (hardware_ == "on" && on_) {
            text = timer_left_ > 0 ? fmt("Lit. Off in %d min.", (timer_left_ + 59) / 60)
                                   : "Lit. It stays lit after you leave the app.";
            color = kGood;
        } else {
            text = on_ ? "Starting the strip..." : on_at_ >= 0 ? "Off. On at " + leds::hhmm(on_at_) + "." : "Off";
        }
        if (text != status_text_) {
            status_text_ = text;
            lv_label_set_text(status_, text.c_str());
            lv_obj_set_style_text_color(status_, c(color), 0);
        }
    }

    // ---- Saved between visits (~/.config/zeroos/settings.conf) -----------
    void load() {
        leds::effect_from_name(prefs::get_str("grove.effect", "rainbow"), &effect_);
        if (effect_ == leds::Effect::Off) effect_ = leds::Effect::Rainbow;
        color_ = std::clamp(prefs::get_int("grove.color", 1), 0, kNColors);
        color2_ = std::clamp(prefs::get_int("grove.color2", 6), 0, kNColors + 1);   // Blue
        leds::parse_hex(prefs::get_str("grove.custom", "ff8000"), &custom_[0]);
        leds::parse_hex(prefs::get_str("grove.custom2", "0040ff"), &custom_[1]);
        s_.brightness = std::clamp(prefs::get_int("grove.brightness", 10), 1, 100);
        s_.speed = std::clamp(prefs::get_int("grove.speed", 5), 1, leds::kMaxSpeed);
        s_.count = std::clamp(prefs::get_int("grove.count", 15), 1, leds::kMaxLeds);
        leds::Settings t;
        if (leds::apply_line("pixels=" + prefs::get_str("grove.pixels", ""), &t).empty()) s_.pixels = t.pixels;
        if (effect_ == leds::Effect::Pixels && s_.pixels.empty()) effect_ = leds::Effect::Rainbow;
    }
    void save() {
        prefs::set_str("grove.effect", leds::effect_name(effect_));
        prefs::set_int("grove.color", color_);
        prefs::set_int("grove.color2", color2_);
        prefs::set_str("grove.custom", leds::hex(custom_[0]));
        prefs::set_str("grove.custom2", leds::hex(custom_[1]));
        prefs::set_int("grove.brightness", s_.brightness);
        prefs::set_int("grove.speed", s_.speed);
        prefs::set_int("grove.count", s_.count);
        std::string px;
        for (size_t i = 0; i < s_.pixels.size(); ++i) px += (i ? "," : "") + leds::hex(s_.pixels[i]);
        prefs::set_str("grove.pixels", px);
    }

    lv_obj_t* root_ = nullptr;
    lv_obj_t* page_ = nullptr;
    lv_obj_t* status_ = nullptr;
    lv_obj_t* dots_box_ = nullptr;
    lv_obj_t* cells_box_ = nullptr;
    lv_obj_t* paint_info_ = nullptr;
    ListView list_;
    Page page_kind_ = Page::Devices;
    int lights_row_ = 0, mix_row_ = 0, timers_row_ = 0, hex_row_[2] = {0, 0};
    int strip_focus_ = -1, mix_focus_ = 0, cursor_ = 0;
    std::vector<lv_obj_t*> dots_;
    lv_timer_t* timer_ = nullptr;

    leds::Settings s_;
    leds::Effect effect_ = leds::Effect::Rainbow;
    int color_ = 1;    // kColors, or kNColors: your colour
    int color2_ = 6;   // 0 off, 1..kNColors kColors, kNColors + 1: your colour 2
    leds::Rgb custom_[2] = {{255, 128, 0}, {0, 64, 255}};
    bool on_ = false;
    std::vector<leds::Rgb> px_;
    std::vector<std::pair<std::string, std::string>> scenes_;   // name, settings line

    int timer_left_ = 0, timer_choice_ = 0, on_at_ = -1, off_at_ = -1;

    Prompt prompt_ = Prompt::None;
    Page prompt_back_ = Page::Strip;
    std::string typed_;
    bool submitted_ = false;

    LeddClient client_{kLeddSocket};
    bool adopt_ = false;

    LeddClient inputd_{kInputdSocket};
    controls::Settings controls_;   // as the service last said, or as we last set them
    bool controls_adopt_ = false;
    std::string controls_status_;   // the status line's words from scroll_unit= on
    uint32_t last_controls_poll_ = 0, last_controls_push_ = 0;
    uint32_t last_poll_ = 0, last_push_ = 0;
    std::string hardware_, hw_error_, reply_error_, status_text_;
};
}  // namespace

std::unique_ptr<App> make_grove_app() { return std::make_unique<GroveApp>(); }

}  // namespace zs
