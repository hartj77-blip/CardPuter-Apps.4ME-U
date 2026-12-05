// See full.h.
#include "apps/browser/full.h"

#include <fcntl.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <dirent.h>
#include <fstream>

#include "apps/browser/json.h"

extern char** environ;

namespace zs::web {

namespace {

// Links and forms that would open a new window open in this one: there is
// only one window here.
const char* const kOneWindow =
    "(() => {"
    "  window.open = function (u) { if (u) location.href = u; return window; };"
    "  document.addEventListener('click', (e) => {"
    "    const a = e.target && e.target.closest ? e.target.closest('a[target], area[target]') : null;"
    "    if (a && a.target && !/^_(self|parent|top)$/.test(a.target)) a.target = '_self';"
    "  }, true);"
    "  document.addEventListener('submit', (e) => {"
    "    const f = e.target;"
    "    if (f && f.target && !/^_(self|parent|top)$/.test(f.target)) f.target = '_self';"
    "  }, true);"
    "})();";

// Wikipedia's fundraising banner fills the 320 px screen and pushes the article
// down. Mark it closed, as its own Close button does (the cookie CentralNotice
// writes then, reason "close"), before the page's scripts look.
const char* const kWikipediaBannerClosed =
    "(() => {"
    "  if (!/(^|\\.)wikipedia\\.org$/.test(location.hostname)) return;"
    "  if (document.cookie.split('; ').some((c) => c.startsWith('centralnotice_hide_fundraising='))) return;"
    "  const v = JSON.stringify({v: 1, created: Math.floor(Date.now() / 1000), reason: 'close'});"
    "  document.cookie = 'centralnotice_hide_fundraising=' + encodeURIComponent(v) + '; path=/; max-age=2592000; secure';"
    "})();";

struct KeyInfo {
    const char* name;
    const char* code;
    int vk;
    const char* text;
};
const KeyInfo kKeys[] = {
    {"Enter", "Enter", 13, "\r"},        {"Tab", "Tab", 9, ""},           {"Backspace", "Backspace", 8, ""},
    {"Escape", "Escape", 27, ""},        {"Delete", "Delete", 46, ""},    {"ArrowLeft", "ArrowLeft", 37, ""},
    {"ArrowUp", "ArrowUp", 38, ""},      {"ArrowRight", "ArrowRight", 39, ""}, {"ArrowDown", "ArrowDown", 40, ""},
    {"PageUp", "PageUp", 33, ""},        {"PageDown", "PageDown", 34, ""}, {"Home", "Home", 36, ""},
    {"End", "End", 35, ""},
};

bool executable(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(path.c_str(), X_OK) == 0;
}

std::string on_path(const std::string& name) {
    const char* p = std::getenv("PATH");
    std::string path = p ? p : "/usr/local/bin:/usr/bin:/bin";
    for (size_t i = 0; i <= path.size();) {
        size_t e = path.find(':', i);
        if (e == std::string::npos) e = path.size();
        std::string cand = path.substr(i, e - i) + "/" + name;
        if (e > i && executable(cand)) return cand;
        i = e + 1;
    }
    return "";
}

}  // namespace

// "MemAvailable" and the like from /proc/meminfo, in kB (-1: not there).
static long meminfo_kb(const char* key) {
    std::ifstream in("/proc/meminfo");
    std::string k;
    long v;
    std::string unit;
    while (in >> k >> v) {
        std::getline(in, unit);
        if (k == std::string(key) + ":") return v;
    }
    return -1;
}

// What a process group takes, in kB: its share of RAM and what of it is swapped out.
static long group_kb(pid_t pgid) {
    long total = 0;
    DIR* d = opendir("/proc");
    if (!d) return 0;
    while (dirent* e = readdir(d)) {
        if (!std::isdigit((unsigned char)e->d_name[0])) continue;
        std::string base = std::string("/proc/") + e->d_name;
        std::ifstream st(base + "/stat");
        std::string line;
        if (!std::getline(st, line)) continue;
        size_t close = line.rfind(')');   // after "pid (name)": state, ppid, pgrp
        if (close == std::string::npos) continue;
        char state;
        long ppid, pgrp;
        if (std::sscanf(line.c_str() + close + 1, " %c %ld %ld", &state, &ppid, &pgrp) != 3 || pgrp != long(pgid)) continue;
        std::ifstream roll(base + "/smaps_rollup");
        std::string key;
        long v;
        bool any = false;
        while (roll >> key) {
            if (key == "Pss:" || key == "SwapPss:") {
                if (roll >> v) total += v;
                any = true;
            }
        }
        if (!any) {   // no smaps_rollup on this kernel: resident and swapped, from status
            std::ifstream status(base + "/status");
            while (status >> key)
                if ((key == "VmRSS:" || key == "VmSwap:") && status >> v) total += v;
        }
    }
    closedir(d);
    return total;
}

enum class Ask { None, Targets, Created, Attached, Version, SetUp, Navigate, Title, Eval, Base, Back, Forward };

struct Engine::Impl {
    EngineOptions opt;
    int fd = -1;
    pid_t pid = 0;
    std::thread reader;
    std::vector<std::string> blocked;   // addresses not to load (Engine::block)
    std::thread guard;                  // watches memory (guard_loop())
    std::atomic<bool> guarding{false};
    std::atomic<bool> alive{false};
    std::atomic<int> page_w{320};

