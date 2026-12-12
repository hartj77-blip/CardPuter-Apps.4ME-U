// Reticulum's client side: the JSON reader (as Python's json module writes
// it), the Client against the pretend daemon (core/fake.cpp), and the
// threaded Client through a real Unix socket to a stand-in daemon.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "apps/reticulum/core/client.h"
#include "apps/reticulum/core/json.h"

using namespace zs::rns;

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

namespace {

void json_tests() {
    Json j;
    CHECK(Json::parse(R"({"ok": true, "n": -12.5, "s": "a\"b\\c\nd", "a": [1, [2], {}], "z": null})", j));
    CHECK(j["ok"].boolean());
    CHECK(j["n"].num() == -12.5);
    CHECK(j["n"].integer() == -12);
    CHECK(j["s"].str() == "a\"b\\c\nd");
    CHECK(j["a"].size() == 3);
    CHECK(j["a"][size_t(1)][size_t(0)].integer() == 2);
    CHECK(j["z"].is_null());
    CHECK(j["missing"]["deeper"].str("x") == "x");
    CHECK(j["s"].integer(7) == 7);   // the wrong type gives the default
    // Python writes everything outside ASCII as \u escapes.
    CHECK(Json::parse(R"("\u00fcber \u20ac \ud83d\udc4d")", j));
    CHECK(j.str() == "\xc3\xbc" "ber \xe2\x82\xac \xf0\x9f\x91\x8d");
    CHECK(Json::parse(R"("\ud83d alone")", j));
    CHECK(j.str() == "\xef\xbf\xbd alone");
    // Not JSON.
    CHECK(!Json::parse("", j));
    CHECK(!Json::parse("{\"a\":}", j));
    CHECK(!Json::parse("[1, 2", j));
    CHECK(!Json::parse("{} trailing", j));
    CHECK(!Json::parse("\"\\x\"", j));
    std::string deep(100, '[');
    CHECK(!Json::parse(deep, j));
    // Quoting comes back the same.
    std::string odd = "quote \" back \\ tab \t nl \n ctl \x01 \xc3\xbc";
    CHECK(Json::parse(json_quote(odd), j) && j.str() == odd);
}

void helper_tests() {
    CHECK(short_hash("1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f03") == "<1d4f7a2c>");
    CHECK(peer_title("", "1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f03") == "<1d4f7a2c>");
    CHECK(peer_title("Ada", "1d4f") == "Ada");
    CHECK(age_text(1000, 990) == "now");
    CHECK(age_text(1000, 1000 - 300) == "5m");
    CHECK(age_text(100000, 100000 - 7200) == "2h");
    CHECK(age_text(1000000, 1000000 - 3 * 86400) == "3d");
    CHECK(age_text(1000, 0) == "");
    CHECK(is_address("1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f03"));
    CHECK(!is_address("1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f0"));
    CHECK(!is_address("1d4f7a2c9e0b3d6f8a5c2e9b7d4a1fzz"));
    CHECK(clean_address("<1D4F7A2C 9E0B3D6F:8A5C2E9B-7D4A1F03>") == "1d4f7a2c9e0b3d6f8a5c2e9b7d4a1f03");
    CHECK(!is_address(clean_address("lxmf@1d4f")));
}

void fake_tests() {
    Client c(fake_backend(), false);
    CHECK(!c.answered());
    c.pump(true);
    CHECK(c.answered());
    Status s = c.status();
    CHECK(s.ok);
    CHECK(is_address(s.address));
    CHECK(s.links.size() == 4);
    CHECK(s.link("cap") && s.link("cap")->online);
    CHECK(s.link("hub") && !s.link("hub")->on);
    CHECK(s.settings.sf == 8 && s.settings.freq == 867200000);
    std::vector<Chat> chats = c.chats();
    CHECK(chats.size() == 4);
    CHECK(c.total_unread() == 2);
    CHECK(chats[0].name == "Ada (Sideband)" && chats[0].unread == 1);
    CHECK(chats[1].name.empty() && chats[1].unread == 1);   // Jo, not heard yet
    CHECK(c.peers().size() == 5);
    CHECK(c.peers()[0].fav);
    CHECK(c.props().size() == 1);

    // Watching a chat fetches its messages.
    std::string ada = chats[0].peer;
    int before = c.rev_messages();
    c.watch_chat(ada);
    CHECK(c.rev_messages() > before);
    CHECK(c.messages().size() == 6);
    CHECK(c.messages()[5].unread && c.messages()[5].has_signal && c.messages()[5].rssi == -97);
    // A picture: no text, what it was in words.
    CHECK(c.messages()[3].text.empty() && c.messages()[3].extra == "Picture, 48 KB (not shown here)");
    CHECK(c.messages()[2].extra.empty() && c.messages()[2].verified);
    c.read(ada);
    c.pump(true);
    CHECK(c.total_unread() == 1);
    // Jo's address wasn't heard: the message couldn't be checked.
    c.watch_chat(chats[1].peer);
    CHECK(c.messages().size() == 1 && !c.messages()[0].verified);
    c.watch_chat(ada);

    // Sending: on its way, then delivered, then a reply comes.
    c.send(ada, "On my way, \xc3\xbc" "ber the ridge");
    c.pump(true);
    std::vector<Message> m = c.messages();
    CHECK(m.size() == 7 && m.back().out && m.back().state == "sending");
    CHECK(m.back().text == "On my way, \xc3\xbc" "ber the ridge");
    for (int i = 0; i < 5; ++i) c.pump(true);
    m = c.messages();
    CHECK(m.size() == 8);
    CHECK(m[6].state == "delivered");
    CHECK(m[7].text == "Got it! See you soon" && !m[7].out);

    // Refusals come back as notices; settings that restart are counted.
    c.send(ada, "");
    c.set("sf", "13");
    c.set("sf", "9");
    c.set("name", json_quote("Zed"));
    c.pump(true);
    std::vector<std::string> n = c.take_notices();
    CHECK(n.size() == 2);
    CHECK(n.size() == 2 && n[0] == "Nothing to send");
    CHECK(c.take_restarts() == 1);
    CHECK(c.take_restarts() == 0);
    CHECK(c.status().settings.sf == 9);
    CHECK(c.status().name == "Zed");

    // The log only while watched.
    CHECK(c.log().empty());
    c.watch_log(true);
    c.pump(true);
    CHECK(c.log().size() == 3);

    // Pump without `now`: a round every 10 calls, sooner with something queued.
    int r = c.rev_status();
    c.announce();
    c.pump();
    CHECK(c.rev_status() > r);
}

// A stand-in daemon on a Unix socket: answers status and chats, drops the
// connection after the first request to test reconnecting.
void socket_tests() {
    char dir[] = "/tmp/rnsclientXXXXXX";
    if (!mkdtemp(dir)) {
        CHECK(false);
        return;
    }
    std::string path = std::string(dir) + "/ctl.sock";
    int srv = ::socket(AF_UNIX, SOCK_STREAM, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::strncpy(a.sun_path, path.c_str(), sizeof a.sun_path - 1);
    CHECK(::bind(srv, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0);
    CHECK(::listen(srv, 4) == 0);
    std::thread server([srv] {
        for (int conn = 0; conn < 3; ++conn) {
            int fd = ::accept(srv, nullptr, nullptr);
            if (fd < 0) return;
            std::string buf;
            char tmp[4096];
            int answered = 0;
            while (true) {
                ssize_t n = ::recv(fd, tmp, sizeof tmp, 0);
                if (n <= 0) break;
                buf.append(tmp, size_t(n));
                size_t nl;
                bool hang_up = false;
                while ((nl = buf.find('\n')) != std::string::npos) {
                    std::string req = buf.substr(0, nl);
                    buf.erase(0, nl + 1);
                    std::string reply;
                    if (req.find("\"status\"") != std::string::npos)
                        reply = R"({"ok":true,"address":"00112233445566778899aabbccddeeff","name":"Sock","revs":{"chats":4,"peers":1,"net":1,"log":1},"links":[],"settings":{"sf":11}})";
                    else if (req.find("\"chats\"") != std::string::npos)
                        reply = R"({"ok":true,"chats":[{"peer":"ab","name":"\u00c5sa","text":"hej","at":5,"out":0,"state":"received","unread":2}]})";
                    else
                        reply = R"({"ok":true,"peers":[],"props":[]})";
                    reply += "\n";
                    ::send(fd, reply.data(), reply.size(), MSG_NOSIGNAL);
                    if (conn == 0 && ++answered == 1) hang_up = true;   // the daemon restarting
                    if (hang_up) break;
                }
                if (hang_up) break;
            }
            ::close(fd);
        }
    });
    {
        Client c(socket_backend(path), true);
        for (int i = 0; i < 100 && c.chats().empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        CHECK(c.answered());
        CHECK(c.status().name == "Sock");
        CHECK(c.status().settings.sf == 11);
        CHECK(c.chats().size() == 1 && c.chats()[0].name == "\xc3\x85sa");
        CHECK(c.total_unread() == 2);
    }
    ::shutdown(srv, SHUT_RDWR);
    ::close(srv);
    server.join();
    ::unlink(path.c_str());
    ::rmdir(dir);

    // Nothing listening: not answered, and no crash.
    Client gone(socket_backend("/tmp/no-such-dir-for-rns/ctl.sock"), false);
    gone.pump(true);
    CHECK(!gone.answered());
    gone.send("00", "x");
    gone.pump(true);
    std::vector<std::string> n = gone.take_notices();
    CHECK(n.size() == 1 && n[0] == "Reticulum isn't answering");
}

}  // namespace

int main() {
    json_tests();
    helper_tests();
    fake_tests();
    socket_tests();
    if (failures) {
        std::printf("%d failed\n", failures);
        return 1;
    }
    std::printf("ok   reticulum client\n");
    return 0;
}
