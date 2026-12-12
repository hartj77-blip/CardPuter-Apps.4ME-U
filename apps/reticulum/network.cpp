// Reticulum: the Network tab. Your name and address, the four links (local
// network, an internet hub, the Cap LoRa-1262, a USB RNode), the LoRa
// settings both radios use, propagation nodes, and the log.
#include <cstdio>
#include <cstdlib>

#include "apps/kit/run.h"
#include "apps/reticulum/app.h"

namespace zs {
using namespace rns_ui;

namespace {

std::string mhz(long hz) {
    char b[32];
    std::snprintf(b, sizeof b, "%.3f MHz", double(hz) / 1e6);
    return b;
}

std::string khz(int hz) {
    char b[32];
    if (hz % 1000) std::snprintf(b, sizeof b, "%.1f kHz", hz / 1000.0);
    else std::snprintf(b, sizeof b, "%d kHz", hz / 1000);
    return b;
}

std::string bytes(long n) {
    if (n < 1024) return fmt("%ld B", n);
    if (n < 1024 * 1024) return fmt("%.1f KB", n / 1024.0);
    return fmt("%.1f MB", n / 1048576.0);
}

// Settings go to the daemon as JSON values.
std::string jbool(bool b) { return b ? "true" : "false"; }

bool mesh_running() {
    if (kit::simulated()) return false;
    return std::system("systemctl is-active --quiet meshtasticd.service") == 0;
}

struct Preset {
    const char* name;
    long freq;
    int bw, sf, cr, txp;
};
// Starting points: the people near you may use others. 14 dBm (25 mW) is
// within the EU 868 MHz limit; check your own country's.
const Preset kPresets[] = {
    {"Europe 868 MHz", 867200000, 125000, 8, 5, 14},
    {"Americas, Australia 915 MHz", 914875000, 125000, 8, 5, 17},
    {"Long range, slow (EU)", 867200000, 125000, 10, 5, 14},
    {"Short range, fast (EU)", 867200000, 250000, 7, 5, 14},
};

const int kBandwidths[] = {7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000};
const int kPowers[] = {2, 7, 10, 14, 17, 20, 22};
const int kEvery[] = {0, 30, 60, 180, 360, 720, 1440};

std::string every_text(int m) {
    if (!m) return "Only when I ask";
    if (m < 60) return fmt("Every %d minutes", m);
    if (m == 60) return "Every hour";
    if (m < 1440) return fmt("Every %d hours", m / 60);
    return "Once a day";
}

}  // namespace

std::string ReticulumApp::radio_summary(const rns::Settings& s) {
    return mhz(s.freq) + fmt(", SF%d", s.sf);
}

std::string ReticulumApp::link_value(const rns::Link* l, uint32_t& color) {
    color = kMuted;
    if (!l || !l->on) return "Off";
    if (l->online) {
        color = kGood;
        return l->note.empty() ? "On" : l->note;
    }
    color = kWarn;
    return l->note.empty() ? "Not connected" : l->note;
}

void ReticulumApp::build_network_tab() {
    set_actions({hint("Select", "Enter"), menu("Announce me", 'a', [this] {
                     client().announce();
                     shell_toast("Announced");
                 }),
                 menu("Your address", 's', [this] {
                     View v;
                     v.page = Page::Address;
                     push(v);
                 }),
                 menu("Log", 'l', [this] {
                     View v;
                     v.page = Page::Log;
                     push(v);
                 })});
    const rns::Settings& s = st_.settings;
    list_.build(root_, 4, 15, kScreenW - 8, kBodyH - 16);
    list_.add(LV_SYMBOL_EDIT, "Your name", s.name.empty() ? "Not set" : s.name, [this] {
        prompt("Your name on Reticulum", "Trail Runner", st_.settings.name,
               "Others see it next to your address. It goes out with your next announce.", 32,
               [this](const std::string& n) { client().set("name", rns::json_quote(n)); });
    });
    if (s.name.empty()) list_.set_value_color(0, kWarn);
    list_.add(ZS_ICON_CHAT, "Your address", rns::short_hash(st_.address), [this] {
        View v;
        v.page = Page::Address;
        push(v);
    });
    list_.add(LV_SYMBOL_UPLOAD, "Announce me", "", [this] {
        client().announce();
        shell_toast("Announced");
    });
    static const char* const kIds[] = {"auto", "hub", "cap", "usb"};
    static const char* const kNames[] = {"Local network", "Internet hub", "Cap LoRa-1262", "USB RNode"};
    static const char* const kIcons[] = {LV_SYMBOL_WIFI, ZS_ICON_GLOBE, ZS_ICON_TOWER, LV_SYMBOL_USB};
    for (int i = 0; i < 4; ++i) {
        std::string id = kIds[i];
        list_.add(kIcons[i], kNames[i], "", [this, id] {
            if (id == "hub") hub_menu();
            else toggle_link(id);
        });
    }
    list_.add(ZS_ICON_SLIDERS, "LoRa settings", radio_summary(s), [this] {
        View v;
        v.page = Page::Radio;
        push(v);
    });
    list_.add(ZS_ICON_SYNC, "Propagation node", "", [this] { pick_propagation(); });
    list_.add(LV_SYMBOL_DOWNLOAD, "Get messages from it", "", [this] {
        if (st_.prop.empty()) {
            shell_toast("No propagation node yet");
            return;
        }
        client().sync();
        shell_toast("Asking the propagation node for your messages");
    });
    list_.add(LV_SYMBOL_REFRESH, "Auto announce", every_text(s.announce_every), [this] { pick_announce_every(); });
    list_.add(ZS_ICON_NETWORK, "Pass on others' traffic", s.transport ? "On" : "Off", [this] {
        if (st_.settings.transport) {
            client().set("transport", "false");
            return;
        }
        shell_confirm("Pass on others' traffic?",
                      "The Cardputer becomes a transport node: it carries messages between other people's links. "
                      "Uses more battery and airtime.",
                      "Turn on", [this] { client().set("transport", "true"); });
    });
    list_.add(LV_SYMBOL_LIST, "Log", "", [this] {
        View v;
        v.page = Page::Log;
        push(v);
    });
    list_.add(LV_SYMBOL_FILE, "About", "", [this] {
        View v;
        v.page = Page::About;
        push(v);
    });
    list_.add(LV_SYMBOL_POWER, "Turn off Reticulum", "", [this] {
        shell_confirm("Turn off Reticulum?", "Messages wait for you elsewhere: on a propagation node, or with the sender.",
                      "Turn off", [this] { turn_off(); });
    });
    list_.finish();
    refresh_network_tab();
}

// The values that change while the tab is shown, in place (rows 2 to 8).
void ReticulumApp::refresh_network_tab() {
    if (list_.size() < 9) return;
    const rns::Settings& s = st_.settings;
    list_.set_value(2, st_.announced_at > 0 ? rns::age_text(now(), st_.announced_at) + " ago" : "Not yet");
    static const char* const kIds[] = {"auto", "hub", "cap", "usb"};
    for (int i = 0; i < 4; ++i) {
        uint32_t color;
        std::string v = link_value(st_.link(kIds[i]), color);
        if (i == 1 && !s.hub_on && !s.hub.empty()) v = "Off: " + s.hub;
        list_.set_value(3 + i, v);
        list_.set_value_color(3 + i, color);
    }
    std::string prop = s.prop == "off" ? "Off" : st_.prop.empty() ? "Auto: none heard yet" : st_.prop_name.empty() ? rns::short_hash(st_.prop) : st_.prop_name;
    if (s.prop == "auto" && !st_.prop.empty()) prop = "Auto: " + prop;
    list_.set_value(8, prop);
    list_.set_value(9, st_.sync.empty() ? (st_.synced_at > 0 ? rns::age_text(now(), st_.synced_at) + " ago" : "") : st_.sync);
}

void ReticulumApp::toggle_link(const std::string& id) {
    const rns::Settings& s = st_.settings;
    const char* key = id == "auto" ? "auto" : id == "cap" ? "cap" : "usb";
    bool on = id == "auto" ? s.auto_net : id == "cap" ? s.cap : s.usb;
    if (id == "cap" && (!on || (st_.link("cap") && st_.link("cap")->note == "Mesh has the radio")) && mesh_running()) {
        // One radio, two networks: Mesh (Meshtastic) has it now.
        shell_confirm("Turn Mesh off?", "Mesh is using the Cap LoRa-1262, and only one of them can. Meshtastic and "
                      "Reticulum don't hear each other on the air.",
                      "Turn Mesh off", [this, on] {
                          if (std::system("systemctl stop meshtasticd.service >/dev/null 2>&1") != 0) {
                              shell_toast("Couldn't stop Mesh: turn it off in Mesh");
                              return;
                          }
                          if (on) {
                              (void)!std::system("systemctl restart --no-block zeroos-reticulum.service >/dev/null 2>&1");
                          } else {
                              client().set("cap", "true");
                          }
                          shell_toast("Mesh off. The Cap is Reticulum's: a few seconds");
                      });
        return;
    }
    if (id == "usb" && !on) shell_toast("Plug in an RNode (RNode firmware) on USB");
    client().set(key, jbool(!on));
}

void ReticulumApp::hub_menu() {
    const rns::Settings& s = st_.settings;
    std::vector<Option> o;
    o.push_back({s.hub_on ? "Turn off" : "Turn on", "", [this] {
                     if (st_.settings.hub.empty()) {
                         shell_toast("Set the hub's address first");
                         return;
                     }
                     client().set("hub_on", jbool(!st_.settings.hub_on));
                 }});
    o.push_back({"Hub's address", s.hub.empty() ? "Not set" : s.hub, [this] {
                     prompt("The hub's address", "rns.example.org:4242", st_.settings.hub,
                            "host:port of a Reticulum TCP hub (TCPServerInterface). Find one near you on "
                            "directory.rns.recipes or rmap.world, or run your own.",
                            128, [this](const std::string& h) {
                                client().set("hub", rns::json_quote(h));
                                if (!h.empty() && !st_.settings.hub_on) client().set("hub_on", "true");
                            });
                 }});
    pick("Internet hub", std::move(o), -1, s.hub_on ? "On" : "Off");
}

// ---- LoRa settings

void ReticulumApp::build_radio() {
    set_actions({hint("Change", "Enter"), hint("Back", "Esc")});
    const rns::Settings& s = st_.settings;
    title_row("LoRa settings", "The same as the radios near you");
    list_.build(root_, 4, 17, kScreenW - 8, kBodyH - 18);
    list_.add(ZS_ICON_SLIDERS, "Start from", "", [this] { pick_preset(); });
    list_.add(nullptr, "Frequency", mhz(s.freq), [this] {
        prompt("Frequency in MHz", "867.2", fmt("%.3f", st_.settings.freq / 1e6),
               "The same on every radio that should hear each other. Use one your country allows.", 12,
               [this](const std::string& t) {
                   char* end = nullptr;
                   double f = std::strtod(t.c_str(), &end);
                   if (end == t.c_str() || f < 137 || f > 1020) {
                       shell_toast("A frequency in MHz, such as 867.2");
                       return;
                   }
                   client().set("freq", std::to_string(long(f * 1e6 + 0.5)));
               });
    });
    list_.add(nullptr, "Bandwidth", khz(s.bw), [this] {
        std::vector<Option> o;
        int focus = 0, i = 0;
        for (int bw : kBandwidths) {
            if (bw == st_.settings.bw) focus = i;
            o.push_back({khz(bw), "", [this, bw] { client().set("bw", std::to_string(bw)); }});
            ++i;
        }
        pick("Bandwidth", std::move(o), focus, "Wider: faster, shorter range");
    });
    list_.add(nullptr, "Spreading factor", fmt("SF%d", s.sf), [this] {
        std::vector<Option> o;
        for (int sf = 5; sf <= 12; ++sf) o.push_back({fmt("SF%d", sf), "", [this, sf] { client().set("sf", std::to_string(sf)); }});
        pick("Spreading factor", std::move(o), st_.settings.sf - 5, "Higher: further, slower");
    });
    list_.add(nullptr, "Coding rate", fmt("4/%d", s.cr), [this] {
        std::vector<Option> o;
        for (int cr = 5; cr <= 8; ++cr) o.push_back({fmt("4/%d", cr), "", [this, cr] { client().set("cr", std::to_string(cr)); }});
        pick("Coding rate", std::move(o), st_.settings.cr - 5, "Higher: sturdier, slower");
    });
    list_.add(nullptr, "Transmit power", fmt("%d dBm", s.txp), [this] {
        std::vector<Option> o;
        int focus = 0, i = 0;
        for (int p : kPowers) {
            if (p == st_.settings.txp) focus = i;
            o.push_back({fmt("%d dBm", p), p == 14 ? "25 mW, EU 868 limit" : p == 22 ? "the most the Cap can" : "",
                         [this, p] { client().set("txp", std::to_string(p)); }});
            ++i;
        }
        pick("Transmit power", std::move(o), focus, "Within your country's limit");
    });
    list_.finish();
}

void ReticulumApp::pick_preset() {
    std::vector<Option> o;
    for (const Preset& p : kPresets) {
        Preset c = p;
        o.push_back({p.name, mhz(p.freq) + fmt(", SF%d", p.sf), [this, c] {
                         client().set("freq", std::to_string(c.freq));
                         client().set("bw", std::to_string(c.bw));
                         client().set("sf", std::to_string(c.sf));
                         client().set("cr", std::to_string(c.cr));
                         client().set("txp", std::to_string(c.txp));
                     }});
    }
    pick("Start from", std::move(o), -1, "Then match the people near you");
}

void ReticulumApp::pick_propagation() {
    std::vector<Option> o;
    const std::string cur = st_.settings.prop;
    o.push_back({"Off", "", [this] { client().set("prop", "\"off\""); }});
    o.push_back({"Auto", "the nearest heard", [this] { client().set("prop", "\"auto\""); }});
    int focus = cur == "off" ? 0 : cur == "auto" ? 1 : -1, i = 2;
    for (const rns::Prop& p : client().props()) {
        std::string h = p.hash;
        if (h == cur) focus = i;
        o.push_back({rns::peer_title(p.name, p.hash), p.hops > 0 ? fmt("%d hops", p.hops) : "",
                     [this, h] { client().set("prop", rns::json_quote(h)); }});
        ++i;
    }
    o.push_back({"An address...", "", [this] {
                     prompt("Propagation node's address", "32 letters and digits", "",
                            "A propagation node keeps messages for you while you're away, and passes on yours "
                            "when the other person isn't reachable.",
                            48, [this](const std::string& s) {
                                std::string a = rns::clean_address(s);
                                if (!rns::is_address(a)) {
                                    shell_toast("That isn't an address: 32 letters and digits");
                                    return;
                                }
                                client().set("prop", rns::json_quote(a));
                            });
                 }});
    pick("Propagation node", std::move(o), focus, "Keeps messages for you");
}

void ReticulumApp::pick_announce_every() {
    std::vector<Option> o;
    int focus = 0, i = 0;
    for (int m : kEvery) {
        if (m == st_.settings.announce_every) focus = i;
        o.push_back({every_text(m), m && m < 180 ? "uses airtime on LoRa" : "",
                     [this, m] { client().set("announce_every", std::to_string(m)); }});
        ++i;
    }
    pick("Auto announce", std::move(o), focus, "So others can reach you");
}

// ---- Your address

void ReticulumApp::build_address() {
    set_actions({hint("Back", "Esc")});
    title_row("Your LXMF address", st_.name);
    lv_obj_t* qr = lv_qrcode_create(root_);
    lv_qrcode_set_size(qr, kBodyH - 24);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xffffff));
    lv_obj_set_style_border_color(qr, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_border_width(qr, 3, 0);
    lv_qrcode_update(qr, st_.address.c_str(), uint32_t(st_.address.size()));
    lv_obj_set_pos(qr, 8, 20);
    int x = kBodyH - 4;
    std::string a = st_.address;
    std::string grouped;
    for (size_t i = 0; i < a.size(); i += 16) grouped += a.substr(i, 16) + (i + 16 < a.size() ? "\n" : "");
    lv_obj_t* t = label(root_, grouped.c_str(), &zs_font_16, kText);
    lv_obj_set_pos(t, x + 6, 22);
    lv_obj_t* h = label(root_, "Give this to people who want to write to you: in Sideband or MeshChat, Add contact.",
                        &zs_font_12, kMuted);
    lv_obj_set_pos(h, x + 6, 70);
    lv_obj_set_width(h, kScreenW - x - 12);
    lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
}

