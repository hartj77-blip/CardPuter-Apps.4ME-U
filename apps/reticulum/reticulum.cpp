// Reticulum: messages over Reticulum, the encrypted network that runs over
// LoRa radio, your local network and the internet alike. LXMF, its
// messaging layer, is the one Sideband, NomadNet and MeshChat use, so you
// can write to anyone on those. README.md has the tour.
//
// zeroos-rnsd (daemon/zeroos_rnsd.py) runs Reticulum as a service and keeps
// the messages while the app is closed; the app talks to it through
// core/client.h. In the simulator and the browser the daemon is a pretend
// one (core/fake.cpp).
//
// This file: the page stack (Esc goes back one), the service on and off,
// the first run, the tabs, and the pieces every page uses. app.h says which
// file has which page.
#include "apps/reticulum/app.h"

#include <cstdlib>
#include <ctime>
#include <sys/stat.h>
#include <unistd.h>

#include "apps/kit/run.h"
#include "ui/fileio.h"

namespace zs {
using namespace rns_ui;

namespace {
constexpr int kTabH = 14;
const char* kSocket = "/run/zeroos-reticulum/ctl.sock";
const char* kService = "zeroos-reticulum.service";

bool simulated() { return kit::simulated(); }

// The simulator's service: on, until the app turns it off.
bool& sim_on() {
    static bool on = true;
    return on;
}

std::string data_dir() { return home_dir() + "/.local/share/zeroos/reticulum"; }

void run_quietly(const std::string& cmd) {
    if (simulated()) return;
    (void)!std::system((cmd + " >/dev/null 2>&1 &").c_str());
}
}  // namespace

ReticulumApp::ReticulumApp() = default;

ReticulumApp::~ReticulumApp() {
    if (ta_ && !stack_.empty() && stack_.back().page == Page::Chat) drafts_[stack_.back().key] = lv_textarea_get_text(ta_);
    client().watch_chat("");
    client().watch_log(false);
}

rns::Client& ReticulumApp::client() {
    // One for as long as ZeroShell runs: opening the app again shows what it
    // knew at once, then brings it up to date.
    static std::unique_ptr<rns::Client> c;
    if (!c) {
        if (simulated()) c = std::make_unique<rns::Client>(rns::fake_backend(), false);
        else c = std::make_unique<rns::Client>(rns::socket_backend(kSocket), true);
    }
    return *c;
}

double ReticulumApp::now() const { return double(std::time(nullptr)); }

// ---- Pages

void ReticulumApp::push(const View& v) {
    if (ta_ && !stack_.empty() && stack_.back().page == Page::Chat) drafts_[stack_.back().key] = lv_textarea_get_text(ta_);
    if (!stack_.empty()) stack_.back().focus = list_.focused();
    stack_.push_back(v);
    dirty_ = true;
}

void ReticulumApp::pop() {
    if (ta_ && !stack_.empty() && stack_.back().page == Page::Chat) drafts_[stack_.back().key] = lv_textarea_get_text(ta_);
    if (stack_.size() > 1) stack_.pop_back();
    dirty_ = true;
}

void ReticulumApp::reset_to(Page p) {
    stack_.clear();
    View v;
    v.page = p;
    stack_.push_back(v);
    dirty_ = true;
}

void ReticulumApp::clear_screen() {
    lv_obj_clean(root_);
    list_.reset();
    if (group) lv_group_remove_all_objs(group);
    chat_box_ = chat_head_ = ta_ = nullptr;
    live_label_ = nullptr;
    tab_status_ = nullptr;
    for (auto& t : tab_labels_) t = nullptr;
    msg_objs_.clear();
    msg_ids_.clear();
    sel_ = -1;
}

void ReticulumApp::build(lv_obj_t* root) {
    root_ = root;
    check_service();
    client().pump(true);
    st_ = client().status();
    bool on = client().answered();
    reset_to(on ? Page::Main : Page::Off);
    std::string arg = shell_app_arg();
    if (on && arg == "peers") tab_ = kPeers;
    if (on && arg == "network") tab_ = kNetwork;
    dirty_ = false;
    rebuild();
}

void ReticulumApp::rebuild() {
    const bool same_tab = !stack_.empty() && stack_.back().page == Page::Main && tab_ == kNetwork;
    const int keep_row = same_tab ? list_.focused() : -1;
    clear_screen();
    seen_status_ = client().rev_status();
    seen_chats_ = client().rev_chats();
    seen_peers_ = client().rev_peers();
    seen_msgs_ = client().rev_messages();
    seen_log_ = client().rev_log();
    st_ = client().status();
    if (stack_.empty()) reset_to(Page::Off);
    dirty_ = false;
    Page p = stack_.back().page;
    client().watch_chat(p == Page::Chat ? stack_.back().key : "");
    client().watch_log(p == Page::Log);
    switch (p) {
    case Page::Off: build_off(); break;
    case Page::Setup: build_setup(); break;
    case Page::Main:
        build_tabs();
        if (tab_ == kChats) build_chats_tab();
        else if (tab_ == kPeers) build_peers_tab();
        else build_network_tab();
        break;
    case Page::Chat: build_chat(); break;
    case Page::MessageInfo: build_message_info(); break;
    case Page::NewMessage: build_new_message(); break;
    case Page::PeerPage: build_peer_page(); break;
    case Page::Radio: build_radio(); break;
    case Page::Address: build_address(); break;
    case Page::Log: build_log(); break;
    case Page::About: build_about(); break;
    case Page::Pick: build_pick(); break;
    case Page::Prompt: build_prompt(); break;
    }
    if (stack_.back().focus >= 0) {   // back from a page opened over this one
        list_.focus(stack_.back().focus);
        stack_.back().focus = -1;
    } else if (keep_row > 0 && stack_.back().page == Page::Main && tab_ == kNetwork) {
        list_.focus(keep_row);   // the Network tab drawn again in place
    }
}

bool ReticulumApp::on_back() {
    if (stack_.empty()) return false;
    Page p = stack_.back().page;
    if (p == Page::Chat && sel_ >= 0) {
        select_message(-1);
        return true;
    }
    if (p == Page::Setup) {
        setup_done_ = true;   // not now: the tabs
        reset_to(Page::Main);
        return true;
    }
    if (stack_.size() > 1) {
        pop();
        return true;
    }
    return false;   // leave the app
}

bool ReticulumApp::on_key(uint32_t key) {
    if (stack_.empty()) return false;
    switch (stack_.back().page) {
    case Page::Main:
        if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) {
            switch_tab(tab_ + (key == LV_KEY_RIGHT ? 1 : kTabs - 1));
            return true;
        }
        return list_.key(key);
    case Page::Chat: return chat_key(key);
    case Page::Prompt: return false;   // typing
    case Page::Address: return false;
    case Page::MessageInfo:
    case Page::About:
    case Page::Log:
        if (live_label_ && (key == LV_KEY_UP || key == LV_KEY_DOWN)) {
            lv_obj_scroll_by_bounded(lv_obj_get_parent(live_label_), 0, key == LV_KEY_UP ? 36 : -36, LV_ANIM_OFF);
            return true;
        }
        return false;
    default: return list_.key(key);
    }
}

