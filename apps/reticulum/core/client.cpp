#include "apps/reticulum/core/client.h"

#include <cctype>
#include <chrono>
#include <cstring>

#include "apps/reticulum/core/json.h"

#ifndef __EMSCRIPTEN__
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace zs::rns {

// ---- The socket ------------------------------------------------------------

namespace {

#ifndef __EMSCRIPTEN__
class SocketBackend : public Backend {
public:
    explicit SocketBackend(std::string path) : path_(std::move(path)) {}
    ~SocketBackend() override { close_fd(); }

    bool ask(const std::string& request, std::string& reply) override {
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (fd_ < 0 && !open_fd()) return false;
            if (write_all(request + "\n") && read_line(reply)) return true;
            close_fd();   // the daemon restarted: try once on a fresh connection
        }
        return false;
    }

private:
    bool open_fd() {
        fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd_ < 0) return false;
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::strncpy(a.sun_path, path_.c_str(), sizeof a.sun_path - 1);
        if (::connect(fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
            close_fd();
            return false;
        }
        buf_.clear();
        return true;
    }
    void close_fd() {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
        buf_.clear();
    }
    bool write_all(const std::string& s) {
        size_t off = 0;
        while (off < s.size()) {
            ssize_t n = ::send(fd_, s.data() + off, s.size() - off, MSG_NOSIGNAL);
            if (n <= 0) return false;
            off += size_t(n);
        }
        return true;
    }
    bool read_line(std::string& out) {
        auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (true) {
            size_t nl = buf_.find('\n');
            if (nl != std::string::npos) {
                out = buf_.substr(0, nl);
                buf_.erase(0, nl + 1);
                return true;
            }
            auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
            if (left <= 0 || buf_.size() > (8u << 20)) return false;
            pollfd p{fd_, POLLIN, 0};
            if (::poll(&p, 1, int(left)) <= 0) return false;
            char tmp[16384];
            ssize_t n = ::recv(fd_, tmp, sizeof tmp, 0);
            if (n <= 0) return false;
            buf_.append(tmp, size_t(n));
        }
    }

    std::string path_;
    int fd_ = -1;
    std::string buf_;
};
#endif

Link parse_link(const Json& j) {
    Link l;
    l.id = j["id"].str();
    l.name = j["name"].str();
    l.note = j["note"].str();
    l.on = j["on"].boolean();
    l.online = j["online"].boolean();
    l.rx = j["rx"].integer();
    l.tx = j["tx"].integer();
    return l;
}

Settings parse_settings(const Json& j) {
    Settings s;
    s.name = j["name"].str();
    s.hub = j["hub"].str();
    s.prop = j["prop"].str("auto");
    s.usb_port = j["usb_port"].str();
    s.auto_net = j["auto"].boolean(true);
    s.hub_on = j["hub_on"].boolean();
    s.cap = j["cap"].boolean();
    s.usb = j["usb"].boolean();
    s.transport = j["transport"].boolean();
    s.freq = j["freq"].integer(867200000);
    s.bw = int(j["bw"].integer(125000));
    s.sf = int(j["sf"].integer(8));
    s.cr = int(j["cr"].integer(5));
    s.txp = int(j["txp"].integer(14));
    s.announce_every = int(j["announce_every"].integer(180));
    return s;
}

Status parse_status(const Json& j) {
    Status s;
    s.ok = j["ok"].boolean();
    s.address = j["address"].str();
    s.name = j["name"].str();
    s.prop = j["prop"].str();
    s.prop_name = j["prop_name"].str();
    s.sync = j["sync"].str();
    s.version = j["version"].str();
    s.announced_at = j["announced_at"].num();
    s.synced_at = j["synced_at"].num();
    s.pending = int(j["pending"].integer());
    s.restarting = j["restarting"].boolean();
    for (const Json& l : j["links"].items()) s.links.push_back(parse_link(l));
    s.settings = parse_settings(j["settings"]);
    const Json& r = j["revs"];
    s.rev_chats = r["chats"].integer();
    s.rev_peers = r["peers"].integer();
    s.rev_net = r["net"].integer();
    s.rev_log = r["log"].integer();
    return s;
}

std::string op(const char* name, const std::string& rest = "") {
    return std::string("{\"op\":\"") + name + "\"" + rest + "}";
}
std::string field(const char* key, const std::string& value) { return std::string(",\"") + key + "\":" + json_quote(value); }

}  // namespace

