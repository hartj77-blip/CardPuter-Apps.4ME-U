// Reticulum: the Chats tab, a chat, a message's details, and writing to
// someone new (one you've heard, or an address you were given).
#include <algorithm>
#include <ctime>

#include "apps/reticulum/app.h"

namespace zs {
using namespace rns_ui;

namespace {

// One line of a message, for a list row.
std::string one_line(const std::string& s, size_t max) {
    std::string out;
    for (char c : s) out += (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
    if (out.size() > max) {
        size_t cut = max;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;   // not mid-letter
        out = out.substr(0, cut) + "...";
    }
    return out;
}

std::string clock_text(double now, double at) {
    std::time_t t = std::time_t(at);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[32];
    if (now - at < 20 * 3600) std::strftime(buf, sizeof buf, "%H:%M", &tm);
    else std::strftime(buf, sizeof buf, "%a %d %b %H:%M", &tm);
    return buf;
}

// The picked message: a lit bar down its left side.
void light(lv_obj_t* row, bool on) {
    lv_obj_set_style_border_width(row, on ? 2 : 0, 0);
    lv_obj_set_style_bg_opa(row, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

const char* state_mark(const rns::Message& m) {
    if (!m.out) return "";
    if (m.state == "sending") return " ...";
    if (m.state == "sent") return " " LV_SYMBOL_OK;
    if (m.state == "delivered") return " " LV_SYMBOL_OK LV_SYMBOL_OK;
    return "";
}

}  // namespace

// ---- The tab

void ReticulumApp::build_chats_tab() {
    set_actions({hint("Open", "Enter"), menu("New message", 'n', [this] { new_message(); }),
                 menu("Mark all read", 'm', [this] { client().read_all(); }),
                 menu("Announce me", 'a', [this] {
                     client().announce();
                     shell_toast("Announced");
                 })});
    list_.build(root_, 4, 15, kScreenW - 8, kBodyH - 16);
    list_.set_empty_text("No chats yet");
    seen_sig_.clear();
    int focus = -1, row = 0;
    for (const rns::Chat& ch : client().chats()) {
        std::string peer = ch.peer;
        std::string value = ch.unread ? fmt("%d new", ch.unread) : rns::age_text(now(), ch.at);
        if (!ch.unread && ch.out && ch.state == "failed") value = "Not sent";
        list_.add(ch.unread ? LV_SYMBOL_ENVELOPE : ZS_ICON_CHAT, rns::peer_title(ch.name, ch.peer), value,
                  [this, peer] { open_chat(peer); });
        if (ch.unread) list_.set_value_color(row, kGood);
        else if (value == "Not sent") list_.set_value_color(row, kBad);
        if (peer == focus_key_) focus = row;
        seen_sig_ += peer + "\x1e";
        ++row;
    }
    list_.add(LV_SYMBOL_PLUS, "Message someone...", "", [this] { new_message(); });
    list_.finish();
    if (focus >= 0) list_.focus(focus);
    focus_key_.clear();
}

void ReticulumApp::refresh_chats_tab() {
    // Rows move when a message comes: draw again, the focus staying on the
    // same chat. Not while a filter is being typed.
    if (!list_.filter().empty()) return;
    std::vector<rns::Chat> chats = client().chats();
    int f = list_.focused();
    if (f >= 0) {
        size_t at = 0;
        for (int i = 0; i < f && at != std::string::npos; ++i) {
            at = seen_sig_.find('\x1e', at);
            if (at != std::string::npos) ++at;
        }
        size_t end = at == std::string::npos ? at : seen_sig_.find('\x1e', at);
        if (end != std::string::npos) focus_key_ = seen_sig_.substr(at, end - at);
    }
    dirty_ = true;
}

void ReticulumApp::new_message() {
    View v;
    v.page = Page::NewMessage;
    push(v);
}

// Everyone heard, favourites first, then "an address...".
void ReticulumApp::build_new_message() {
    set_actions({hint("Write", "Enter"), hint("Back", "Esc")});
    title_row("Write to", "Type to find");
    list_.build(root_, 4, 17, kScreenW - 8, kBodyH - 18);
    list_.set_empty_text("No one heard yet");
    list_.add(LV_SYMBOL_EDIT, "An address...", "", [this] {
        prompt("Their LXMF address", "32 letters and digits", "",
               "From their Sideband, MeshChat or NomadNet (Your address, or a QR code they show you).", 48,
               [this](const std::string& s) {
                   std::string a = rns::clean_address(s);
                   if (!rns::is_address(a)) {
                       shell_toast("That isn't an LXMF address: 32 letters and digits");
                       return;
                   }
                   if (a == st_.address) {
                       shell_toast("That's your own address");
                       return;
                   }
                   pop();   // the list of people
                   client().find_path(a);
                   open_chat(a);
               });
    });
    for (const rns::Peer& p : client().peers()) {
        std::string h = p.hash;
        list_.add(p.fav ? LV_SYMBOL_OK : LV_SYMBOL_ENVELOPE, rns::peer_title(p.name, p.hash), peer_row_value(p),
                  [this, h] {
                      pop();
                      open_chat(h);
                  });
    }
    list_.finish();
    if (list_.size() > 1) list_.focus(1);
}

// ---- A chat

void ReticulumApp::set_chat_actions() {
    const std::string peer = stack_.back().key;
    const rns::Message* m = selected_message();
    bool failed = m && m->out && m->state == "failed";
    std::vector<Action> a;
    a.push_back(hint(m ? "Details" : "Send", "Enter"));
    a.push_back(menu("About them", 'i', [this, peer] { open_peer(peer); }));
    a.push_back(menu("Send again", 's', [this] {
        if (const rns::Message* m = selected_message()) {
            client().retry(m->id);
            select_message(-1);
        }
    }, failed));
    a.push_back(menu("Find them again", 'f', [this, peer] {
        client().find_path(peer);
        shell_toast("Asking the network for a path to them");
    }));
    a.push_back(danger("Delete this chat", 'd', "Delete every message with " + peer_name(peer) + "?", [this, peer] {
        client().delete_chat(peer);
        drafts_.erase(peer);
        pop();
    }));
    set_actions(std::move(a));
}

void ReticulumApp::build_chat() {
    const std::string peer = stack_.back().key;
    msgs_.clear();
    set_chat_actions();

    chat_head_ = label(root_, "", &zs_font_12, kMuted);
    lv_obj_set_pos(chat_head_, 8, 2);
    lv_label_set_long_mode(chat_head_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(chat_head_, kScreenW - 16);

    chat_box_ = lv_obj_create(root_);
    style_panel(chat_box_);
    lv_obj_set_pos(chat_box_, 4, 18);
    lv_obj_set_size(chat_box_, kScreenW - 8, kBodyH - 58);
    lv_obj_set_flex_flow(chat_box_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(chat_box_, 3, 0);
    lv_obj_set_style_pad_row(chat_box_, 1, 0);
    lv_obj_set_scroll_dir(chat_box_, LV_DIR_VER);

    ta_ = lv_textarea_create(root_);
    kit::look::field(ta_);
    lv_textarea_set_one_line(ta_, true);
    lv_textarea_set_placeholder_text(ta_, "Message");
    lv_textarea_set_max_length(ta_, uint32_t(rns::Client::kMaxText));
    auto draft = drafts_.find(peer);
    lv_textarea_set_text(ta_, draft == drafts_.end() ? "" : draft->second.c_str());
    lv_obj_set_width(ta_, kScreenW - 8);
    lv_obj_set_pos(ta_, 4, kBodyH - 37);
    lv_obj_add_event_cb(ta_, [](lv_event_t* e) { static_cast<ReticulumApp*>(lv_event_get_user_data(e))->send_from_box(); },
                        LV_EVENT_READY, this);
    lv_group_add_obj(group, ta_);
    lv_group_focus_obj(ta_);
    lv_group_set_editing(group, true);

    fill_chat();
    update_chat_head();
}

void ReticulumApp::update_chat_head() {
    if (!chat_head_ || stack_.empty()) return;
    const std::string peer = stack_.back().key;
    std::string text = peer_name(peer);
    uint32_t color = kMuted;
    uint32_t c;
    std::string problem = status_line(c);
    if (c != kMuted) {
        text += "  |  " + problem;
        color = c;
    } else if (const rns::Peer* p = find_peer(peer)) {
        std::string how = p->hops == 1 ? "direct" : p->hops > 1 ? fmt("%d hops", p->hops) : "";
        std::string age = rns::age_text(now(), p->heard_at);
        if (!how.empty()) text += "  |  " + how;
        if (!age.empty()) text += std::string(how.empty() ? "  |  " : ", ") + (age == "now" ? "heard just now" : "heard " + age + " ago");
    } else {
        text += "  |  not heard yet";
        color = kWarn;
    }
    lv_label_set_text(chat_head_, text.c_str());
    lv_obj_set_style_text_color(chat_head_, col(color), 0);
}

void ReticulumApp::fill_chat() {
    if (!chat_box_ || stack_.empty()) return;
    const std::string peer = stack_.back().key;
    std::string picked = selected_message() ? selected_message()->id : "";
    msgs_ = client().messages();
    lv_obj_clean(chat_box_);
    msg_objs_.clear();
    msg_ids_.clear();
    sel_ = -1;
    if (msgs_.empty()) {
        lv_obj_t* l = label(chat_box_,
                            "No messages yet. What you write is encrypted for them alone, end to end, "
                            "whichever links it travels over.",
                            &zs_font_12, kMuted);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(l, kScreenW - 26);
        return;
    }
    const int w = kScreenW - 26;
    const std::string them = peer_name(peer);
    double last = 0;
    bool unread = false;
    for (const rns::Message& m : msgs_) {
        unread |= m.unread;
        if (!last || m.at - last > 1800) {
            lv_obj_t* t = label(chat_box_, clock_text(now(), m.at).c_str(), &zs_font_12, kDisabled);
            lv_obj_set_width(t, w);
            lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
        }
        last = m.at;
        lv_obj_t* row = lv_obj_create(chat_box_);
        style_plain(row);
        lv_obj_set_width(row, w + 4);
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_hor(row, 2, 0);
        lv_obj_set_style_pad_row(row, 0, 0);
        lv_obj_set_style_bg_color(row, col(kSurface2), 0);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_color(row, col(kFocus), 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        if (!m.title.empty()) label(row, one_line(m.title, 44).c_str(), &zs_font_12, kInfo);
        // A picture, a file, a reaction... in words, under the text, or in
        // its place when there is none.
        const std::string who = (m.out ? std::string("You") : them) + ": ";
        const bool words_only = m.text.empty() && !m.extra.empty();
        std::string text = who + (words_only ? m.extra : m.text) + state_mark(m);
        lv_obj_t* l = label(row, text.c_str(), &zs_font_12, words_only ? kInfo : m.out ? kMuted : kText);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(l, w);
        if (!words_only && !m.extra.empty()) {
            lv_obj_t* x = label(row, m.extra.c_str(), &zs_font_12, kInfo);
            lv_label_set_long_mode(x, LV_LABEL_LONG_WRAP);
            lv_obj_set_width(x, w);
        }
        if (!m.out && !m.verified)
            label(row, LV_SYMBOL_WARNING " Unchecked: may not be from them", &zs_font_12, kWarn);
        if (m.out && m.state == "failed") {
            lv_obj_t* f = label(row, (std::string(LV_SYMBOL_WARNING " Not sent: ") + m.note).c_str(), &zs_font_12, kBad);
            lv_label_set_long_mode(f, LV_LABEL_LONG_WRAP);
            lv_obj_set_width(f, w);
        } else if (m.out && !m.note.empty()) {
            label(row, m.note.c_str(), &zs_font_12, kInfo);
        }
        if (m.id == picked) sel_ = int(msg_objs_.size());
        msg_objs_.push_back(row);
        msg_ids_.push_back(m.id);
    }
    lv_obj_update_layout(chat_box_);
    if (sel_ >= 0) {
        light(msg_objs_[size_t(sel_)], true);
        lv_obj_scroll_to_view(msg_objs_[size_t(sel_)], LV_ANIM_OFF);
    } else {
        lv_obj_scroll_to_y(chat_box_, LV_COORD_MAX, LV_ANIM_OFF);
    }
    if (unread) client().read(peer);   // being looked at is being read
}

const rns::Message* ReticulumApp::selected_message() {
    if (sel_ < 0 || sel_ >= int(msg_ids_.size())) return nullptr;
    for (const rns::Message& m : msgs_)
        if (m.id == msg_ids_[size_t(sel_)]) return &m;
    return nullptr;
}

void ReticulumApp::select_message(int index) {
    if (sel_ >= 0 && sel_ < int(msg_objs_.size())) light(msg_objs_[size_t(sel_)], false);
    sel_ = index >= 0 && index < int(msg_objs_.size()) ? index : -1;
    if (sel_ >= 0) {
        light(msg_objs_[size_t(sel_)], true);
        lv_obj_scroll_to_view(msg_objs_[size_t(sel_)], LV_ANIM_OFF);
    } else if (chat_box_) {
        lv_obj_scroll_to_y(chat_box_, LV_COORD_MAX, LV_ANIM_OFF);
    }
    set_chat_actions();
}

bool ReticulumApp::chat_key(uint32_t key) {
    bool empty = !ta_ || !*lv_textarea_get_text(ta_);
    if (key == LV_KEY_UP || key == LV_KEY_DOWN) {
        // Up and Down pick a message, only with nothing typed.
        if (!empty && sel_ < 0) return false;
        if (msg_objs_.empty()) return true;
        if (key == LV_KEY_UP) select_message(sel_ < 0 ? int(msg_objs_.size()) - 1 : std::max(0, sel_ - 1));
        else select_message(sel_ < 0 || sel_ + 1 >= int(msg_objs_.size()) ? -1 : sel_ + 1);
        return true;
    }
    if (key == LV_KEY_ENTER && sel_ >= 0 && empty) {
        View v;
        v.page = Page::MessageInfo;
        v.key = msg_ids_[size_t(sel_)];
        push(v);
        return true;
    }
    if (sel_ >= 0 && key >= 32 && key < 127) select_message(-1);   // typing: back to writing
    return false;
}

void ReticulumApp::send_from_box() {
    if (!ta_ || stack_.empty()) return;
    std::string text = lv_textarea_get_text(ta_);
    while (!text.empty() && text.back() == ' ') text.pop_back();
    if (text.empty()) return;
    client().send(stack_.back().key, text);
    lv_textarea_set_text(ta_, "");
    drafts_.erase(stack_.back().key);
    client().pump(true);
}

void ReticulumApp::build_message_info() {
    set_actions({hint("Back", "Esc")});
    const rns::Message* m = nullptr;
    for (const rns::Message& x : msgs_)
        if (x.id == stack_.back().key) m = &x;
    if (!m) {
        build_text_page("Message", "It's gone.");
        return;
    }
    std::string t;
    t += std::string(m->out ? "To " : "From ") + peer_name(m->peer) + "\n";
    t += clock_text(now() + 86400, m->at) + "\n\n";
    if (!m->title.empty()) t += m->title + "\n";
    if (!m->text.empty()) t += m->text + "\n";
    if (!m->extra.empty()) t += m->extra + "\n";
    t += "\n";
    if (!m->out) {
        t += m->verified ? "Signed with their key: it's from them.\n"
                         : "Not checked: their key wasn't known when it came, so it may not be from them. "
                           "Anyone can put any address on a message; once they announce, new ones are checked.\n";
    }
    if (m->out) {
        const char* s = m->state == "sending" ? "On its way"
                        : m->state == "sent" ? "Sent (no receipt comes this way)"
                        : m->state == "delivered" ? "Delivered: their device confirmed it"
                                                  : "Not sent";
        t += std::string("State: ") + s + (m->note.empty() ? "" : ". " + m->note) + "\n";
    }
    if (!m->method.empty()) t += "How: " + m->method + "\n";
    if (m->has_signal) t += fmt("Signal: %.0f dBm, SNR %.1f dB\n", m->rssi, m->snr);
    t += "Encrypted end to end with their key.";
    build_text_page(m->out ? "Your message" : "Message", t);
}

}  // namespace zs