// ---- The service

void ReticulumApp::check_service() {
    if (simulated()) {
        active_ = sim_on();
        return;
    }
    active_ = std::system((std::string("systemctl is-active --quiet ") + kService).c_str()) == 0;
}

void ReticulumApp::turn_on() {
    if (simulated()) {
        sim_on() = true;
    } else {
        kit::make_dirs(data_dir());
        kit::write_file(data_dir() + "/on", "The Reticulum app turned it on: zeroos-reticulum.service starts at boot.\n");
        run_quietly(std::string("systemctl start --no-block ") + kService);
    }
    starting_ = true;
    stopping_ = false;
    starting_at_ = now();
    dirty_ = true;
}

void ReticulumApp::turn_off() {
    if (simulated()) {
        sim_on() = false;
    } else {
        ::unlink((data_dir() + "/on").c_str());
        run_quietly(std::string("systemctl stop --no-block ") + kService);
    }
    starting_ = false;
    stopping_ = true;
    reset_to(Page::Off);
}

// A setting that restarts the daemon was saved.
void ReticulumApp::after_set() { client().pump(true); }

void ReticulumApp::tick() {
    ++n_;
    client().pump();
    for (const std::string& n : client().take_notices()) shell_toast(n);
    if (client().take_restarts()) shell_toast("Saved. Reticulum restarts: a few seconds");
    const bool answered = client().answered() && (!simulated() || sim_on());
    if (n_ % 30 == 1 && (!answered || stack_.back().page == Page::Off)) check_service();
    if (!stack_.empty()) {
        Page p = stack_.back().page;
        if (p == Page::Off && answered && !stopping_) {
            starting_ = false;
            st_ = client().status();
            reset_to(st_.name.empty() && !setup_done_ ? Page::Setup : Page::Main);
        } else if (p != Page::Off && !answered && !active_ && client().answered_rounds() == 0 && n_ % 30 == 1) {
            reset_to(Page::Off);   // stopped from elsewhere, or it crashed
        } else if (p == Page::Off && stopping_ && !active_) {
            stopping_ = false;
            dirty_ = true;
        } else if (p == Page::Off && starting_ && now() - starting_at_ > 60) {
            starting_ = false;   // it never came up
            dirty_ = true;
        } else if (p == Page::Off && n_ % 30 == 1) {
            dirty_ = true;       // what systemd says may have changed
        }
    }
    if (dirty_) {
        rebuild();
        return;
    }
    if (n_ % 3) return;
    rns::Client& c = client();
    bool status = c.rev_status() != seen_status_, chats = c.rev_chats() != seen_chats_,
         peers = c.rev_peers() != seen_peers_, msgs = c.rev_messages() != seen_msgs_;
    if (status) st_ = c.status();
    switch (stack_.back().page) {
    case Page::Main:
        if (tab_ == kChats && (chats || peers)) refresh_chats_tab();
        else if (tab_ == kPeers && (peers || n_ % 300 == 0)) refresh_peers_tab();
        else if (tab_ == kNetwork && (status || n_ % 150 == 0)) refresh_network_tab();
        if (status || chats || n_ % 30 == 0) {
            if (tab_labels_[kChats]) {
                int unread = c.total_unread();
                lv_label_set_text(tab_labels_[kChats], unread ? fmt("Chats %d", unread).c_str() : "Chats");
            }
            if (tab_status_) {
                uint32_t color;
                lv_label_set_text(tab_status_, status_line(color).c_str());
                lv_obj_set_style_text_color(tab_status_, col(color), 0);
            }
        }
        break;
    case Page::Chat:
        if (msgs) fill_chat();
        if (msgs || peers || status || n_ % 30 == 0) update_chat_head();
        break;
    case Page::PeerPage:
        if ((peers || n_ % 30 == 0) && live_label_) {
            if (const rns::Peer* p = find_peer(stack_.back().key)) lv_label_set_text(live_label_, peer_text(*p).c_str());
        }
        break;
    case Page::Log:
        if (c.rev_log() != seen_log_) refresh_log();
        break;
    case Page::Radio:
    case Page::NewMessage:
        if (status && stack_.back().page == Page::Radio) dirty_ = true;
        if (peers && stack_.back().page == Page::NewMessage && list_.filter().empty()) dirty_ = true;
        break;
    default: break;
    }
    seen_status_ = c.rev_status();
    seen_chats_ = c.rev_chats();
    seen_peers_ = c.rev_peers();
    seen_msgs_ = c.rev_messages();
}