    std::mutex wm;   // one message at a time on the pipe
    std::mutex m;    // everything below
    int next_id = 1;
    struct Pending {
        Ask ask;
        std::string tag;
    };
    std::map<int, Pending> pending;
    std::string session, target, main_frame, queued_url;
    bool ready = false;
    bool base_pending = false;   // the next page is one we asked for: Back stops there
    int base_index = 0;
    bool base_retry = false;
    int setup_left = 0;          // setup commands not yet answered
    std::map<std::string, std::string> downloads;   // guid -> name
    std::vector<EngineEvent> events;
    std::shared_ptr<Picture> frame;
    bool frame_new = false;

    void event(EngineEvent::Type t, std::string a = "", std::string b = "", std::string c = "", int n = 0) {
        std::lock_guard<std::mutex> l(m);
        EngineEvent e;
        e.type = t;
        e.a = std::move(a);
        e.b = std::move(b);
        e.c = std::move(c);
        e.n = n;
        events.push_back(std::move(e));
    }

    // params: a JSON object, "{...}". in_page: to the page (not to Chromium as a whole).
    int send(const char* method, const std::string& params, bool in_page = true, Ask ask = Ask::None,
             const std::string& tag = "") {
        int id;
        std::string sess;
        {
            std::lock_guard<std::mutex> l(m);
            id = next_id++;
            if (ask != Ask::None) pending[id] = {ask, tag};
            sess = session;
        }
        std::string msg = "{\"id\":" + std::to_string(id) + ",\"method\":\"" + method + "\",\"params\":" + params;
        if (in_page && !sess.empty()) msg += ",\"sessionId\":" + json_quote(sess);
        msg += "}";
        msg.push_back('\0');
        std::lock_guard<std::mutex> l(wm);
        size_t done = 0;
        while (fd >= 0 && done < msg.size()) {
            ssize_t n = ::send(fd, msg.data() + done, msg.size() - done, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            done += size_t(n);
        }
        return id;
    }

    int screen_h() const { return opt.height; }
    int css_h() const { return opt.height * page_w.load() / std::max(1, opt.width); }

    // Not "mobile": a phone lays a page that doesn't name a width out 980 px
    // wide and shrinks it to a third. Here every page is laid out as wide as
    // the screen (or as wide as the zoom asks), so its text is a size to read.
    std::string metrics() const {
        return "{\"width\":" + std::to_string(page_w.load()) + ",\"height\":" + std::to_string(css_h()) +
               ",\"deviceScaleFactor\":1,\"mobile\":false}";
    }
    void send_metrics() { send("Emulation.setDeviceMetricsOverride", metrics()); }

    void setup(const std::string& user_agent) {
        // Chromium's own name for itself, without the "Headless" that many sites turn away.
        std::string ua = user_agent;
        size_t h = ua.find("HeadlessChrome");
        if (h != std::string::npos) ua.erase(h, 8);
        if (ua.empty()) ua = "Mozilla/5.0 (X11; Linux aarch64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36";
        std::string uap = "{\"userAgent\":" + json_quote(ua);
        if (!opt.language.empty()) uap += ",\"acceptLanguage\":" + json_quote(opt.language);
        std::vector<std::pair<const char*, std::string>> page = {
            {"Emulation.setUserAgentOverride", uap + "}"},
            {"Page.enable", "{}"},
            {"Network.enable", "{}"},
            {"Emulation.setDeviceMetricsOverride", metrics()},
            {"Page.addScriptToEvaluateOnNewDocument", "{\"source\":" + json_quote(kOneWindow) + "}"},
            {"Page.addScriptToEvaluateOnNewDocument", "{\"source\":" + json_quote(kWikipediaBannerClosed) + "}"},
            {"Page.setInterceptFileChooserDialog", "{\"enabled\":true}"},
            {"Page.bringToFront", "{}"},   // the full Chromium only draws and takes keys for the page in front
            {"Page.startScreencast", "{\"format\":\"png\",\"maxWidth\":" + std::to_string(opt.width) + ",\"maxHeight\":" +
                                         std::to_string(opt.height) + ",\"everyNthFrame\":1}"}};
        // Chromium answers these in its own order, and a page asked for before
        // all of them are in place loads without a word to us: so the first
        // page waits for every answer (set_up()).
        {
            std::lock_guard<std::mutex> l(m);
            setup_left = int(page.size());
        }
        for (auto& c : page) send(c.first, c.second, true, Ask::SetUp);
        if (!opt.download_dir.empty())
            send("Browser.setDownloadBehavior",
                 "{\"behavior\":\"allow\",\"downloadPath\":" + json_quote(opt.download_dir) + ",\"eventsEnabled\":true}", false);
        send("Target.setDiscoverTargets", "{\"discover\":true}", false);
    }

    void send_blocked() {
        std::string list;
        {
            std::lock_guard<std::mutex> l(m);
            for (auto& p : blocked) list += (list.empty() ? "" : ",") + json_quote(p);
        }
        send("Network.setBlockedURLs", "{\"urls\":[" + list + "]}");
    }

    void set_up() {
        std::string url;
        {
            std::lock_guard<std::mutex> l(m);
            if (--setup_left > 0 || ready) return;
            ready = true;
            url.swap(queued_url);
        }
        event(EngineEvent::Ready);
        send_blocked();
        if (!url.empty()) go(url);
    }

    void go(const std::string& url) {
        {
            std::lock_guard<std::mutex> l(m);
            base_pending = true;
        }
        send("Page.navigate", "{\"url\":" + json_quote(url) + "}", true, Ask::Navigate);
    }

    void ask_title() { send("Runtime.evaluate", "{\"expression\":\"document.title\",\"returnByValue\":true}", true, Ask::Title); }

    void reply(const Pending& p, const Json& msg) {
        const Json& r = msg["result"];
        switch (p.ask) {
            case Ask::Targets: {
                // The page Chromium opened with, if it did: the full Chromium only
                // draws the page of its first window. Otherwise a new one.
                for (auto& t : r["targetInfos"].a) {
                    if (t["type"].str() != "page") continue;
                    {
                        std::lock_guard<std::mutex> l(m);
                        target = t["targetId"].str();
                    }
                    send("Target.attachToTarget", "{\"targetId\":" + json_quote(t["targetId"].str()) + ",\"flatten\":true}", false,
                         Ask::Attached);
                    return;
                }
                send("Target.createTarget", "{\"url\":\"about:blank\"}", false, Ask::Created);
                break;
            }
            case Ask::Created: {
                {
                    std::lock_guard<std::mutex> l(m);
                    target = r["targetId"].str();
                }
                send("Target.attachToTarget", "{\"targetId\":" + json_quote(r["targetId"].str()) + ",\"flatten\":true}", false,
                     Ask::Attached);
                break;
            }
            case Ask::Attached: {
                {
                    std::lock_guard<std::mutex> l(m);
                    session = r["sessionId"].str();
                }
                send("Browser.getVersion", "{}", false, Ask::Version);
                break;
            }
            case Ask::Version: setup(r["userAgent"].str()); break;
            case Ask::SetUp: set_up(); break;
            case Ask::Navigate: {
                std::string err = r["errorText"].str();
                // ERR_ABORTED: the address was a download, or the page went elsewhere first
                if (!err.empty() && err != "net::ERR_ABORTED") event(EngineEvent::Failed, err);
                break;
            }
            case Ask::Title: event(EngineEvent::Title, r["result"]["value"].str()); break;
            case Ask::Eval: {
                const Json& v = r["result"]["value"];
                std::string s = v.type == Json::Str ? v.s : v.type == Json::Bool ? (v.b ? "true" : "false")
                                : v.type == Json::Num ? std::to_string(v.n) : "";
                event(EngineEvent::Eval, p.tag, s);
                break;
            }
            case Ask::Base: {
                std::lock_guard<std::mutex> l(m);
                if (msg.has("error")) base_retry = true;   // between two pages: asked again once it has loaded
                else base_index = r["currentIndex"].integer();
                break;
            }
            case Ask::Back:
            case Ask::Forward: {
                int cur = r["currentIndex"].integer();
                int base;
                {
                    std::lock_guard<std::mutex> l(m);
                    base = base_index;
                }
                int to = p.ask == Ask::Back ? cur - 1 : cur + 1;
                if (to < (p.ask == Ask::Back ? base : 0) || to < 0 || size_t(to) >= r["entries"].a.size()) {
                    event(p.ask == Ask::Back ? EngineEvent::AtStart : EngineEvent::AtEnd);
                } else {
                    send("Page.navigateToHistoryEntry", "{\"entryId\":" + std::to_string(r["entries"].at(size_t(to))["id"].integer()) + "}");
                }
                break;
            }
            case Ask::None: break;
        }
    }

    void notice(const std::string& method, const Json& p) {
        if (method == "Page.screencastFrame") {
            send("Page.screencastFrameAck", "{\"sessionId\":" + std::to_string(p["sessionId"].integer()) + "}");
            auto pic = std::make_shared<Picture>();
            if (decode_frame(base64_decode(p["data"].str()), *pic)) {
                std::lock_guard<std::mutex> l(m);
                frame = std::move(pic);
                frame_new = true;
            }
        } else if (method == "Page.frameNavigated") {
            const Json& f = p["frame"];
            if (f.has("parentId")) return;
            bool base;
            {
                std::lock_guard<std::mutex> l(m);
                main_frame = f["id"].str();
                base = base_pending;
                base_pending = false;
            }
            event(EngineEvent::Navigated, f["url"].str() + f["urlFragment"].str());
            if (base) send("Page.getNavigationHistory", "{}", true, Ask::Base);
            ask_title();
        } else if (method == "Page.navigatedWithinDocument") {
            if (is_main(p["frameId"].str())) {
                event(EngineEvent::Navigated, p["url"].str());
                ask_title();
            }
        } else if (method == "Page.frameStartedLoading") {
            if (is_main(p["frameId"].str())) event(EngineEvent::Loading);
        } else if (method == "Page.frameStoppedLoading") {
            if (is_main(p["frameId"].str())) {
                bool again;
                {
                    std::lock_guard<std::mutex> l(m);
                    again = base_retry;
                    base_retry = false;
                }
                if (again) send("Page.getNavigationHistory", "{}", true, Ask::Base);
                event(EngineEvent::Loaded);
                ask_title();
            }
        } else if (method == "Page.domContentEventFired") {
            ask_title();
        } else if (method == "Page.javascriptDialogOpening") {
            event(EngineEvent::Dialog, p["message"].str(), p["type"].str(), p["defaultPrompt"].str());
        } else if (method == "Page.fileChooserOpened") {
            event(EngineEvent::FileChooser, "", "", "", p["backendNodeId"].integer());
        } else if (method == "Browser.downloadWillBegin") {
            std::string name = p["suggestedFilename"].str();
            {
                std::lock_guard<std::mutex> l(m);
                downloads[p["guid"].str()] = name;
            }
            event(EngineEvent::DownloadStarted, name);
        } else if (method == "Browser.downloadProgress") {
            std::string state = p["state"].str();
            if (state == "inProgress") return;
            std::string name;
            {
                std::lock_guard<std::mutex> l(m);
                auto it = downloads.find(p["guid"].str());
                if (it == downloads.end()) return;
                name = it->second;
                downloads.erase(it);
            }
            event(state == "completed" ? EngineEvent::DownloadDone : EngineEvent::DownloadFailed, name);
        } else if (method == "Inspector.targetCrashed") {
            event(EngineEvent::Crashed);
        } else if (method == "Target.targetCreated") {
            // A new window all the same: close it, and open what it was for here.
            const Json& t = p["targetInfo"];
            std::string id = t["targetId"].str(), mine;
            bool up;
            {
                std::lock_guard<std::mutex> l(m);
                mine = target;
                up = ready;
            }
            if (!up || t["type"].str() != "page" || id == mine || mine.empty()) return;
            send("Target.closeTarget", "{\"targetId\":" + json_quote(id) + "}", false);
            std::string url = t["url"].str();
            if (!url.empty() && url != "about:blank") go(url);
        }
    }

    bool is_main(const std::string& frame_id) {
        std::lock_guard<std::mutex> l(m);
        return main_frame.empty() || frame_id == main_frame;
    }

    void message(const std::string& text) {
        Json msg;
        if (std::getenv("ZS_BROWSER_ENGINE_TRACE")) std::fprintf(stderr, "< %.300s\n", text.c_str());
        if (!Json::parse(text, msg)) return;
        if (msg.has("id")) {
            Pending p{Ask::None, ""};
            {
                std::lock_guard<std::mutex> l(m);
                auto it = pending.find(msg["id"].integer());
                if (it == pending.end()) return;
                p = it->second;
                pending.erase(it);
            }
            reply(p, msg);
        } else if (msg.has("method")) {
            notice(msg["method"].str(), msg["params"]);
        }
    }

    // On its own thread: stop Chromium before it takes the device down. A page
    // that outgrows 512 MB doesn't fail by itself: the system swaps until
    // nothing answers, the home screen included.
    void guard_loop() {
        long total = meminfo_kb("MemTotal");
        long budget = opt.max_mb > 0 ? long(opt.max_mb) * 1024 : total > 0 ? total * 7 / 10 : 0;
        if (const char* e = std::getenv("ZS_BROWSER_ENGINE_MAX_MB")) budget = std::atol(e) * 1024;
        for (int n = 0; guarding; ++n) {
            for (int i = 0; i < 10 && guarding; ++i) usleep(50 * 1000);
            if (!guarding) break;
            // The device as a whole: almost no RAM left, and a good part of the swap in use.
            long avail = meminfo_kb("MemAvailable"), swap_total = meminfo_kb("SwapTotal"), swap_free = meminfo_kb("SwapFree");
            bool low = total > 0 && avail >= 0 && avail < total * 7 / 100 &&
                       (swap_total <= 0 || swap_free < swap_total * 65 / 100);
            // Chromium itself (every other look: it means reading each of its processes).
            bool over = !low && budget > 0 && n % 2 == 1 && group_kb(pid) > budget;
            if (!low && !over) continue;
            event(EngineEvent::Crashed, "memory");
            kill(-pid, SIGKILL);
            kill(pid, SIGKILL);
            break;
        }
    }

    void read_loop() {
        std::string buf;
        char chunk[65536];
        for (;;) {
            ssize_t n = recv(fd, chunk, sizeof chunk, 0);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            buf.append(chunk, size_t(n));
            size_t start = 0;
            for (size_t z = buf.find('\0', start); z != std::string::npos; z = buf.find('\0', start)) {
                message(buf.substr(start, z - start));
                start = z + 1;
            }
            buf.erase(0, start);
        }
        alive = false;
        event(EngineEvent::Exited);
    }
};

Engine::Engine() : d(new Impl) {}
Engine::~Engine() { stop(); }

std::string Engine::find_browser() {
    if (const char* e = std::getenv("ZS_BROWSER_ENGINE")) return executable(e) ? e : "";
#ifdef __EMSCRIPTEN__
    return "";
#else
    // The small one first: it is Chromium without the windows, which is all this needs.
    for (const char* name : {"chromium-headless-shell", "chrome-headless-shell", "chromium", "chromium-browser",
                             "google-chrome", "google-chrome-stable"}) {
        std::string p = on_path(name);
        if (!p.empty()) return p;
    }
    for (const char* path : {"/usr/lib/chromium/chromium-headless-shell", "/usr/lib/chromium/headless_shell"})
        if (executable(path)) return path;
    return "";
#endif
}

bool Engine::running() const { return d->alive; }

bool Engine::start(const EngineOptions& o) {
    stop();
#ifdef __EMSCRIPTEN__
    (void)o;
    return false;
#else
    if (o.binary.empty()) return false;
    d->opt = o;
    d->page_w = o.width;
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) return false;
    // Chromium reads its orders on descriptor 3 and answers on 4: both are its
    // end of this socket. Ours are moved clear of 3 and 4 first.
    int mine = fcntl(sv[0], F_DUPFD_CLOEXEC, 10), theirs = fcntl(sv[1], F_DUPFD_CLOEXEC, 10);
    close(sv[0]);
    close(sv[1]);
    if (mine < 0 || theirs < 0) {
        if (mine >= 0) close(mine);
        if (theirs >= 0) close(theirs);
        return false;
    }
    std::string size = "--window-size=" + std::to_string(o.width) + "," + std::to_string(o.height);
    std::string profile = "--user-data-dir=" + o.profile_dir;
    std::vector<std::string> args = {
        o.binary, "--headless", "--remote-debugging-pipe", profile, size, "--no-first-run", "--no-default-browser-check",
        "--hide-scrollbars", "--disable-gpu", "--disable-extensions", "--disable-sync", "--disable-background-networking",
        "--disable-component-update", "--disable-breakpad", "--disable-default-apps", "--password-store=basic",
        "--use-mock-keychain", "--autoplay-policy=user-gesture-required",
        // 512 MB of RAM: one page, one process for it, a small JavaScript heap and disk cache
        "--renderer-process-limit=1", "--disable-site-isolation-trials", "--enable-low-end-device-mode",
        "--js-flags=--max-old-space-size=192", "--disk-cache-size=33554432", "--media-cache-size=8388608",
        "--disable-features=Translate,MediaRouter,OptimizationHints,site-per-process,IsolateOrigins,BackForwardCache"};
    if (geteuid() == 0) args.push_back("--no-sandbox");   // Chromium's sandbox refuses to run as root
    if (const char* extra = std::getenv("ZS_BROWSER_ENGINE_FLAGS")) {
        std::string e = extra;
        for (size_t i = 0; i < e.size();) {
            size_t sp = e.find(' ', i);
            if (sp == std::string::npos) sp = e.size();
            if (sp > i) args.push_back(e.substr(i, sp - i));
            i = sp + 1;
        }
    }
    // ZeroShell is the last thing the system gives up when memory runs out
    // (its service says so), and what it starts inherits that. Chromium is to be
    // the first: a shell raises its score, then becomes Chromium.
    std::vector<std::string> launch = {"/bin/sh", "-c", "echo 900 > /proc/self/oom_score_adj 2>/dev/null; exec \"$0\" \"$@\""};
    launch.insert(launch.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (auto& a : launch) argv.push_back(&a[0]);
    argv.push_back(nullptr);

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    const char* log = std::getenv("ZS_BROWSER_ENGINE_LOG");
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 2, log ? log : "/dev/null", O_WRONLY | O_CREAT | O_TRUNC, 0600);
    posix_spawn_file_actions_adddup2(&fa, theirs, 3);
    posix_spawn_file_actions_adddup2(&fa, theirs, 4);
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);   // its own group: stop() ends its helpers too
    posix_spawnattr_setpgroup(&at, 0);
    // No system D-Bus for Chromium: it doesn't need one (downloads and uploads
    // go over the DevTools pipe), and when it has one it wakes bluetoothd and
    // upowerd on every start, so Bluetooth came on while Settings had it off.
    std::vector<std::string> envs;
    for (char** e = environ; *e; ++e)
        if (std::strncmp(*e, "DBUS_SYSTEM_BUS_ADDRESS=", 24) != 0) envs.emplace_back(*e);
    envs.emplace_back("DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent");
    std::vector<char*> envp;
    for (auto& e : envs) envp.push_back(&e[0]);
    envp.push_back(nullptr);
    pid_t pid = 0;
    int rc = posix_spawn(&pid, "/bin/sh", &fa, &at, argv.data(), envp.data());
    posix_spawnattr_destroy(&at);
    posix_spawn_file_actions_destroy(&fa);
    close(theirs);
    if (rc != 0) {
        close(mine);
        return false;
    }
    d->fd = mine;
    d->pid = pid;
    d->alive = true;
    {
        std::lock_guard<std::mutex> l(d->m);
        d->ready = false;
        d->session.clear();
        d->target.clear();
        d->main_frame.clear();
        d->pending.clear();
        d->events.clear();
        d->downloads.clear();
        d->frame.reset();
        d->frame_new = false;
    }
    Impl* impl = d.get();
    d->reader = std::thread([impl] { impl->read_loop(); });
    d->guarding = true;
    d->guard = std::thread([impl] { impl->guard_loop(); });
    d->send("Target.getTargets", "{}", false, Ask::Targets);
    return true;
#endif
}

