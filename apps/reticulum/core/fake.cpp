// Reticulum: a pretend zeroos-rnsd for the simulator, the browser emulator
// and the screenshots. It answers the same ops in the same JSON as the real
// one (daemon/zeroos_rnsd.py), with made-up people, chats and links: what
// you send is delivered a few rounds later, and someone writes back.
#include <cstdio>
#include <ctime>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "apps/reticulum/core/client.h"
#include "apps/reticulum/core/json.h"

namespace zs::rns {
namespace {

struct FPeer {
    std::string hash, name, via;
    int hops;
    long heard_ago;
    bool fav;
};
struct FMsg {
    FMsg(std::string id_, std::string peer_, std::string text_, std::string state_, std::string note_,
         std::string method_, bool out_, double at_, bool unread_, int rounds_ = 0)
        : id(std::move(id_)), peer(std::move(peer_)), text(std::move(text_)), state(std::move(state_)),
          note(std::move(note_)), method(std::move(method_)), out(out_), at(at_), unread(unread_), rounds(rounds_) {}
    std::string id, peer, text, state, note, method;
    bool out;
    double at;
    bool unread;
    int rounds = 0;      // ours: rounds until it's delivered
    std::string extra;   // theirs: a picture, a file, a reaction, in words
    bool verified = true;
};

std::string num(double v) {
    char b[48];
    std::snprintf(b, sizeof b, "%.3f", v);
    return b;
}
std::string b(bool v) { return v ? "true" : "false"; }

class FakeBackend : public Backend {
public:
    FakeBackend() {
        t0_ = double(std::time(nullptr));
        peers_ = {
            {"3f9a1c7e5b2d40e8a6c1f0b9d7e3a512", "Ada (Sideband)", "Local network", 1, 120, true},
            {"b7e2d9a04c6f18e3b5a2c9d0f7e1a3b4", "Hilltop node", "Cap LoRa-1262", 3, 600, false},
            {"5c1e8f2a9d7b3e60c4a1f8e2d9b7c3a5", "Pete's MeshChat", "Cap LoRa-1262", 2, 2400, false},
            {"e4a7c2f9b1d83e5a0c6f2b9e7d1a4c83", "Field kit 2", "USB RNode", 4, 9000, false},
            {"9d2b6e1f8a4c7e30b5d9f2a6c1e8b4d7", "", "Local network", 1, 50000, false},
        };
        double now = t0_;
        auto m = [&](const char* id, int p, bool out, const char* text, double ago, const char* state, bool unread) {
            msgs_.push_back({id, peers_[size_t(p)].hash, text, state, "", out ? "direct link" : "", out, now - ago, unread});
        };
        m("a1", 0, false, "Are you on the ridge yet?", 3900, "received", false);
        m("a2", 0, true, "Nearly. The Cap reaches the hilltop node from here", 3700, "delivered", false);
        m("a3", 0, false, "Great, see you at the hut", 3500, "received", false);
        m("a3p", 0, false, "", 3480, "received", false);
        msgs_.back().extra = "Picture, 48 KB (not shown here)";
        m("a4", 0, true, "Leaving now", 300, "delivered", false);
        m("a5", 0, false, "Saved you a seat by the stove", 90, "received", true);
        m("b1", 2, false, "Testing the long link over the valley: 3 hops", 7200, "received", false);
        m("b2", 2, true, "Loud and clear here", 7100, "sent", false);
        m("c1", 3, true, "Battery check at 18:00?", 86000, "failed", false);
        msgs_.back().note = "No answer from them";
        msgs_.back().method = "";
        // From an address whose announce hasn't been heard: its key isn't
        // known, so its signature couldn't be checked.
        msgs_.push_back({"d1", "71c3e9a2f5b8d04e6a1c7f3b9e2d5a80", "Hi! We met at the trailhead, this is Jo",
                         "received", "", "propagation node", false, now - 1800, true});
        msgs_.back().verified = false;
    }

