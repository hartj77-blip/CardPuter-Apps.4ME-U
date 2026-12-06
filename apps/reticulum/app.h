// Reticulum: the app. One class, its screens in four files:
//   reticulum.cpp  the app itself: turning Reticulum on and off, the first
//                  run, the tabs, and the pieces every page shares
//   chats.cpp      the Chats tab, a chat, a message's details, writing to
//                  someone new
//   peers.cpp      the Peers tab and a peer's page
//   network.cpp    the Network tab: your name and address, the links, the
//                  LoRa settings, propagation, the log
// What it knows comes from zeroos-rnsd through core/client.h (no screen there).
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "apps/common.h"
#include "apps/kit/look.h"
#include "apps/reticulum/core/client.h"
#include "apps/reticulum/core/json.h"
#include "ui/list_view.h"

namespace zs {

namespace rns_ui {
using kit::look::kAccent;
using kit::look::kBad;
using kit::look::kBg;
using kit::look::kBorder;
using kit::look::kDisabled;
using kit::look::kFocus;
using kit::look::kGood;
using kit::look::kInfo;
using kit::look::kMuted;
using kit::look::kSurface;
using kit::look::kSurface2;
using kit::look::kText;
using kit::look::kWarn;
using kit::look::style_panel;
using theme::kBodyH;
using theme::kScreenW;
using theme::label;
using theme::style_plain;
inline lv_color_t col(uint32_t hex) { return lv_color_hex(hex); }
}  // namespace rns_ui

class ReticulumApp : public App {
public:
    ReticulumApp();
    ~ReticulumApp() override;
    void build(lv_obj_t* root) override;
    void tick() override;
    bool on_key(uint32_t key) override;
    bool on_back() override;

private:
    enum class Page {
        Off,          // Reticulum isn't running: turn it on, or what's wrong
        Setup,        // first run: your name
        Main,         // the three tabs
        Chat,
        MessageInfo,
        NewMessage,   // pick someone, or type an address
        PeerPage,
        Radio,        // the LoRa settings
        Address,      // your address as text and a QR code
        Log,
        About,
        Pick,         // choose one of a list
        Prompt,       // type one line
    };
    enum Tab { kChats, kPeers, kNetwork, kTabs };
    struct View {
        Page page = Page::Main;
        std::string key;      // a peer's address, a message id
        int focus = -1;       // the row in focus when a page was opened over it
    };
    struct Option {
        std::string text, value;
        std::function<void()> choose;
    };

    // ---- reticulum.cpp
    rns::Client& client();
    double now() const;
    void push(const View& v);
    void pop();
    void reset_to(Page p);
    void rebuild();
    void clear_screen();
    void check_service();
    void turn_on();
    void turn_off();
    void after_set();
    void set_actions(std::vector<Action> a);
    static Action hint(const char* label, const char* key);
    static Action menu(const char* label, char letter, std::function<void()> run, bool enabled = true);
    static Action danger(const char* label, char letter, const std::string& confirm, std::function<void()> run);
    void title_row(const std::string& title, const std::string& note = "", uint32_t note_color = 0);
    void build_tabs();
    void switch_tab(int tab);
    std::string status_line(uint32_t& color);
    void build_off();
    void build_setup();
    void pick(const std::string& title, std::vector<Option> options, int focus = -1, const std::string& note = "");
    void build_pick();
    void prompt(const std::string& title, const std::string& placeholder, const std::string& initial,
                const std::string& help, int max_len, std::function<void(const std::string&)> done);
    void build_prompt();
    void build_text_page(const std::string& title, const std::string& body);
    std::string peer_name(const std::string& hash);
    const rns::Peer* find_peer(const std::string& hash);
    void open_chat(const std::string& hash);
    void open_peer(const std::string& hash);

    // ---- chats.cpp
    void build_chats_tab();
    void refresh_chats_tab();
    void build_chat();
    void fill_chat();
    void update_chat_head();
    void set_chat_actions();
    bool chat_key(uint32_t key);
    void select_message(int index);
    const rns::Message* selected_message();
    void send_from_box();
    void build_message_info();
    void new_message();
    void build_new_message();

    // ---- peers.cpp
    void build_peers_tab();
    void refresh_peers_tab();
    std::string peer_row_value(const rns::Peer& p);
    void build_peer_page();
    std::string peer_text(const rns::Peer& p);

    // ---- network.cpp
    void build_network_tab();
    void refresh_network_tab();
    void toggle_link(const std::string& id);
    void hub_menu();
    void build_radio();
    void pick_preset();
    void pick_propagation();
    void pick_announce_every();
    void build_address();
    void build_log();
    void refresh_log();
    void build_about();
    std::string link_value(const rns::Link* l, uint32_t& color);
    std::string radio_summary(const rns::Settings& s);

    lv_obj_t* root_ = nullptr;
    std::vector<View> stack_;
    bool dirty_ = false;
    int n_ = 0;
    int tab_ = kChats;
    ListView list_;
    rns::Status st_;
    // The service, as systemd sees it (the simulator: always running).
    bool active_ = false, starting_ = false, stopping_ = false;
    double starting_at_ = 0;
    bool setup_done_ = false;
    std::string setup_name_;
    // What the screen was drawn from.
    int seen_status_ = -1, seen_chats_ = -1, seen_peers_ = -1, seen_msgs_ = -1, seen_log_ = -1;
    std::string seen_sig_, focus_key_;
    // Tabs
    lv_obj_t* tab_labels_[kTabs] = {nullptr, nullptr, nullptr};
    lv_obj_t* tab_status_ = nullptr;
    // A chat
    lv_obj_t* chat_box_ = nullptr;
    lv_obj_t* chat_head_ = nullptr;
    lv_obj_t* ta_ = nullptr;
    std::vector<lv_obj_t*> msg_objs_;
    std::vector<std::string> msg_ids_;
    int sel_ = -1;
    std::map<std::string, std::string> drafts_;
    std::vector<rns::Message> msgs_;
    // Pick, Prompt
    std::string pick_title_, pick_note_;
    std::vector<Option> pick_options_;
    int pick_focus_ = -1;
    std::string prompt_title_, prompt_placeholder_, prompt_initial_, prompt_help_;
    int prompt_max_ = 64;
    std::function<void(const std::string&)> prompt_done_;
    // Text pages brought up to date in place (a peer's page, the log, About).
    lv_obj_t* live_label_ = nullptr;
};

}  // namespace zs