void Engine::stop() {
    d->guarding = false;
    if (d->guard.joinable()) d->guard.join();
    if (d->pid > 0) {
        kill(-d->pid, SIGTERM);
        kill(d->pid, SIGTERM);
    }
    if (d->fd >= 0) shutdown(d->fd, SHUT_RDWR);   // wakes the reader
    if (d->reader.joinable()) d->reader.join();
    if (d->pid > 0) {
        int status = 0;
        bool gone = false;
        for (int i = 0; i < 40 && !gone; ++i) {   // two seconds to leave by itself
            pid_t r = waitpid(d->pid, &status, WNOHANG);
            gone = r == d->pid || (r < 0 && errno != EINTR);
            if (!gone) usleep(50 * 1000);
        }
        if (!gone) {
            kill(-d->pid, SIGKILL);
            kill(d->pid, SIGKILL);
            while (waitpid(d->pid, &status, 0) < 0 && errno == EINTR) {}
        }
        kill(-d->pid, SIGKILL);   // any helper still about
        d->pid = 0;
    }
    {
        std::lock_guard<std::mutex> l(d->wm);
        if (d->fd >= 0) close(d->fd);
        d->fd = -1;
    }
    d->alive = false;
    std::lock_guard<std::mutex> l(d->m);
    d->ready = false;
    d->queued_url.clear();
}

