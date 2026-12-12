// Pwnagotchi: the Wi-Fi "tamagotchi" (jayofelony/pwnagotchi, its noai
// branch: no learning model, the same face and hunt) run on the Cardputer Zero. It hunts WPA handshakes
// over the air, which needs a Wi-Fi interface in monitor mode. The Cardputer's
// built-in radio (brcmfmac) can't do monitor mode, so Pwnagotchi here needs a
// USB Wi-Fi adapter whose chipset supports monitor mode and injection
// (Atheros AR9271, MediaTek MT7612U/MT7601U, Ralink RT2800 - all have kernel
// drivers in ZeroOS). See README.md.
//
// Like Bjorn and Ragnar, the real work is a background service (pwnagotchi) and
// its web UI; this screen is a control panel over it, and can mirror its
// e-paper face onto the LCD. Pwnagotchi serves that face as a PNG at
// http://127.0.0.1:8080/ui (ui.web, auth off here), which is what EinkView
// fetches.
//
//   No adapter -> asks for a monitor-mode USB Wi-Fi adapter
//   Off        -> Turn on (asks first: it transmits)
//   Starting   -> the service is coming up
//   Running    -> Show on screen (the face, on this device), Dashboard,
//                 On monitor (Dock), Allow network / Block network,
//                 Turn off.
//
// Only use it on networks you own or are allowed to test. See README.md.
#include "apps/common.h"
#include "ui/list_view.h"
#include "ui/power.h"
#include "apps/kit/look.h"
#include "apps/kit/eink_view.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace zs {
namespace {
using namespace theme;
constexpr int kPort = 8080;

bool simulated() {
    static int s = -1;
    if (s < 0) s = hal().system().simulated ? 1 : 0;
    return s == 1;
}
// systemctl on a real device; true on exit 0. Start and stop go in with
// --no-block: systemctl then only queues the job and returns at once, and the
// once-a-second poll() shows the result (waiting here held up the screen
// until ZeroShell missed its watchdog, seen with Ragnar on a device).
bool sysctl(const char* verb, const char* unit) {
    std::string cmd = std::string("systemctl ") + verb + " " + unit + " >/dev/null 2>&1";
    return std::system(cmd.c_str()) == 0;
}
// A monitor-mode adapter shows up as a wireless interface other than the
// built-in wlan0 (the service's helper puts it in monitor mode). True if one
// is plugged in.
bool adapter_present() {
    if (simulated()) return true;
    return std::system("ls /sys/class/net 2>/dev/null | grep -qE '^wlan[1-9]'") == 0;
}

class PwnagotchiApp : public App {
public:
    void build(lv_obj_t* root) override {
        root_ = root;
        poll();
        rebuild();
    }

    void tick() override {
        if (viewing_) { blit_frame(); return; }
        if (dirty_) { dirty_ = false; rebuild(); return; }
        if (++n_ % 10) return;   // about once a second
        std::string was = sig_;
        poll();
        if (sig_ != was) rebuild();
    }

    bool on_key(uint32_t key) override {
        if (viewing_) {
            if (key == LV_KEY_ESC) leave_view();
            return true;
        }
        return list_.key(key);
    }

    bool on_back() override {
        if (viewing_) { leave_view(); return true; }
        return false;
    }

private:
    struct Status { bool running = false, failed = false, lan = false, adapter = false; std::string ip; };

    void poll() {
        if (simulated()) {
            st_.running = sim_running_;
            st_.failed = false;
            st_.lan = sim_lan_;
            st_.adapter = true;
            st_.ip = sim_running_ ? "192.168.1.42" : "";
        } else {
            st_.adapter = adapter_present();
            st_.running = sysctl("is-active --quiet", "pwnagotchi.service");
            st_.failed = !st_.running && sysctl("is-failed --quiet", "pwnagotchi.service");
            st_.lan = st_.running && sysctl("is-active --quiet", "zeroos-pwnagotchi-lan.service");
            st_.ip = st_.running ? hal().net().ip : std::string();
        }
        if (st_.running || st_.failed) starting_ = false;
        sig_ = std::to_string(st_.running) + std::to_string(st_.failed) + std::to_string(st_.lan) +
               std::to_string(st_.adapter) + std::to_string(starting_) + st_.ip;
    }

    std::string local_url() const { return fmt("http://localhost:%d", kPort); }
    std::string lan_url() const {
        return st_.ip.empty() ? std::string() : fmt("http://%s:%d", st_.ip.c_str(), kPort);
    }

