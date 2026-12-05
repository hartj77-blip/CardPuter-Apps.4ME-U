// Pi-hole (README.md): network-wide ad blocking. Pi-hole's FTL answers the
// network's DNS and drops the names of ad and tracking servers; this is its
// control panel on the Cardputer.
//
//   Ethernet / Wi-Fi   turn Pi-hole on, answering on that network, or off
//   Blocking           pause it for a while, or block again
//   Web admin          its address (and a QR code) and the password
//   Blocklists         how many names are blocked; download them again
//
// The work is done as root by zeroos-pihole@<what>.service and
// zeroos-pihole-gravity.service (files/zeroos-pihole). The numbers come from
// "zeroos-pihole status", on a worker thread, so the screen never waits. The
// simulator gets a pretend Pi-hole.
#include <cstdio>
#include <ctime>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "apps/common.h"
#include "ui/list_view.h"
#include "apps/kit/look.h"
#include "apps/pihole/status.h"

namespace zs {
namespace {
using namespace theme;
using pihole::Status;

constexpr int kListW = 150;
const char* kHelper = "/usr/lib/zeroos/pihole";

std::string run_cmd(const std::string& cmd) {
    std::string outp;
    if (FILE* p = popen(cmd.c_str(), "r")) {
        char buf[512];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, p)) > 0) outp.append(buf, n);
        if (pclose(p) != 0 && outp.empty()) outp = "\x01";   // failed with nothing to say
    }
    return outp;
}

// A command on a worker thread. The result waits in shared state, so an app
// that closed meanwhile is never touched.
struct Job {
    std::mutex m;
    bool done = false;
    std::string out;
};

std::shared_ptr<Job> spawn(const std::string& cmd) {
    auto job = std::make_shared<Job>();
    auto work = [job, cmd] {
        std::string o = run_cmd(cmd);
        std::lock_guard<std::mutex> l(job->m);
        job->out = std::move(o);
        job->done = true;
    };
#ifdef __EMSCRIPTEN__
    work();
#else
    std::thread(work).detach();
#endif
    return job;
}

bool take(std::shared_ptr<Job>& job, std::string& out) {
    if (!job) return false;
    std::lock_guard<std::mutex> l(job->m);
    if (!job->done) return false;
    out = std::move(job->out);
    job.reset();
    return true;
}

const char* mode_name(const std::string& m) { return m == "wifi" ? "Wi-Fi" : "Ethernet"; }

class PiholeApp : public App {
public:
    void build(lv_obj_t* root) override {
        root_ = root;
        sim_ = hal().system().simulated;
        panel_ = lv_obj_create(root);
        style_panel(panel_);
        lv_obj_set_pos(panel_, kListW + 8, 4);
        lv_obj_set_size(panel_, kScreenW - kListW - 14, kBodyH - 8);
        lv_obj_remove_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
        head_ = label(panel_, "", &zs_font_14, kText);
        lv_obj_set_width(head_, kScreenW - kListW - 26);
        lv_label_set_long_mode(head_, LV_LABEL_LONG_WRAP);
        body_ = label(panel_, "", &zs_font_12, kMuted);
        lv_obj_set_width(body_, kScreenW - kListW - 26);
        lv_label_set_long_mode(body_, LV_LABEL_LONG_WRAP);
        qr_ = lv_qrcode_create(panel_);
        lv_qrcode_set_size(qr_, 60);
        lv_qrcode_set_dark_color(qr_, c(0x000000));
        lv_qrcode_set_light_color(qr_, c(0xffffff));
        lv_obj_add_flag(qr_, LV_OBJ_FLAG_HIDDEN);
        if (sim_) sim_on_clock_.start = lv_tick_get() - 5000;   // already on: the numbers show
        poll();
        if (sim_) st_ = sim_status();
        rebuild(0);
    }

    bool on_key(uint32_t key) override {
        bool used = list_.key(key);
        show_panel(focused());   // the focus may have moved
        return used;
    }

    void tick() override {
        ++n_;
        std::string out;
        if (take(status_job_, out)) {
            if (out != "\x01" && !out.empty()) apply(pihole::parse_status(out));
        }
        if (take(action_job_, out)) {
            if (out == "\x01") shell_toast("That didn't work: see Pi-hole's README");
            n_ = 0;
            poll();
        }
        // Every 3 seconds; every second while something is changing.
        bool busy = !pending_.empty() || st_.state == "starting" || st_.gravity == "running";
        if (n_ % (busy ? 10 : 30) == 0) poll();
        if (sim_ && n_ % 10 == 0) apply(sim_status());
        if (dirty_) {
            dirty_ = false;
            rebuild(focused());
        }
    }

private:
    enum class Row { Ethernet, Wifi, Blocking, Admin, Lists };