void Engine::navigate(const std::string& url) {
    {
        std::lock_guard<std::mutex> l(d->m);
        if (!d->ready) {
            d->queued_url = url;
            return;
        }
    }
    d->go(url);
}

void Engine::reload() { d->send("Page.reload", "{}"); }
void Engine::stop_loading() { d->send("Page.stopLoading", "{}"); }
void Engine::back() { d->send("Page.getNavigationHistory", "{}", true, Ask::Back); }
void Engine::forward() { d->send("Page.getNavigationHistory", "{}", true, Ask::Forward); }

void Engine::set_page_width(int css_w) {
    d->page_w = std::max(d->opt.width, css_w);
    d->send_metrics();
}
int Engine::page_width() const { return d->page_w; }
int Engine::page_height() const { return d->css_h(); }

void Engine::key(const std::string& name, bool shift) {
    for (auto& k : kKeys) {
        if (name != k.name) continue;
        std::string common = std::string("\"key\":\"") + k.name + "\",\"code\":\"" + k.code +
                             "\",\"windowsVirtualKeyCode\":" + std::to_string(k.vk) +
                             ",\"nativeVirtualKeyCode\":" + std::to_string(k.vk) + ",\"modifiers\":" + (shift ? "8" : "0");
        std::string down = "{\"type\":\"" + std::string(k.text[0] ? "keyDown" : "rawKeyDown") + "\"," + common;
        if (k.text[0]) down += ",\"text\":" + json_quote(k.text);
        d->send("Input.dispatchKeyEvent", down + "}");
        d->send("Input.dispatchKeyEvent", "{\"type\":\"keyUp\"," + common + "}");
        return;
    }
}