    bool ask(const std::string& request, std::string& reply) override {
        Json r;
        if (!Json::parse(request, r)) {
            reply = "{\"ok\":false,\"error\":\"Not JSON\"}";
            return true;
        }
        std::string op = r["op"].str(), peer = r["peer"].str();
        if (op == "status") {
            step();
            reply = status();
        } else if (op == "chats") {
            reply = chats();
        } else if (op == "peers") {
            reply = peers();
        } else if (op == "props") {
            reply = "{\"ok\":true,\"props\":[{\"hash\":\"0c7e2a9f4b1d63e8a5c2f9b0d7e4a1c6\",\"name\":\"Valley relay\","
                    "\"hops\":2,\"heard_at\":" + num(now() - 1800) + "}]}";
        } else if (op == "messages") {
            reply = messages(peer);
        } else if (op == "send") {
            std::string text = r["text"].str();
            if (text.empty()) {
                reply = "{\"ok\":false,\"error\":\"Nothing to send\"}";
                return true;
            }
            std::string id = "s" + std::to_string(++ids_);
            msgs_.push_back({id, peer, text, "sending", "", "", true, now(), false, 3});
            ++rev_chats_;
            reply = "{\"ok\":true,\"id\":" + json_quote(id) + "}";
        } else if (op == "retry") {
            bool ok = false;
            for (FMsg& m : msgs_)
                if (m.id == r["id"].str() && m.state == "failed") {
                    m.state = "sending";
                    m.note = "";
                    m.rounds = 3;
                    m.at = now();
                    ok = true;
                    ++rev_chats_;
                }
            reply = std::string("{\"ok\":") + b(ok) + "}";
        } else if (op == "read" || op == "read_all") {
            for (FMsg& m : msgs_)
                if (op == "read_all" || m.peer == peer) m.unread = false;
            ++rev_chats_;
            reply = "{\"ok\":true}";
        } else if (op == "delete_chat") {
            std::vector<FMsg> keep;
            for (FMsg& m : msgs_)
                if (m.peer != peer) keep.push_back(m);
            msgs_ = keep;
            ++rev_chats_;
            reply = "{\"ok\":true}";
        } else if (op == "fav" || op == "rename" || op == "forget") {
            FPeer* p = find(peer);
            if (!p && op != "forget") {
                peers_.push_back({peer, "", "", -1, 99999, false});
                p = &peers_.back();
            }
            if (op == "fav") p->fav = r["on"].boolean();
            if (op == "rename") p->name = r["name"].str();
            if (op == "forget")
                for (size_t i = 0; i < peers_.size(); ++i)
                    if (peers_[i].hash == peer) peers_.erase(peers_.begin() + long(i));
            ++rev_peers_;
            ++rev_chats_;
            reply = "{\"ok\":true}";
        } else if (op == "announce") {
            announced_ = now();
            ++rev_net_;
            reply = "{\"ok\":true}";
        } else if (op == "sync") {
            sync_ = "Done";
            synced_ = now();
            ++rev_net_;
            reply = "{\"ok\":true}";
        } else if (op == "path") {
            reply = "{\"ok\":true}";
        } else if (op == "log") {
            reply = "{\"ok\":true,\"lines\":["
                    "\"[Notice] Reticulum started\","
                    "\"[Notice] Cap1262Interface[Cap LoRa-1262] is on the air at 867.200 MHz\","
                    "\"[Notice] zeroos-rnsd: ready, LXMF address 1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f03\"]}";
        } else if (op == "set") {
            reply = set(r["key"].str(), r["value"]);
        } else {
            reply = "{\"ok\":false,\"error\":\"Unknown op\"}";
        }
        return true;
    }

private:
    double now() const { return double(std::time(nullptr)); }

    FPeer* find(const std::string& h) {
        for (FPeer& p : peers_)
            if (p.hash == h) return &p;
        return nullptr;
    }

    // A round goes by: messages on their way move on; a reply comes.
    void step() {
        for (FMsg& m : msgs_) {
            if (m.state != "sending") continue;
            if (--m.rounds > 0) {
                m.note = m.rounds == 2 ? "Looking for them" : "Sending 50%";
                ++rev_chats_;
                continue;
            }
            m.state = "delivered";
            m.note = "";
            m.method = "direct link";
            ++rev_chats_;
            if (m.peer == peers_[0].hash && !replied_) {
                replied_ = true;
                msgs_.push_back({"r1", m.peer, "Got it! See you soon", "received", "", "direct link", false, now() + 1, true});
            }
        }
        if (restarting_ > 0) --restarting_;
    }