std::unique_ptr<Backend> socket_backend(const std::string& path) {
#ifndef __EMSCRIPTEN__
    return std::make_unique<SocketBackend>(path);
#else
    (void)path;
    return fake_backend();
#endif
}

const Link* Status::link(const std::string& id) const {
    for (const Link& l : links)
        if (l.id == id) return &l;
    return nullptr;
}

// ---- The client --------------------------------------------------------------

Client::Client(std::unique_ptr<Backend> backend, bool threaded) : backend_(std::move(backend)), threaded_(threaded) {
#ifdef __EMSCRIPTEN__
    threaded_ = false;
#endif
    if (threaded_) thread_ = std::thread([this] { run(); });
}

Client::~Client() {
    {
        std::lock_guard<std::mutex> l(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Client::run() {
    std::unique_lock<std::mutex> l(mu_);
    while (!stop_) {
        l.unlock();
        round();
        l.lock();
        // Once a second, or at once when there's something to send.
        cv_.wait_for(l, std::chrono::seconds(1), [this] { return stop_ || !queue_.empty(); });
    }
}

void Client::pump(bool now) {
    if (threaded_) return;
    bool due = now || ++pumps_ >= 10;
    {
        std::lock_guard<std::mutex> l(mu_);
        if (!queue_.empty()) due = true;
    }
    if (!due) return;
    pumps_ = 0;
    round();
}

bool Client::request(const std::string& line, std::string& reply) { return backend_->ask(line, reply); }

void Client::queue(std::string line) {
    {
        std::lock_guard<std::mutex> l(mu_);
        queue_.push_back(std::move(line));
    }
    cv_.notify_all();
}

// One round: what's queued, the status, and the lists whose revision moved.
// Only this (the worker) talks to the backend; it takes the lock only to
// read what's wanted and to store what came back.
void Client::round() {
    std::deque<std::string> todo;
    std::string watch;
    bool watch_log;
    {
        std::lock_guard<std::mutex> l(mu_);
        todo.swap(queue_);
        watch = watch_;
        watch_log = watch_log_;
    }
    std::vector<std::string> notices;
    int restarts = 0;
    for (const std::string& req : todo) {
        std::string reply;
        Json j;
        if (!request(req, reply) || !Json::parse(reply, j)) {
            notices.push_back("Reticulum isn't answering");
            continue;
        }
        if (!j["ok"].boolean()) {
            std::string e = j["error"].str();
            if (!e.empty()) notices.push_back(e);
        }
        if (j["restart"].boolean()) ++restarts;
    }
    std::string raw;
    Json st;
    bool ok = request(op("status"), raw) && Json::parse(raw, st) && st["ok"].boolean();
    Status s = ok ? parse_status(st) : Status();
    std::string chats_raw, peers_raw, props_raw, msgs_raw, log_raw;
    bool chats_new = false, peers_new = false, props_new = false, msgs_new = false, log_new = false;
    if (ok) {
        const bool chats_moved = s.rev_chats != got_chats_;
        if (chats_moved && request(op("chats"), chats_raw)) {
            got_chats_ = s.rev_chats;
            chats_new = chats_raw != raw_chats_;
        }
        if (s.rev_peers != got_peers_ && request(op("peers"), peers_raw)) {
            got_peers_ = s.rev_peers;
            peers_new = peers_raw != raw_peers_;
        }
        if (s.rev_net != got_net_ && request(op("props"), props_raw)) {
            got_net_ = s.rev_net;
            props_new = props_raw != raw_props_;
        }
        if (!watch.empty() && (chats_moved || watch != got_msgs_for_)) {
            if (request(op("messages", field("peer", watch)), msgs_raw)) {
                msgs_new = msgs_raw != raw_msgs_ || watch != got_msgs_for_;
                got_msgs_for_ = watch;
            }
        }
        if (watch_log && s.rev_log != got_log_ && request(op("log"), log_raw)) {
            got_log_ = s.rev_log;
            log_new = log_raw != raw_log_;
        }
    } else {
        got_chats_ = got_peers_ = got_net_ = got_log_ = -1;   // fetch everything when it's back
    }

    // Parse outside the lock, then store.
    std::vector<Chat> chats;
    std::vector<Peer> peers;
    std::vector<Prop> props;
    std::vector<Message> msgs;
    std::vector<std::string> log;
    Json j;
    if (chats_new && Json::parse(chats_raw, j)) {
        for (const Json& c : j["chats"].items()) {
            Chat ch;
            ch.peer = c["peer"].str();
            ch.name = c["name"].str();
            ch.text = c["text"].str();
            ch.state = c["state"].str();
            ch.at = c["at"].num();
            ch.out = c["out"].integer() != 0;
            ch.unread = int(c["unread"].integer());
            chats.push_back(ch);
        }
    }
    if (peers_new && Json::parse(peers_raw, j)) {
        for (const Json& p : j["peers"].items()) {
            Peer pe;
            pe.hash = p["hash"].str();
            pe.name = p["name"].str();
            pe.via = p["via"].str();
            pe.heard_at = p["heard_at"].num();
            pe.hops = int(p["hops"].integer(-1));
            pe.fav = p["fav"].boolean();
            peers.push_back(pe);
        }
    }
    if (props_new && Json::parse(props_raw, j)) {
        for (const Json& p : j["props"].items()) {
            Prop pr;
            pr.hash = p["hash"].str();
            pr.name = p["name"].str();
            pr.hops = int(p["hops"].integer(-1));
            pr.heard_at = p["heard_at"].num();
            props.push_back(pr);
        }
    }
    if (msgs_new && Json::parse(msgs_raw, j)) {
        for (const Json& m : j["messages"].items()) {
            Message me;
            me.id = m["id"].str();
            me.peer = m["peer"].str();
            me.text = m["text"].str();
            me.title = m["title"].str();
            me.state = m["state"].str();
            me.note = m["note"].str();
            me.method = m["method"].str();
            me.extra = m["extra"].str();
            me.verified = m["verified"].integer(1) != 0;
            me.out = m["out"].integer() != 0;
            me.unread = m["unread"].integer() != 0;
            me.at = m["at"].num();
            me.has_signal = m["rssi"].type() == Json::Number;
            me.rssi = m["rssi"].num();
            me.snr = m["snr"].num();
            msgs.push_back(me);
        }
    }
    if (log_new && Json::parse(log_raw, j))
        for (const Json& line : j["lines"].items()) log.push_back(line.str());

    std::lock_guard<std::mutex> l(mu_);
    if (ok != answered_ || (ok && raw != raw_status_)) ++rev_status_;
    answered_ = ok;
    rounds_ok_ = ok ? rounds_ok_ + 1 : 0;
    if (ok) {
        raw_status_ = raw;
        status_ = std::move(s);
    }
    if (chats_new) {
        raw_chats_ = chats_raw;
        chats_ = std::move(chats);
        ++rev_chats_;
    }
    if (peers_new) {
        raw_peers_ = peers_raw;
        peers_ = std::move(peers);
        ++rev_peers_;
    }
    if (props_new) {
        raw_props_ = props_raw;
        props_ = std::move(props);
        ++rev_status_;
    }
    if (msgs_new && watch == watch_) {
        raw_msgs_ = msgs_raw;
        messages_ = std::move(msgs);
        messages_of_ = watch;
        ++rev_messages_;
    }
    if (log_new) {
        raw_log_ = log_raw;
        log_ = std::move(log);
        ++rev_log_;
    }
    for (auto& n : notices) notices_.push_back(std::move(n));
    restarts_ += restarts;
}

bool Client::answered() const {
    std::lock_guard<std::mutex> l(mu_);
    return answered_;
}
long Client::answered_rounds() const {
    std::lock_guard<std::mutex> l(mu_);
    return rounds_ok_;
}
Status Client::status() const {
    std::lock_guard<std::mutex> l(mu_);
    return status_;
}
std::vector<Chat> Client::chats() const {
    std::lock_guard<std::mutex> l(mu_);
    return chats_;
}
std::vector<Peer> Client::peers() const {
    std::lock_guard<std::mutex> l(mu_);
    return peers_;
}
std::vector<Prop> Client::props() const {
    std::lock_guard<std::mutex> l(mu_);
    return props_;
}
std::vector<Message> Client::messages() const {
    std::lock_guard<std::mutex> l(mu_);
    return messages_of_ == watch_ ? messages_ : std::vector<Message>();
}
std::vector<std::string> Client::log() const {
    std::lock_guard<std::mutex> l(mu_);
    return log_;
}
int Client::total_unread() const {
    std::lock_guard<std::mutex> l(mu_);
    int n = 0;
    for (const Chat& c : chats_) n += c.unread;
    return n;
}
int Client::rev_status() const {
    std::lock_guard<std::mutex> l(mu_);
    return rev_status_;
}
int Client::rev_chats() const {
    std::lock_guard<std::mutex> l(mu_);
    return rev_chats_;
}
int Client::rev_peers() const {
    std::lock_guard<std::mutex> l(mu_);
    return rev_peers_;
}
int Client::rev_messages() const {
    std::lock_guard<std::mutex> l(mu_);
    return rev_messages_;
}
int Client::rev_log() const {
    std::lock_guard<std::mutex> l(mu_);
    return rev_log_;
}

void Client::watch_chat(const std::string& peer) {
    {
        std::lock_guard<std::mutex> l(mu_);
        if (watch_ == peer) return;
        watch_ = peer;
        ++rev_messages_;   // what's shown changes (nothing until it's fetched)
    }
    if (!threaded_) pump(true);
    cv_.notify_all();
}

void Client::watch_log(bool on) {
    std::lock_guard<std::mutex> l(mu_);
    watch_log_ = on;
    if (on) got_log_ = -1;
}

void Client::send(const std::string& peer, const std::string& text) {
    queue(op("send", field("peer", peer) + field("text", text)));
}
void Client::retry(const std::string& id) { queue(op("retry", field("id", id))); }
void Client::read(const std::string& peer) { queue(op("read", field("peer", peer))); }
void Client::read_all() { queue(op("read_all")); }
void Client::delete_chat(const std::string& peer) { queue(op("delete_chat", field("peer", peer))); }
void Client::fav(const std::string& peer, bool on) {
    queue(op("fav", field("peer", peer) + std::string(",\"on\":") + (on ? "true" : "false")));
}
void Client::rename(const std::string& peer, const std::string& name) {
    queue(op("rename", field("peer", peer) + field("name", name)));
}
void Client::forget(const std::string& peer) { queue(op("forget", field("peer", peer))); }
void Client::find_path(const std::string& peer) { queue(op("path", field("peer", peer))); }
void Client::announce() { queue(op("announce")); }
void Client::sync() { queue(op("sync")); }
void Client::set(const std::string& key, const std::string& json_value) {
    queue(op("set", field("key", key) + ",\"value\":" + json_value));
}

std::vector<std::string> Client::take_notices() {
    std::lock_guard<std::mutex> l(mu_);
    std::vector<std::string> n;
    n.swap(notices_);
    return n;
}

int Client::take_restarts() {
    std::lock_guard<std::mutex> l(mu_);
    int n = restarts_;
    restarts_ = 0;
    return n;
}

// ---- Shared helpers ----------------------------------------------------------

std::string short_hash(const std::string& hash) { return "<" + hash.substr(0, 8) + ">"; }

std::string peer_title(const std::string& name, const std::string& hash) {
    return name.empty() ? short_hash(hash) : name;
}

std::string age_text(double now, double then) {
    if (then <= 0) return "";
    long s = long(now - then);
    if (s < 60) return "now";
    if (s < 3600) return std::to_string(s / 60) + "m";
    if (s < 86400) return std::to_string(s / 3600) + "h";
    return std::to_string(s / 86400) + "d";
}

bool is_address(const std::string& s) {
    if (s.size() != 32) return false;
    for (char c : s)
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

std::string clean_address(const std::string& s) {
    std::string out;
    for (char c : s)
        if (std::isxdigit(static_cast<unsigned char>(c))) out += char(std::tolower(static_cast<unsigned char>(c)));
        else if (c != ' ' && c != '<' && c != '>' && c != ':' && c != '-') return s;   // not an address
    return out;
}

}  // namespace zs::rns