// ---- The log, About

void ReticulumApp::build_log() {
    set_actions({hint("Back", "Esc")});
    build_text_page("Log", "Reading...");
    refresh_log();
}

void ReticulumApp::refresh_log() {
    seen_log_ = client().rev_log();
    if (!live_label_) return;
    std::string t;
    std::vector<std::string> lines = client().log();
    size_t from = lines.size() > 60 ? lines.size() - 60 : 0;
    for (size_t i = lines.size(); i > from; --i) t += lines[i - 1] + "\n";   // newest first
    lv_label_set_text(live_label_, t.empty() ? "Nothing yet." : t.c_str());
}

void ReticulumApp::build_about() {
    set_actions({hint("Back", "Esc")});
    std::string t;
    t += "Reticulum " + (st_.version.empty() ? std::string("?") : st_.version) + ", with LXMF messaging\n";
    t += "Address " + st_.address + "\n\n";
    for (const rns::Link& l : st_.links) {
        if (!l.on) continue;
        t += l.name + ": " + (l.online ? "up" : "down") + ", in " + bytes(l.rx) + ", out " + bytes(l.tx) + "\n";
    }
    if (st_.pending) t += fmt("%d message(s) on their way\n", st_.pending);
    t += "\nReticulum and LXMF are by Mark Qvist, under the Reticulum License (its text is in "
         "/usr/share/doc/zeroos-app-reticulum). reticulum.network\n\n"
         "The Cap LoRa-1262 is driven by this app's own code, speaking RNode's over-the-air format.";
    build_text_page("About", t);
}

}  // namespace zs
