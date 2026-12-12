// Reticulum: the Peers tab (everyone heard announcing an LXMF address) and
// a peer's page.
#include "apps/reticulum/app.h"

namespace zs {
using namespace rns_ui;

std::string ReticulumApp::peer_row_value(const rns::Peer& p) {
    std::string how = p.hops == 1 ? "direct" : p.hops > 1 ? fmt("%d hops", p.hops) : "";
    std::string age = rns::age_text(now(), p.heard_at);
    if (how.empty()) return age;
    return age.empty() ? how : how + ", " + age;
}

void ReticulumApp::build_peers_tab() {
    set_actions({hint("Open", "Enter"), menu("New message", 'n', [this] { new_message(); }),
                 menu("Announce me", 'a', [this] {
                     client().announce();
                     shell_toast("Announced: others hear you now");
                 })});
    list_.build(root_, 4, 15, kScreenW - 8, kBodyH - 16);
    list_.set_empty_text("No one heard yet: they show up when they announce");
    seen_sig_.clear();
    int row = 0;
    for (const rns::Peer& p : client().peers()) {
        std::string h = p.hash;
        list_.add(p.fav ? LV_SYMBOL_OK : nullptr, rns::peer_title(p.name, p.hash), peer_row_value(p), [this, h] { open_peer(h); });
        if (now() - p.heard_at > 6 * 3600) list_.set_value_color(row, kDisabled);
        seen_sig_ += h + (p.fav ? "*" : "") + p.name + "\x1e";
        ++row;
    }
    list_.finish();
}

void ReticulumApp::refresh_peers_tab() {
    std::string sig;
    std::vector<rns::Peer> peers = client().peers();
    for (const rns::Peer& p : peers) sig += p.hash + (p.fav ? "*" : "") + p.name + "\x1e";
    if (sig != seen_sig_) {
        if (list_.filter().empty()) dirty_ = true;
        return;
    }
    for (size_t i = 0; i < peers.size(); ++i) list_.set_value(int(i), peer_row_value(peers[i]));
}

std::string ReticulumApp::peer_text(const rns::Peer& p) {
    std::string t = "Address " + p.hash + "\n";
    std::string age = rns::age_text(now(), p.heard_at);
    if (!age.empty()) t += "Heard " + (age == "now" ? std::string("just now") : age + " ago");
    if (!p.via.empty()) t += " on " + p.via;
    t += "\n";
    t += p.hops == 1 ? "Direct: no one in between\n" : p.hops > 1 ? fmt("%d hops away\n", p.hops) : "No path known now\n";
    return t;
}

void ReticulumApp::build_peer_page() {
    const std::string h = stack_.back().key;
    const rns::Peer* p = find_peer(h);
    rns::Peer peer = p ? *p : rns::Peer();
    if (!p) peer.hash = h;
    set_actions({hint("Select", "Enter"), hint("Back", "Esc")});
    title_row(rns::peer_title(peer.name, h), peer.fav ? "Favourite" : "");
    live_label_ = label(root_, peer_text(peer).c_str(), &zs_font_12, kMuted);
    lv_obj_set_pos(live_label_, 8, 20);
    lv_obj_set_width(live_label_, kScreenW - 16);
    lv_label_set_long_mode(live_label_, LV_LABEL_LONG_WRAP);
    list_.build(root_, 4, 76, kScreenW - 8, kBodyH - 77);
    list_.add(LV_SYMBOL_ENVELOPE, "Message", "", [this, h] { open_chat(h); });
    bool fav = peer.fav;
    list_.add(LV_SYMBOL_OK, fav ? "Not a favourite" : "Favourite", "", [this, h, fav] {
        client().fav(h, !fav);
        client().pump(true);
        dirty_ = true;
    });
    std::string name = peer.name;
    list_.add(LV_SYMBOL_EDIT, "Rename", "", [this, h, name] {
        prompt("Their name, on this Cardputer", "Ada", name, "Their next announce puts back the name they chose.", 32,
               [this, h](const std::string& s) {
                   client().rename(h, s);
                   client().pump(true);
               });
    });
    list_.add(ZS_ICON_SEARCH, "Find a path", "", [this, h] {
        client().find_path(h);
        shell_toast("Asking the network for a path to them");
    });
    list_.add(LV_SYMBOL_TRASH, "Forget", "", [this, h, peer] {
        shell_confirm("Forget " + rns::peer_title(peer.name, h) + "?", "Your chat stays. They come back when they announce.",
                      "Forget", [this, h] {
                          client().forget(h);
                          client().pump(true);
                          pop();
                      });
    });
    list_.finish();
}

}  // namespace zs