    // ---- What Pi-hole is doing ---------------------------------------------

    void poll() {
        if (sim_ || status_job_) return;
        status_job_ = spawn(std::string(kHelper) + " status 2>/dev/null");
    }

    void apply(const Status& s) {
        std::string before = signature();
        st_ = s;
        if (!pending_.empty() && (pending_ == st_.mode || (pending_ == "off" && st_.mode == "off") ||
                                  pending_clock_.ms() > 60000))
            pending_.clear();
        if (signature() != before) dirty_ = true;
        else show_panel(focused());   // the numbers
    }

    std::string signature() const {
        return st_.mode + "|" + st_.state + "|" + st_.error + "|" + pending_ + "|" + st_.blocking + "|" +
               (st_.timer >= 0 ? "t" : "") + "|" + st_.gravity + "|" + st_.api + "|" +
               std::to_string(st_.domains > 0) + "|" + st_.router;
    }

    bool on() const { return st_.mode != "off" && st_.state == "on"; }

    // ---- Actions -----------------------------------------------------------

    void start(const std::string& what) {
        if (sim_) {
            sim_action(what);
            return;
        }
        action_job_ = spawn("systemctl start --no-block zeroos-pihole@" + what + ".service 2>/dev/null");
    }

    void turn_on(const std::string& m) {
        if (m == "ethernet" && st_.router == "ethernet") {
            shell_toast("Router is using the Ethernet port: turn it off first");
            return;
        }
        pending_ = m;
        pending_clock_.reset();
        start(m);
        shell_toast(std::string("Pi-hole on over ") + mode_name(m) + "...");
        dirty_ = true;
    }

    // Turning a running Pi-hole off asks first: one key would otherwise take
    // DNS away from every device the router sends to it. Undoing a start that
    // is still starting doesn't ask.
    void ask_turn_off() {
        if (st_.mode == "off") {
            turn_off();
            return;
        }
        shell_confirm("Turn Pi-hole off?",
                      "Devices that use it for DNS can't look up names until your router's DNS setting is changed "
                      "back.",
                      "Turn off", [this] { turn_off(); });
    }

    void turn_off() {
        pending_ = "off";
        pending_clock_.reset();
        start("off");
        shell_toast("Pi-hole off: your network's DNS stops here");
        dirty_ = true;
    }

    void pause(int seconds) {
        if (!on()) {
            shell_toast("Turn Pi-hole on first");
            return;
        }
        if (sim_) {
            sim_paused_ = true;
            sim_pause_s_ = seconds;
            sim_pause_clock_.reset();
        } else {
            action_job_ = spawn(std::string(kHelper) + " pause " + std::to_string(seconds) + " 2>/dev/null");
        }
        shell_toast(seconds > 0 ? "Blocking paused for " + pihole::short_time(seconds)
                                : std::string("Blocking paused until you resume it"));
    }

    void resume() {
        if (sim_) sim_paused_ = false;
        else action_job_ = spawn(std::string(kHelper) + " resume 2>/dev/null");
        shell_toast("Blocking again");
    }

    void update_lists() {
        if (!on()) {
            shell_toast("Turn Pi-hole on first");
            return;
        }
        if (st_.gravity == "running") {
            shell_toast("Already updating the blocklists");
            return;
        }
        if (sim_) {
            sim_gravity_clock_.reset();
            sim_gravity_ = true;
        } else {
            action_job_ = spawn("systemctl start --no-block zeroos-pihole-gravity.service 2>/dev/null");
        }
        shell_toast("Updating the blocklists (a minute or two)...");
    }

    void new_password() {
        shell_confirm("New web admin password?", "The old one stops working, on every browser signed in.", "New",
                      [this] {
                          if (sim_) sim_password_ = "k7mx2hq9pd";
                          else start("password");
                          shell_toast("New password set");
                      });
    }

    // ---- Screen --------------------------------------------------------------

    std::string row_state(Row r) const {
        std::string m = r == Row::Wifi ? "wifi" : "ethernet";
        if (pending_ == m) return "starting...";
        if (st_.mode != m) return "off";
        if (st_.state == "error" || st_.state == "stopped") return "failed";
        if (st_.state == "starting") return "starting...";
        return "on";
    }

