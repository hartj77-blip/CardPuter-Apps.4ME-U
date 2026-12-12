// Reticulum: the app's side of zeroos-rnsd's socket (daemon/zeroos_rnsd.py).
//
// The Client asks the daemon how things are once a second, fetches the lists
// that changed (each has a revision number in the status), and passes on
// what the person does (send, favourite, settings...). On the device that
// happens on a thread of its own, so the screen never waits for the socket;
// the screen reads a copy of what was fetched last. In the simulator and the
// browser the daemon is a pretend one (fake.cpp), answered in the same JSON,
// with no thread.
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace zs::rns {

struct Link {
    std::string id;           // auto, hub, cap, usb
    std::string name, note;
    bool on = false;          // wanted
    bool online = false;
    long rx = 0, tx = 0;      // bytes
};

struct Settings {
    std::string name, hub, prop = "auto", usb_port;
    bool auto_net = true, hub_on = false, cap = false, usb = false, transport = false;
    long freq = 867200000;
    int bw = 125000, sf = 8, cr = 5, txp = 14, announce_every = 180;
};

struct Status {
    bool ok = false;
    std::string address, name, prop, prop_name, sync, version;
    double announced_at = 0, synced_at = 0;
    int pending = 0;
    bool restarting = false;
    std::vector<Link> links;
    Settings settings;
    long rev_chats = 0, rev_peers = 0, rev_net = 0, rev_log = 0;
    const Link* link(const std::string& id) const;
};

struct Peer {
    std::string hash, name, via;
    double heard_at = 0;
    int hops = -1;
    bool fav = false;
};

struct Chat {
    std::string peer, name, text, state;
    double at = 0;
    bool out = false;
    int unread = 0;
};

struct Message {
    std::string id, peer, text, title, state, note, method;
    std::string extra;        // what came besides the text, in words, a line each
    bool out = false, unread = false, has_signal = false;
    bool verified = true;     // false: the sender's key wasn't known, so unchecked
    double at = 0, rssi = 0, snr = 0;
};

struct Prop {
    std::string hash, name;
    int hops = -1;
    double heard_at = 0;
};

// Where requests go: one JSON line in, one JSON line back.
class Backend {
public:
    virtual ~Backend() = default;
    virtual bool ask(const std::string& request, std::string& reply) = 0;
};
// The daemon's Unix socket (connects as needed; gives up on a request after
// a few seconds).
std::unique_ptr<Backend> socket_backend(const std::string& path);
// A pretend daemon with people, chats and links to show (fake.cpp).
std::unique_ptr<Backend> fake_backend();

class Client {
public:
    // threaded: requests on a thread of their own (the device). Otherwise
    // pump() does them (the simulator, tests).
    Client(std::unique_ptr<Backend> backend, bool threaded);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // Not threaded: one round (the queued requests, then the status at most
    // once a second, or at once with `now`).
    void pump(bool now = false);

    // What was fetched last. Copies, so the screen can keep them.
    bool answered() const;            // the daemon answered the last time we asked
    long answered_rounds() const;     // rounds it has answered in a row
    Status status() const;
    std::vector<Chat> chats() const;
    std::vector<Peer> peers() const;
    std::vector<Prop> props() const;
    std::vector<Message> messages() const;   // the watched chat's
    std::vector<std::string> log() const;
    int total_unread() const;
    const std::string& watched() const { return watch_; }
    // Bumped when the fetched copy of each changes: the screen redraws.
    int rev_status() const;
    int rev_chats() const;
    int rev_peers() const;
    int rev_messages() const;
    int rev_log() const;

    // The chat whose messages to fetch ("" none); the log too while shown.
    void watch_chat(const std::string& peer);
    void watch_log(bool on);

    // What the person does. Queued; a refusal comes back as a notice.
    void send(const std::string& peer, const std::string& text);
    void retry(const std::string& id);
    void read(const std::string& peer);
    void read_all();
    void delete_chat(const std::string& peer);
    void fav(const std::string& peer, bool on);
    void rename(const std::string& peer, const std::string& name);
    void forget(const std::string& peer);
    void find_path(const std::string& peer);
    void announce();
    void sync();
    // A setting: value is JSON ("true", "8", "\"Ada\""). One that changes
    // the links restarts the daemon: take_restarts() counts them.
    void set(const std::string& key, const std::string& json_value);

    // Things to tell the person ("Not sent: ..."), and how many settings
    // changes restart the daemon, since they were last taken.
    std::vector<std::string> take_notices();
    int take_restarts();

    static constexpr int kMaxText = 2000;

private:
    void run();
    void round();
    bool request(const std::string& line, std::string& reply);
    void queue(std::string line);

    std::unique_ptr<Backend> backend_;
    bool threaded_;
    std::thread thread_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::deque<std::string> queue_;
    std::string watch_;
    bool watch_log_ = false;
    int pumps_ = 0;

    // Fetched (under mu_)
    bool answered_ = false;
    long rounds_ok_ = 0;
    Status status_;
    std::vector<Chat> chats_;
    std::vector<Peer> peers_;
    std::vector<Prop> props_;
    std::vector<Message> messages_;
    std::string messages_of_;
    std::vector<std::string> log_;
    std::vector<std::string> notices_;
    int restarts_ = 0;
    int rev_status_ = 0, rev_chats_ = 0, rev_peers_ = 0, rev_messages_ = 0, rev_log_ = 0;
    // The worker's own: what the lists were fetched at.
    long got_chats_ = -1, got_peers_ = -1, got_net_ = -1, got_log_ = -1;
    std::string raw_status_, raw_chats_, raw_peers_, raw_props_, raw_msgs_, raw_log_, got_msgs_for_;
};

// Shared by the screens and the tests.
std::string short_hash(const std::string& hash);            // "<1a2b3c4d>"
std::string peer_title(const std::string& name, const std::string& hash);
std::string age_text(double now, double then);              // "now", "5m", "3h", "2d"
bool is_address(const std::string& s);                      // 32 hex digits
std::string clean_address(const std::string& s);            // spaces, <> and case taken out

}  // namespace zs::rns