void Engine::type(const std::string& text) {
    for (size_t i = 0; i < text.size();) {
        unsigned char ch = (unsigned char)text[i];
        if (ch >= 0x20 && ch < 0x7F) {
            // a key press, so pages that listen for keys (games, shortcuts, search-as-you-type) hear it
            std::string s(1, char(ch));
            int vk = std::isalpha(ch) ? std::toupper(ch) : ch;
            std::string code = std::isalpha(ch) ? std::string("Key") + char(std::toupper(ch))
                               : std::isdigit(ch) ? std::string("Digit") + char(ch) : ch == ' ' ? "Space" : "";
            std::string common = "\"key\":" + json_quote(s) + ",\"code\":" + json_quote(code) +
                                 ",\"windowsVirtualKeyCode\":" + std::to_string(vk) + ",\"modifiers\":" +
                                 (std::isupper(ch) ? "8" : "0");
            d->send("Input.dispatchKeyEvent", "{\"type\":\"keyDown\"," + common + ",\"text\":" + json_quote(s) +
                                                  ",\"unmodifiedText\":" + json_quote(s) + "}");
            d->send("Input.dispatchKeyEvent", "{\"type\":\"keyUp\"," + common + "}");
            ++i;
            continue;
        }
        // anything else (accents, other alphabets): as text, a whole character at a time
        size_t e = i + 1;
        while (e < text.size() && ((unsigned char)text[e] & 0xC0) == 0x80) ++e;
        if (ch >= 0x80) d->send("Input.insertText", "{\"text\":" + json_quote(text.substr(i, e - i)) + "}");
        i = e;
    }
}