    std::string status() {
        const char* cap_note = s_cap ? "On the air" : "";
        std::string links = "[" +
            link("auto", "Local network", s_auto, s_auto, s_auto ? "2 nearby" : "", 48211, 31877) + "," +
            link("hub", "Internet hub", s_hub_on && !s_hub.empty(), false, s_hub_on ? "Connecting" : "", 0, 0) + "," +
            link("cap", "Cap LoRa-1262", s_cap, s_cap, cap_note, 12804, 6930) + "," +
            link("usb", "USB RNode", s_usb, false, s_usb ? "No RNode plugged in" : "", 0, 0) + "]";
        std::string settings = "{\"name\":" + json_quote(s_name) + ",\"auto\":" + b(s_auto) + ",\"hub_on\":" + b(s_hub_on) +
                               ",\"hub\":" + json_quote(s_hub) + ",\"cap\":" + b(s_cap) + ",\"usb\":" + b(s_usb) +
                               ",\"usb_port\":\"\",\"freq\":" + std::to_string(s_freq) + ",\"bw\":" + std::to_string(s_bw) +
                               ",\"sf\":" + std::to_string(s_sf) + ",\"cr\":" + std::to_string(s_cr) +
                               ",\"txp\":" + std::to_string(s_txp) + ",\"announce_every\":" + std::to_string(s_every) +
                               ",\"prop\":" + json_quote(s_prop) + ",\"transport\":" + b(s_transport) + "}";
        int pending = 0;
        for (const FMsg& m : msgs_) pending += m.state == "sending";
        std::string prop = s_prop == "off" ? "" : "0c7e2a9f4b1d63e8a5c2f9b0d7e4a1c6";
        return "{\"ok\":true,\"address\":\"1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f03\",\"name\":" + json_quote(s_name) +
               ",\"revs\":{\"chats\":" + std::to_string(rev_chats_) + ",\"peers\":" + std::to_string(rev_peers_) +
               ",\"net\":" + std::to_string(rev_net_) + ",\"log\":1},\"links\":" + links + ",\"settings\":" + settings +
               ",\"announced_at\":" + num(announced_) + ",\"prop\":" + json_quote(prop) +
               ",\"prop_name\":" + json_quote(prop.empty() ? "" : "Valley relay") + ",\"sync\":" + json_quote(sync_) +
               ",\"synced_at\":" + num(synced_) + ",\"pending\":" + std::to_string(pending) +
               ",\"restarting\":" + b(restarting_ > 0) + ",\"version\":\"1.6.2\"}";
    }

    static std::string link(const char* id, const char* name, bool on, bool online, const char* note, long rx, long tx) {
        return std::string("{\"id\":\"") + id + "\",\"name\":\"" + name + "\",\"on\":" + b(on) + ",\"online\":" + b(online) +
               ",\"note\":" + json_quote(on ? note : "") + ",\"rx\":" + std::to_string(on ? rx : 0) +
               ",\"tx\":" + std::to_string(on ? tx : 0) + "}";
    }

    std::string chats() {
        std::map<std::string, const FMsg*> last;
        std::map<std::string, int> unread;
        for (const FMsg& m : msgs_) {
            if (!last.count(m.peer) || m.at >= last[m.peer]->at) last[m.peer] = &m;
            if (m.unread) ++unread[m.peer];
        }
        std::vector<const FMsg*> order;
        for (auto& kv : last) order.push_back(kv.second);
        for (size_t i = 0; i < order.size(); ++i)
            for (size_t k = i + 1; k < order.size(); ++k)
                if (order[k]->at > order[i]->at) std::swap(order[i], order[k]);
        std::string out = "{\"ok\":true,\"chats\":[";
        for (size_t i = 0; i < order.size(); ++i) {
            const FMsg& m = *order[i];
            FPeer* p = find(m.peer);
            if (i) out += ",";
            out += "{\"peer\":" + json_quote(m.peer) + ",\"name\":" + json_quote(p ? p->name : "") + ",\"text\":" +
                   json_quote(m.text.empty() ? m.extra : m.text) + ",\"at\":" + num(m.at) + ",\"out\":" + (m.out ? "1" : "0") + ",\"state\":" +
                   json_quote(m.state) + ",\"unread\":" + std::to_string(unread[m.peer]) + "}";
        }
        return out + "]}";
    }