    void start() {
        shell_confirm("Start Pwnagotchi?",
                      "It puts your USB adapter in monitor mode and transmits (deauth) to catch "
                      "Wi-Fi handshakes. Only on networks you own or are allowed to test.",
                      "Start", [this] {
            starting_ = true;
            if (simulated()) {
                sim_running_ = true;
            } else if (!sysctl("start --no-block", "pwnagotchi.service")) {
                starting_ = false;
                shell_toast("Couldn't start. See journalctl -u pwnagotchi");
            }
            if (starting_) shell_toast("Starting Pwnagotchi...");
            dirty_ = true;
        });
    }

    void stop() {
        if (simulated()) { sim_running_ = false; sim_lan_ = false; }
        else sysctl("stop --no-block", "pwnagotchi.service");
        starting_ = false;
        shell_toast("Pwnagotchi off");
        dirty_ = true;
    }

    void set_lan(bool on) {
        if (simulated()) {
            sim_lan_ = on;
        } else if (!sysctl(on ? "start --no-block" : "stop --no-block", "zeroos-pwnagotchi-lan.service")) {
            shell_toast("Couldn't change it. Update ZeroOS and try again");
            return;
        }
        shell_toast(on ? "The dashboard is open on this network"
                       : "Only this device and Tailscale can reach the dashboard");
        dirty_ = true;
    }

    void open_dashboard() {
        if (!st_.running) { shell_toast("Turn Pwnagotchi on first"); return; }
        if (!app_find("browser")) { shell_toast("Needs the Browser app: get it from Apps"); return; }
        shell_open_app("browser", local_url());
    }

    void open_on_monitor() {
        if (!st_.running) { shell_toast("Turn Pwnagotchi on first"); return; }
        if (!power().docked()) { shell_toast("Needs Dock mode (a monitor)"); return; }
        hal().dock_open("browser", local_url());
        shell_toast("Opening the dashboard on the monitor");
    }