// ---- Pieces every page uses

void ReticulumApp::set_actions(std::vector<Action> a) { shell_set_actions(std::move(a)); }

Action ReticulumApp::hint(const char* label, const char* key) {
    Action a;
    a.label = label;
    a.key = key;
    return a;
}

Action ReticulumApp::menu(const char* label, char letter, std::function<void()> run, bool enabled) {
    Action a;
    a.label = label;
    a.letter = letter;
    a.run = std::move(run);
    a.enabled = enabled;
    return a;
}

Action ReticulumApp::danger(const char* label, char letter, const std::string& confirm, std::function<void()> run) {
    Action a;
    a.label = label;
    a.letter = letter;
    a.run = std::move(run);
    a.danger = true;
    a.confirm = confirm;
    return a;
}

void ReticulumApp::title_row(const std::string& title, const std::string& note, uint32_t note_color) {
    lv_obj_t* n = label(root_, note.c_str(), &zs_font_12, note_color ? note_color : kMuted);
    lv_obj_align(n, LV_ALIGN_TOP_RIGHT, -6, 2);
    lv_obj_update_layout(n);
    lv_obj_t* t = label(root_, title.c_str(), &zs_font_14, kAccent);
    lv_obj_set_pos(t, 6, 0);
    lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    lv_obj_set_width(t, kScreenW - 18 - int(lv_obj_get_width(n)));
}

// The right of the tab strip: how the links are.
std::string ReticulumApp::status_line(uint32_t& color) {
    color = kMuted;
    if (!client().answered()) {
        color = kInfo;
        return "Restarting...";
    }
    if (st_.restarting) {
        color = kInfo;
        return "Restarting...";
    }
    int on = 0, up = 0;
    for (const rns::Link& l : st_.links) {
        on += l.on;
        up += l.on && l.online;
    }
    if (!on) {
        color = kWarn;
        return "No links on";
    }
    if (!up) {
        color = kWarn;
        return "Not connected";
    }
    std::string who = st_.name.empty() ? std::string("Reticulum") : st_.name;
    return who + fmt(" | %d of %d links", up, on);
}