namespace {
std::string at(const Engine& e, int w, int x, int y) {
    // screen pixels -> the page's
    double k = double(e.page_width()) / std::max(1, w);
    return "\"x\":" + std::to_string(int(x * k)) + ",\"y\":" + std::to_string(int(y * k));
}
}  // namespace

void Engine::move(int x, int y) {
    d->send("Input.dispatchMouseEvent", "{\"type\":\"mouseMoved\"," + at(*this, d->opt.width, x, y) + "}");
}

void Engine::click(int x, int y) {
    std::string p = at(*this, d->opt.width, x, y);
    d->send("Input.dispatchMouseEvent", "{\"type\":\"mousePressed\"," + p + ",\"button\":\"left\",\"clickCount\":1}");
    d->send("Input.dispatchMouseEvent", "{\"type\":\"mouseReleased\"," + p + ",\"button\":\"left\",\"clickCount\":1}");
}

void Engine::wheel(int x, int y, int dx, int dy) {
    double k = double(page_width()) / std::max(1, d->opt.width);
    d->send("Input.dispatchMouseEvent", "{\"type\":\"mouseWheel\"," + at(*this, d->opt.width, x, y) +
                                            ",\"deltaX\":" + std::to_string(int(dx * k)) +
                                            ",\"deltaY\":" + std::to_string(int(dy * k)) + "}");
}