    void add_mode(const char* symbol, Row r) {
        std::string state = row_state(r);
        int i = add(symbol, mode_name(r == Row::Wifi ? "wifi" : "ethernet"), r, state);
        if (state != "off") list_.set_value_color(i, state == "failed" ? kBad : state == "starting..." ? kWarn : kGood);
    }

    std::string blocking_value() const {
        if (!on()) return "";
        if (st_.blocking == "disabled") return st_.timer > 0 ? pihole::short_time(st_.timer) : "paused";
        if (st_.blocking == "enabled") return "on";
        return "";
    }

    void rebuild(int focus) {
        if (list_obj_) {
            if (group) lv_group_remove_all_objs(group);
            lv_obj_delete(list_obj_);
        }
        items_.clear();
        // In a box of its own, so a rebuild deletes just the list.
        list_obj_ = lv_obj_create(root_);
        style_plain(list_obj_);
        lv_obj_set_pos(list_obj_, 0, 0);
        lv_obj_set_size(list_obj_, kListW + 6, kBodyH);
        lv_obj_remove_flag(list_obj_, LV_OBJ_FLAG_SCROLLABLE);
        list_.build(list_obj_, 4, 4, kListW, kBodyH - 8);
        add_mode(LV_SYMBOL_SHUFFLE, Row::Ethernet);
        add_mode(LV_SYMBOL_WIFI, Row::Wifi);
        int b = add(LV_SYMBOL_PAUSE, "Blocking", Row::Blocking, blocking_value());
        if (st_.blocking == "disabled") list_.set_value_color(b, kWarn);
        add(ZS_ICON_GLOBE, "Web admin", Row::Admin);
        int l = add(LV_SYMBOL_LIST, "Blocklists", Row::Lists,
                    st_.gravity == "running" ? "updating" : st_.domains > 0 ? pihole::short_count(st_.domains) : "");
        if (st_.gravity == "running") list_.set_value_color(l, kWarn);
        else if (st_.gravity == "failed") list_.set_value_color(l, kBad);
        list_.finish();
        if (focus < 0) focus = 0;
        if (focus >= int(items_.size())) focus = int(items_.size()) - 1;
        list_.focus(focus);
        shown_ = -2;
        show_panel(focus);
    }

    int add(const char* symbol, const std::string& text, Row row, const std::string& value = "") {
        int i = int(items_.size());
        items_.push_back(row);
        return list_.add(symbol, text, value, [this, i] { activate(i); });
    }

    int focused() const { return list_.focused(); }

    void set_actions(int i) {
        std::vector<Action> a;
        Row r = i >= 0 && i < int(items_.size()) ? items_[size_t(i)] : Row::Ethernet;
        const char* enter = "Choose";
        if (r == Row::Ethernet || r == Row::Wifi) {
            std::string m = r == Row::Wifi ? "wifi" : "ethernet";
            enter = st_.mode == m || pending_ == m ? "Turn off" : "Turn on";
        } else if (r == Row::Blocking) {
            enter = st_.blocking == "disabled" ? "Resume" : "Pause 5 min";
        } else if (r == Row::Lists) {
            enter = "Update";
        } else {
            enter = "";
        }
        if (*enter) a.push_back({enter, 0, "Enter", nullptr});
        Action p1{"Pause 5 minutes", 'p', nullptr, [this] { pause(300); }};
        Action p2{"Pause 1 hour", 'h', nullptr, [this] { pause(3600); }};
        Action p3{"Pause until resumed", 'u', nullptr, [this] { pause(0); }};
        Action res{"Resume blocking", 'r', nullptr, [this] { resume(); }};
        p1.enabled = p2.enabled = p3.enabled = on();
        res.enabled = on() && st_.blocking == "disabled";
        a.push_back(p1);
        a.push_back(p2);
        a.push_back(p3);
        a.push_back(res);
        Action g{"Update blocklists", 'g', nullptr, [this] { update_lists(); }};
        g.enabled = on() && st_.gravity != "running";
        a.push_back(g);
        Action pw{"New web admin password", 'n', nullptr, [this] { new_password(); }};
        a.push_back(pw);
        Action off{"Turn Pi-hole off", 'o', nullptr, [this] { ask_turn_off(); }};
        off.enabled = st_.mode != "off" || (!pending_.empty() && pending_ != "off");
        a.push_back(off);
        shell_set_actions(std::move(a));
    }