    // ---- The e-paper face, mirrored on the LCD (as Bjorn/Ragnar).
    void enter_view() {
        if (!st_.running) { shell_toast("Turn Pwnagotchi on first"); return; }
        viewing_ = true;
        lv_obj_clean(root_);
        if (group) lv_group_remove_all_objs(group);
        shell_set_actions({});
        lv_obj_set_style_bg_color(root_, c(0xffffff), 0);
        lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
        img_ = lv_image_create(root_);
        lv_obj_set_pos(img_, 0, 0);
        hint_ = label(root_, "Waking the screen...", &zs_font_12, kMuted);
        lv_obj_center(hint_);
        foot_ = lv_obj_create(root_);
        lv_obj_remove_style_all(foot_);
        lv_obj_set_size(foot_, kScreenW, 15);
        lv_obj_align(foot_, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(foot_, c(0x000000), 0);
        lv_obj_set_style_bg_opa(foot_, LV_OPA_COVER, 0);
        std::string where = st_.ip.empty() ? std::string("localhost") : st_.ip;
        lv_obj_t* u = label(foot_, fmt(LV_SYMBOL_WIFI " http://%s:%d", where.c_str(), kPort).c_str(),
                            &zs_font_12, 0xffffff);
        lv_obj_align(u, LV_ALIGN_LEFT_MID, 3, 0);
        lv_obj_t* esc = label(foot_, LV_SYMBOL_LEFT " Esc", &zs_font_12, 0xcccccc);
        lv_obj_align(esc, LV_ALIGN_RIGHT_MID, -3, 0);
        lv_obj_move_foreground(foot_);
        // Pwnagotchi renders its face landscape already, so EinkView shows it
        // as-is; its region split is a no-op on a frame with no e-paper panels.
        eink_.start(fmt("http://127.0.0.1:%d/ui", kPort));
    }

    void leave_view() {
        eink_.stop();
        viewing_ = false;
        img_ = hint_ = foot_ = nullptr;
        lv_obj_set_style_bg_opa(root_, LV_OPA_TRANSP, 0);
        dirty_ = true;
    }

    void blit_frame() {
        int w = 0, h = 0;
        if (!eink_.take_frame(fbuf_, w, h) || w <= 0 || h <= 0) return;
        if (hint_) { lv_obj_delete(hint_); hint_ = nullptr; }
        dsc_ = {};
        dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
        dsc_.header.cf = LV_COLOR_FORMAT_RGB565;
        dsc_.header.w = uint32_t(w);
        dsc_.header.h = uint32_t(h);
        dsc_.header.stride = uint32_t(w * 2);
        dsc_.data = reinterpret_cast<const uint8_t*>(fbuf_.data());
        dsc_.data_size = uint32_t(size_t(w) * size_t(h) * 2);
        lv_image_set_src(img_, &dsc_);
        lv_obj_set_pos(img_, 0, 0);
        lv_obj_invalidate(img_);
    }

    void rebuild() {
        lv_obj_clean(root_);
        list_.reset();
        if (group) lv_group_remove_all_objs(group);
        shell_set_actions({{"Select", 0, "Enter", nullptr}});

        lv_obj_t* panel = lv_obj_create(root_);
        style_panel(panel);
        lv_obj_set_pos(panel, 6, 4);
        lv_obj_set_size(panel, 150, kBodyH - 8);
        lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(panel, 3, 0);

        std::string url = lan_url();
        if (st_.running && st_.lan && !url.empty()) {
            lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_t* qr = lv_qrcode_create(panel);
            lv_qrcode_set_size(qr, 92);
            lv_qrcode_set_dark_color(qr, c(0x000000));
            lv_qrcode_set_light_color(qr, c(0xffffff));
            lv_qrcode_update(qr, url.c_str(), uint32_t(url.size()));
            lv_obj_set_style_border_color(qr, c(0xffffff), 0);
            lv_obj_set_style_border_width(qr, 4, 0);
            label(panel, "Scan for the dashboard", &zs_font_12, kText);
            lv_obj_t* uu = label(panel, url.c_str(), &zs_font_12, kMuted);
            lv_label_set_long_mode(uu, LV_LABEL_LONG_DOT);
            lv_obj_set_width(uu, 136);
        } else {
            lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
            const char* head = !st_.adapter  ? "No Wi-Fi adapter"
                               : st_.failed   ? "Stopped with an error"
                               : st_.running  ? LV_SYMBOL_OK " Running"
                               : starting_    ? "Starting..."
                                              : "Pwnagotchi off";
            label(panel, head, &zs_font_16, st_.failed ? kBad : st_.running ? kGood : kText);
            const char* hint =
                !st_.adapter  ? "Plug in a USB Wi-Fi adapter that does monitor mode (Atheros AR9271, MediaTek MT7612U...). The built-in radio can't. See the README."
                : st_.failed  ? "It stopped soon after starting. Check journalctl -u pwnagotchi; bettercap or the adapter may be missing (see the README)."
                : st_.running ? "The face is at http://localhost:8080, and on your Tailscale network. Allow network to reach it from other devices here."
                : starting_   ? "Bringing up the service, bettercap and the web face..."
                              : "A Wi-Fi handshake hunter with a face. Turn it on, then watch it on the screen. Only on networks you own or may test.";
            lv_obj_t* h = label(panel, hint, &zs_font_12, kMuted);
            lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
            lv_obj_set_width(h, 136);
        }

        list_.build(root_, 162, 4, 152, kBodyH - 8);
        if (!st_.adapter && !st_.running && !starting_) {
            list_.add(LV_SYMBOL_REFRESH, "Check again", "", [this] { dirty_ = true; });
        } else if (!st_.running && !starting_) {
            list_.add(LV_SYMBOL_POWER, "Turn on", "", [this] { start(); });
        } else {
            list_.add(LV_SYMBOL_POWER, "Turn off", "", [this] { stop(); });
        }
        if (st_.running) {
            list_.add(LV_SYMBOL_EYE_OPEN, "Show on screen", "", [this] { enter_view(); });
            list_.add(LV_SYMBOL_HOME, "Dashboard", "", [this] { open_dashboard(); });
            list_.add(LV_SYMBOL_IMAGE, "On monitor", "", [this] { open_on_monitor(); });
            if (st_.lan)
                list_.add(LV_SYMBOL_CLOSE, "Block network", "", [this] { set_lan(false); });
            else
                list_.add(LV_SYMBOL_WIFI, "Allow network", "", [this] { set_lan(true); });
        }
        list_.finish();
    }

    lv_obj_t* root_ = nullptr;
    ListView list_;
    Status st_;
    std::string sig_;
    bool starting_ = false, dirty_ = false;
    bool sim_running_ = false, sim_lan_ = false;
    int n_ = 0;

    // Live e-paper mirror.
    bool viewing_ = false;
    lv_obj_t* img_ = nullptr;
    lv_obj_t* hint_ = nullptr;
    lv_obj_t* foot_ = nullptr;
    kit::EinkView eink_;
    std::vector<uint16_t> fbuf_;
    lv_image_dsc_t dsc_{};
};
}  // namespace

std::unique_ptr<App> make_pwnagotchi_app() { return std::make_unique<PwnagotchiApp>(); }

}  // namespace zs