void Engine::eval(const std::string& js, const std::string& tag, bool wait) {
    d->send("Runtime.evaluate",
            "{\"expression\":" + json_quote(js) + ",\"returnByValue\":true,\"userGesture\":true" +
                (wait ? ",\"awaitPromise\":true" : "") + "}",
            true, Ask::Eval, tag);
}

void Engine::block(const std::vector<std::string>& patterns) {
    bool up;
    {
        std::lock_guard<std::mutex> l(d->m);
        d->blocked = patterns;
        up = d->ready;
    }
    if (up) d->send_blocked();   // before Ready: set_up() sends it, ahead of the first page
}

void Engine::dialog(bool accept, const std::string& text) {
    d->send("Page.handleJavaScriptDialog",
            std::string("{\"accept\":") + (accept ? "true" : "false") + ",\"promptText\":" + json_quote(text) + "}");
}

void Engine::set_file(int control, const std::string& path) {
    d->send("DOM.setFileInputFiles", "{\"files\":[" + json_quote(path) + "],\"backendNodeId\":" + std::to_string(control) + "}");
}

bool Engine::take_frame(std::shared_ptr<Picture>& out) {
    std::lock_guard<std::mutex> l(d->m);
    if (!d->frame_new || !d->frame) return false;
    d->frame_new = false;
    out = d->frame;
    return true;
}

std::vector<EngineEvent> Engine::take_events() {
    std::lock_guard<std::mutex> l(d->m);
    std::vector<EngineEvent> out;
    out.swap(d->events);
    return out;
}

}  // namespace zs::web