    std::string admin_url() const {
        return st_.address.empty() ? std::string() : "http://" + st_.address + "/admin";
    }

    // Today's numbers and what to do next, for the mode rows.
    std::string on_lines() const {
        std::string s;
        if (st_.mode == "ethernet" && !st_.carrier) s += "Plug the Ethernet cable into your router.\n";
        if (st_.address.empty()) {
            s += "Waiting for an address on " + std::string(mode_name(st_.mode)) + "...\n";
            return s;
        }
        if (st_.api == "ok") {
            s += pihole::short_count(st_.queries) + " queries, " + std::to_string(st_.clients) +
                 (st_.clients == 1 ? " device\n" : " devices\n") + pihole::short_count(st_.blocked) + " blocked (" +
                 st_.percent + "%)\n";
        } else {
            s += "Starting...\n";
        }
        s += "Your router's DNS:\n" + st_.address;
        return s;
    }

    void show_panel(int i) {
        std::string sig = std::to_string(i) + signature();
        if (i != shown_ || sig != actions_sig_) {
            shown_ = i;
            actions_sig_ = sig;
            set_actions(i);
        }
        if (!head_ || i < 0 || i >= int(items_.size())) return;
        Row r = items_[size_t(i)];
        std::string head, body, qr;
        uint32_t color = kText;
        switch (r) {
            case Row::Ethernet:
            case Row::Wifi: {
                std::string m = r == Row::Wifi ? "wifi" : "ethernet";
                if (pending_ == m || (st_.mode == m && st_.state == "starting")) {
                    head = "Starting...";
                    color = kWarn;
                    body = "Pi-hole starts answering DNS on " + std::string(mode_name(m)) + ".";
                } else if (st_.mode == m && (st_.state == "error" || st_.state == "stopped")) {
                    head = "Failed";
                    color = kBad;
                    body = st_.error.empty() ? "Pi-hole stopped: journalctl -u pihole-FTL" : st_.error;
                } else if (st_.mode == m) {
                    head = st_.blocking == "disabled" ? "Paused" : "Blocking ads";
                    color = st_.blocking == "disabled" ? kWarn : kGood;
                    body = on_lines();
                } else if (m == "ethernet") {
                    head = "Ethernet";
                    body = "Cable from the Ethernet port to your router (switch on Host). Then set the router's DNS "
                           "to the address shown here.";
                    if (st_.router == "ethernet") body = "Router is using the Ethernet port. Turn it off first.";
                } else {
                    head = "Wi-Fi";
                    body = "Answer DNS on the Wi-Fi network the Cardputer is on. Then set the router's DNS to the "
                           "address shown here.";
                }
                break;
            }
            case Row::Blocking:
                if (!on()) {
                    head = "Blocking";
                    body = "Turn Pi-hole on first: Ethernet or Wi-Fi.";
                } else if (st_.blocking == "disabled") {
                    head = "Paused";
                    color = kWarn;
                    body = st_.timer > 0 ? "Ads show again for " + pihole::short_time(st_.timer) + "." :
                                           "Ads show again until you resume.";
                    body += "\nEnter: block again.";
                } else {
                    head = "Blocking ads";
                    color = kGood;
                    body = "A site broken by blocking? Enter pauses it for 5 minutes. Tab for longer.";
                }
                break;
            case Row::Admin:
                head = "Web admin";
                qr = admin_url();
                // The address on one line; the password beside the QR code.
                body = qr.empty() ? "Turn Pi-hole on to see its address." :
                                    st_.address + "/admin\nPassword:\n" + st_.password;
                break;
            case Row::Lists:
                head = "Blocklists";
                if (st_.gravity == "running") {
                    head = "Updating...";
                    color = kWarn;
                    body = "Downloading the lists and building the database.";
                } else if (st_.gravity == "failed") {
                    head = "Update failed";
                    color = kBad;
                    body = st_.gravity_error.empty() ? "pihole -g failed" : st_.gravity_error;
                } else {
                    body = (st_.domains > 0 ? pihole::short_count(st_.domains) + " names blocked\n" : std::string()) +
                           "Updated " + pihole::ago(st_.gravity_at, std::time(nullptr)) +
                           ". Every week by itself; add lists in the web admin.";
                }
                break;
        }
        lv_label_set_text(head_, head.c_str());
        lv_obj_set_style_text_color(head_, c(color), 0);
        lv_label_set_text(body_, body.c_str());
        lv_obj_update_layout(head_);
        lv_obj_set_pos(body_, 0, lv_obj_get_height(head_) + 4);
        if (qr.empty()) {
            lv_obj_add_flag(qr_, LV_OBJ_FLAG_HIDDEN);
        } else {
            if (qr != qr_text_) {
                qr_text_ = qr;
                lv_qrcode_update(qr_, qr.c_str(), uint32_t(qr.size()));
            }
            lv_obj_remove_flag(qr_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(qr_, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        }
    }

    void activate(int i) {
        if (i < 0 || i >= int(items_.size())) return;
        switch (items_[size_t(i)]) {
            case Row::Ethernet:
            case Row::Wifi: {
                std::string m = items_[size_t(i)] == Row::Wifi ? "wifi" : "ethernet";
                if (st_.mode == m) ask_turn_off();
                else if (pending_ == m) turn_off();   // still starting: undo at once
                else turn_on(m);
                break;
            }
            case Row::Blocking:
                if (st_.blocking == "disabled") resume();
                else pause(300);
                break;
            case Row::Lists: update_lists(); break;
            case Row::Admin: break;
        }
        rebuild(i);
    }

    // ---- The simulator's pretend Pi-hole ---------------------------------------

    void sim_action(const std::string& what) {
        if (what == "password") return;
        sim_mode_ = what;
        sim_on_clock_.reset();
    }

    Status sim_status() {
        Status s;
        s.password = sim_password_;
        s.router = "";
        s.gravity = "done";
        s.gravity_at = long(std::time(nullptr)) - 2 * 86400;
        s.domains = 81234;
        if (sim_gravity_) {
            if (sim_gravity_clock_.ms() < 5000) s.gravity = "running";
            else s.gravity_at = long(std::time(nullptr));
        }
        s.mode = sim_mode_;
        if (sim_mode_ == "off") return s;
        s.iface = sim_mode_ == "wifi" ? "wlan0" : "eth0";
        s.carrier = true;
        s.address = sim_mode_ == "wifi" ? "192.168.1.73" : "192.168.1.50";
        s.state = sim_on_clock_.ms() > 1500 ? "on" : "starting";
        if (s.state != "on") return s;
        s.api = "ok";
        long t = sim_clock_.ms() / 1000;
        s.queries = 4810 + t * 3;
        s.blocked = 912 + t / 2;
        char pct[16];
        std::snprintf(pct, sizeof pct, "%.1f", 100.0 * double(s.blocked) / double(s.queries));
        s.percent = pct;
        s.clients = 6;
        s.blocking = "enabled";
        if (sim_paused_) {
            int left = sim_pause_s_ > 0 ? sim_pause_s_ - int(sim_pause_clock_.ms() / 1000) : 0;
            if (sim_pause_s_ == 0 || left > 0) {
                s.blocking = "disabled";
                s.timer = sim_pause_s_ > 0 ? left : -1;
            } else {
                sim_paused_ = false;
            }
        }
        return s;
    }

    struct Clock {
        uint32_t start = lv_tick_get();
        long ms() const { return long(lv_tick_elaps(start)); }
        void reset() { start = lv_tick_get(); }
    };

    lv_obj_t* root_ = nullptr;
    lv_obj_t* list_obj_ = nullptr;
    ListView list_;
    lv_obj_t* panel_ = nullptr;
    lv_obj_t* head_ = nullptr;
    lv_obj_t* body_ = nullptr;
    lv_obj_t* qr_ = nullptr;
    std::string qr_text_;
    std::vector<Row> items_;
    int shown_ = -2;
    std::string actions_sig_;

    Status st_;
    std::string pending_;   // a mode being turned on, or "off"
    Clock pending_clock_;
    std::shared_ptr<Job> status_job_, action_job_;

    bool sim_ = false;
    std::string sim_mode_ = "ethernet";   // the simulator starts on, to show the numbers
    std::string sim_password_ = "tq4vb8nw3e";
    bool sim_paused_ = false, sim_gravity_ = false;
    int sim_pause_s_ = 0;
    Clock sim_clock_, sim_on_clock_, sim_pause_clock_, sim_gravity_clock_;

    bool dirty_ = false;
    int n_ = 0;
};
}  // namespace

std::unique_ptr<App> make_pihole_app() { return std::make_unique<PiholeApp>(); }

}  // namespace zs