    std::string peers() {
        std::string out = "{\"ok\":true,\"peers\":[";
        bool first = true;
        for (int favs = 1; favs >= 0; --favs)
            for (const FPeer& p : peers_) {
                if (p.fav != bool(favs)) continue;
                if (!first) out += ",";
                first = false;
                out += "{\"hash\":" + json_quote(p.hash) + ",\"name\":" + json_quote(p.name) + ",\"heard_at\":" +
                       num(t0_ - double(p.heard_ago)) + ",\"hops\":" + std::to_string(p.hops) + ",\"via\":" +
                       json_quote(p.via) + ",\"fav\":" + b(p.fav) + "}";
            }
        return out + "]}";
    }

    std::string messages(const std::string& peer) {
        std::string out = "{\"ok\":true,\"messages\":[";
        bool first = true;
        for (const FMsg& m : msgs_) {
            if (m.peer != peer) continue;
            if (!first) out += ",";
            first = false;
            out += "{\"id\":" + json_quote(m.id) + ",\"peer\":" + json_quote(m.peer) + ",\"out\":" + (m.out ? "1" : "0") +
                   ",\"text\":" + json_quote(m.text) + ",\"title\":\"\",\"at\":" + num(m.at) + ",\"state\":" +
                   json_quote(m.state) + ",\"note\":" + json_quote(m.note) + ",\"method\":" + json_quote(m.method) +
                   (m.out ? ",\"rssi\":null,\"snr\":null" : ",\"rssi\":-97,\"snr\":6.5") + ",\"unread\":" +
                   (m.unread ? "1" : "0") + ",\"extra\":" + json_quote(m.extra) + ",\"verified\":" +
                   (m.verified ? "1" : "0") + "}";
        }
        return out + "]}";
    }

    std::string set(const std::string& key, const Json& v) {
        bool restart = key != "name" && key != "prop" && key != "announce_every";
        if (key == "name" && v.type() == Json::String) s_name = v.str();
        else if (key == "auto" && v.type() == Json::Bool) s_auto = v.boolean();
        else if (key == "hub_on" && v.type() == Json::Bool) s_hub_on = v.boolean();
        else if (key == "hub" && v.type() == Json::String) s_hub = v.str();
        else if (key == "cap" && v.type() == Json::Bool) s_cap = v.boolean();
        else if (key == "usb" && v.type() == Json::Bool) s_usb = v.boolean();
        else if (key == "transport" && v.type() == Json::Bool) s_transport = v.boolean();
        else if (key == "freq" && v.type() == Json::Number) s_freq = v.integer();
        else if (key == "bw" && v.type() == Json::Number) s_bw = int(v.integer());
        else if (key == "sf" && v.type() == Json::Number && v.integer() >= 5 && v.integer() <= 12) s_sf = int(v.integer());
        else if (key == "cr" && v.type() == Json::Number) s_cr = int(v.integer());
        else if (key == "txp" && v.type() == Json::Number) s_txp = int(v.integer());
        else if (key == "announce_every" && v.type() == Json::Number) s_every = int(v.integer());
        else if (key == "prop" && v.type() == Json::String) s_prop = v.str();
        else return "{\"ok\":false,\"error\":\"Not a value for " + key + "\"}";
        ++rev_net_;
        if (restart) restarting_ = 2;
        return std::string("{\"ok\":true,\"restart\":") + b(restart) + "}";
    }

    double t0_ = 0, announced_ = double(std::time(nullptr)) - 1500, synced_ = 0;
    std::string sync_;
    std::vector<FPeer> peers_;
    std::vector<FMsg> msgs_;
    int ids_ = 0, restarting_ = 0;
    bool replied_ = false;
    long rev_chats_ = 1, rev_peers_ = 1, rev_net_ = 1;
    // Settings
    std::string s_name = "Zero", s_hub, s_prop = "auto";
    bool s_auto = true, s_hub_on = false, s_cap = true, s_usb = false, s_transport = false;
    long s_freq = 867200000;
    int s_bw = 125000, s_sf = 8, s_cr = 5, s_txp = 14, s_every = 180;
};

}  // namespace

std::unique_ptr<Backend> fake_backend() { return std::make_unique<FakeBackend>(); }

}  // namespace zs::rns