void ReticulumApp::build_tabs() {
    static const char* const kNames[kTabs] = {"Chats", "Peers", "Network"};
    int x = 6;
    for (int i = 0; i < kTabs; ++i) {
        std::string text = kNames[i];
        if (i == kChats && client().total_unread()) text += fmt(" %d", client().total_unread());
        lv_obj_t* l = label(root_, text.c_str(), &zs_font_12, i == tab_ ? kText : kMuted);
        lv_obj_set_pos(l, x, 0);
        tab_labels_[i] = l;
        if (i == tab_) {
            lv_obj_update_layout(l);
            lv_obj_t* bar = lv_obj_create(root_);
            style_plain(bar);
            lv_obj_set_style_bg_color(bar, col(kFocus), 0);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
            lv_obj_set_size(bar, int(lv_obj_get_width(l)), 1);
            lv_obj_set_pos(bar, x, kTabH - 1);
        }
        x += i == kChats ? 56 : 46;
    }
    x += 10;
    uint32_t color = kMuted;
    const std::string line = status_line(color);
    tab_status_ = label(root_, line.c_str(), &zs_font_12, color);
    lv_label_set_long_mode(tab_status_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(tab_status_, kScreenW - x - 8);
    lv_obj_set_style_text_align(tab_status_, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(tab_status_, x, 0);
}

void ReticulumApp::switch_tab(int tab) {
    tab_ = ((tab % kTabs) + kTabs) % kTabs;
    dirty_ = true;
}

// Reticulum isn't running: turn it on, or what's wrong.
void ReticulumApp::build_off() {
    set_actions({hint("Select", "Enter")});
    lv_obj_t* panel = lv_obj_create(root_);
    style_panel(panel);
    lv_obj_set_pos(panel, 6, 4);
    lv_obj_set_size(panel, 150, kBodyH - 10);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(panel, 3, 0);

    const bool waiting = starting_ || (active_ && !stopping_);
    const bool stuck = active_ && !starting_ && !stopping_;
    const char* head = stopping_ ? "Stopping..." : stuck ? "Not answering" : waiting ? "Starting..." : "Reticulum off";
    label(panel, head, &zs_font_16, stuck ? kWarn : kText);
    const char* text = stopping_ ? "A moment."
                       : stuck ? "The service is running but doesn't answer yet. Starting takes up to half a minute; "
                                 "if it stays like this, see Reticulum's README."
                       : waiting ? "Starting Reticulum. Up to half a minute the first time."
                                 : "Encrypted messages over LoRa radio, your network or the internet, with anyone on "
                                   "Sideband, NomadNet or MeshChat.";
    lv_obj_t* h = label(panel, text, &zs_font_12, kMuted);
    lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(h, 136);

    list_.build(root_, 162, 4, 152, kBodyH - 10);
    if (!active_ && !starting_) {
        list_.add(LV_SYMBOL_POWER, "Turn on Reticulum", "", [this] {
            turn_on();
            shell_toast("Starting Reticulum...");
        });
    } else {
        list_.add(LV_SYMBOL_POWER, "Turn off Reticulum", "", [this] {
            turn_off();
            shell_toast("Reticulum off");
        });
    }
    list_.finish();
}

// ---- First run: your name, and you're on.

void ReticulumApp::build_setup() {
    set_actions({hint("Select", "Enter"), hint("Not now", "Esc")});
    title_row("Welcome to Reticulum", "Your address is ready");
    list_.build(root_, 4, 17, kScreenW - 8, kBodyH - 18);
    list_.add(LV_SYMBOL_EDIT, "Your name", setup_name_.empty() ? "Choose" : setup_name_, [this] {
        prompt("Your name on Reticulum", "Trail Runner", setup_name_,
               "Others see it next to your address when you announce. Up to 32 letters.", 32,
               [this](const std::string& s) {
                   if (!s.empty()) setup_name_ = s;
               });
    });
    if (setup_name_.empty()) list_.set_value_color(0, kWarn);
    list_.add(LV_SYMBOL_OK, "Start", setup_name_.empty() ? "Choose a name first" : "Announce me", [this] {
        if (setup_name_.empty()) return;
        client().set("name", rns::json_quote(setup_name_));
        client().pump(true);
        setup_done_ = true;
        tab_ = kNetwork;   // next: which links to use
        reset_to(Page::Main);
        shell_toast("Announced. Now pick your links");
    });
    list_.finish();
    if (!setup_name_.empty()) list_.focus(1);
}

// ---- Pick one of a list; type one line

void ReticulumApp::pick(const std::string& title, std::vector<Option> options, int focus, const std::string& note) {
    pick_title_ = title;
    pick_note_ = note;
    pick_options_ = std::move(options);
    pick_focus_ = focus;
    View v;
    v.page = Page::Pick;
    push(v);
}

void ReticulumApp::build_pick() {
    set_actions({hint("Choose", "Enter"), hint("Back", "Esc")});
    title_row(pick_title_, pick_note_);
    list_.build(root_, 4, 17, kScreenW - 8, kBodyH - 18);
    for (size_t i = 0; i < pick_options_.size(); ++i) {
        list_.add(nullptr, pick_options_[i].text, pick_options_[i].value, [this, i] {
            if (i >= pick_options_.size()) return;
            auto fn = pick_options_[i].choose;   // the page goes first: fn may open another
            pop();
            if (fn) fn();
        });
    }
    list_.finish();
    if (pick_focus_ >= 0 && pick_focus_ < int(pick_options_.size())) list_.focus(pick_focus_);
}

void ReticulumApp::prompt(const std::string& title, const std::string& placeholder, const std::string& initial,
                          const std::string& help, int max_len, std::function<void(const std::string&)> done) {
    prompt_title_ = title;
    prompt_placeholder_ = placeholder;
    prompt_initial_ = initial;
    prompt_help_ = help;
    prompt_max_ = max_len;
    prompt_done_ = std::move(done);
    View v;
    v.page = Page::Prompt;
    push(v);
}

void ReticulumApp::build_prompt() {
    set_actions({hint("OK", "Enter"), hint("Back", "Esc")});
    lv_obj_t* t = label(root_, prompt_title_.c_str(), &zs_font_14, kText);
    lv_obj_set_pos(t, 10, 10);
    ta_ = lv_textarea_create(root_);
    lv_textarea_set_one_line(ta_, true);
    lv_textarea_set_max_length(ta_, uint32_t(prompt_max_));
    lv_textarea_set_text(ta_, prompt_initial_.c_str());
    lv_textarea_set_placeholder_text(ta_, prompt_placeholder_.c_str());
    lv_obj_set_size(ta_, kScreenW - 20, 36);
    lv_obj_set_pos(ta_, 10, 38);
    kit::look::field(ta_);
    lv_obj_add_event_cb(ta_, [](lv_event_t* e) {
        auto* self = static_cast<ReticulumApp*>(lv_event_get_user_data(e));
        std::string text = lv_textarea_get_text(self->ta_);
        while (!text.empty() && text.back() == ' ') text.pop_back();
        while (!text.empty() && text.front() == ' ') text.erase(0, 1);
        auto done = self->prompt_done_;
        self->pop();
        if (done) done(text);
    }, LV_EVENT_READY, this);
    if (!prompt_help_.empty()) {
        lv_obj_t* h = label(root_, prompt_help_.c_str(), &zs_font_12, kMuted);
        lv_obj_set_pos(h, 10, 82);
        lv_obj_set_width(h, kScreenW - 20);
        lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
    }
    shell_add_focus(ta_);
    lv_group_focus_obj(ta_);
    if (group) lv_group_set_editing(group, true);
}

// A page of text that Up and Down scroll.
void ReticulumApp::build_text_page(const std::string& title, const std::string& body) {
    title_row(title);
    lv_obj_t* panel = lv_obj_create(root_);
    style_panel(panel);
    lv_obj_set_pos(panel, 4, 17);
    lv_obj_set_size(panel, kScreenW - 8, kBodyH - 19);
    lv_obj_set_style_pad_all(panel, 5, 0);
    lv_obj_set_scroll_dir(panel, LV_DIR_VER);
    live_label_ = label(panel, body.c_str(), &zs_font_12, kText);
    lv_label_set_long_mode(live_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(live_label_, kScreenW - 26);
}

const rns::Peer* ReticulumApp::find_peer(const std::string& hash) {
    static std::vector<rns::Peer> peers;   // a copy that outlives the call
    peers = client().peers();
    for (const rns::Peer& p : peers)
        if (p.hash == hash) return &p;
    return nullptr;
}

std::string ReticulumApp::peer_name(const std::string& hash) {
    const rns::Peer* p = find_peer(hash);
    return rns::peer_title(p ? p->name : "", hash);
}

void ReticulumApp::open_chat(const std::string& hash) {
    View v;
    v.page = Page::Chat;
    v.key = hash;
    push(v);
}

void ReticulumApp::open_peer(const std::string& hash) {
    View v;
    v.page = Page::PeerPage;
    v.key = hash;
    push(v);
}

std::unique_ptr<App> make_reticulum_app() { return std::make_unique<ReticulumApp>(); }

}  // namespace zs
