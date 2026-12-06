// Browser: a web browser for the small screen, with two ways to show a page.
//
// The page view (page.cpp) shows a page as its text, links, pictures and
// forms, laid out for 320 pixels: fast, light, and all most pages need.
// Markdown is shown formatted, feeds as their stories, anything else as text.
//
// The full view (full.cpp) is the page as Chromium draws it, JavaScript and
// CSS and all, for the sites that need them. V switches between the two, and a
// page that is plainly drawn by JavaScript opens in the full view by itself.
// Chromium isn't part of ZeroOS: without it there is only the page view.
//
// A page is a Control screen (docs/UX.md in the OS): its letters work as
// they are, and every one is in its action list, so the soft-key bar, the
// Tab menu and the key sheet (0) show them:
//   Up / Down, J / K  scroll a line      Fn Page Up / Down   a screen
//   Left / Right   previous / next link or form control
//   Enter          open the link, type in the box, tick the box, press the button
//   Esc, Bksp      back      N  forward  G  type an address (or words to search;
//                  it suggests websites, and Ctrl H/W/C/O/N/E type https:// www. .com ...)
//   S  search      C  contents (a List of the headings)   F  find on the page
//   B  bookmark    L  history            I  pictures on / off
//   R  reload      H  home (bookmarks)   V  full view / page view
//   T  tabs        W  close the tab      O  open the link in a new tab
//   D  save the link (or the page) to Downloads           U  the page's source
// In the full view M is a pointer the arrows move and Z shows more of a wide
// page; Enter on a text box starts typing into the page, Esc ends it.
//
// Pictures (PNG, JPEG, GIF, BMP) are fetched after the page shows, on a
// thread of their own, decoded by picture.cpp and laid in as they arrive.
// Cookies are kept in ~/.config/zeroos/browser/cookies.txt, so sites that
// need a sign-in remember it.
//
// GitHub links open the file behind them (github.com/o/r is its README.md),
// so docs come as Markdown, not GitHub's heavy HTML. Pages are fetched with
// curl on a worker thread (net.cpp) and kept in ~/.cache/zeroos/browser, so a
// page read once can be read again offline. Other apps can open a page with
// shell_open_app("browser", "<url or file path>").
#include <dirent.h>
#include <ftw.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include "apps/browser/address.h"
#include "apps/browser/full.h"
#include "apps/browser/json.h"
#include "apps/browser/net.h"
#include "apps/browser/page.h"
#include "apps/browser/picture.h"
#include "apps/common.h"
#include "platform/keys.h"
#include "ui/list_view.h"
#include "ui/fileio.h"
#include "apps/kit/look.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace zs {
namespace {
using namespace theme;
using namespace web;

constexpr const char* kHomeUrl = "about:home";
constexpr int kPad = 6;      // left and right margin
constexpr int kTitleH = 16;  // the title row
constexpr size_t kMaxPictures = 40;      // per page
constexpr size_t kMaxHistory = 300;      // remembered visits
constexpr size_t kMaxTabs = 9;           // 1 to 9 pick one
constexpr size_t kMaxDownloads = 3;      // at a time
constexpr int kEngineIdleTicks = 900;    // ~90 s out of the full view: Chromium is closed, its memory given back

const char* const kOs = "https://github.com/hartj77-blip/CardPuter-OS.4ME-U/blob/HEAD/";

using Bookmarks = std::vector<std::pair<std::string, std::string>>;   // (url, title)

std::string home_page(const Bookmarks& bookmarks) {
    std::string os = kOs;
    std::string md;
    if (!bookmarks.empty()) {
        md += "## Bookmarks\n\n";
        for (auto& b : bookmarks) {
            std::string t;
            for (char ch : b.second.empty() ? short_url(b.first) : b.second) {
                if (std::strchr("\\[]*_`<>&", ch)) t += '\\';
                t += ch;
            }
            md += "- [" + t + "](<" + b.first + ">)\n";
        }
        md += "\n";
    }
    md += "Press **S** to search the web, **G** to type an address, **B** to bookmark a page, **T** for tabs, "
          "and **V** for the full view of a page that needs JavaScript.\n\n"
        "## ZeroOS\n\n"
        "- [ZeroOS README](https://github.com/hartj77-blip/CardPuter-OS.4ME-U)\n"
        "- [Apps README](https://github.com/hartj77-blip/CardPuter-Apps.4ME-U)\n\n"
        "## Using it\n\n";
    struct Doc {
        const char* name;
        const char* file;
    };
    static const Doc using_it[] = {{"Keys", "KEYS"}, {"Apps", "APPS"}, {"Updates", "UPDATE"},
                                   {"Battery and performance", "PERFORMANCE"}};
    static const Doc apps[] = {{"AI", "AI"},         {"Camera", "CAMERA"},     {"Car", "CAR"},
                               {"Dev Tools", "DEV"}, {"Dock", "DOCK"},
                               {"GPS and LoRa", "EXPANSION"}, {"IR Remote", "IR"}, {"Libretro", "GAMES"},
                               {"Media and Jellyfin", "JELLYFIN"},
                               {"Remote", "REMOTE"}, {"Sync", "SYNC"},         {"Tether", "TETHER"}};
    static const Doc dev[] = {{"Architecture", "ARCHITECTURE"}, {"Interface spec", "UX"},
                              {"Hardware notes", "HARDWARE"}, {"Hardware test checklist", "HARDWARE-TEST"},
                              {"Roadmap", "ROADMAP"}};
    auto list = [&](const Doc* d, size_t n) {
        for (size_t i = 0; i < n; ++i) md += std::string("- [") + d[i].name + "](" + os + "docs/" + d[i].file + ".md)\n";
        md += "\n";
    };
    list(using_it, std::size(using_it));
    md += "## App guides\n\n";
    list(apps, std::size(apps));
    md += "## Development\n\n";
    list(dev, std::size(dev));
    md += "## On this device\n\n- [Home folder](file://" + home_dir() + "/)\n- [Downloads](file://" + home_dir() +
          "/Downloads/)\n";
    return md;
}

// ---- where things are kept ------------------------------------------------------

std::string cache_dir() { return home_dir() + "/.cache/zeroos/browser"; }

// Bookmarks, history, cookies and settings: ~/.config/zeroos/browser.
std::string data_dir() {
    std::string d = home_dir() + "/.config";
    mkdir(d.c_str(), 0755);
    mkdir((d + "/zeroos").c_str(), 0755);
    d += "/zeroos/browser";
    mkdir(d.c_str(), 0700);
    return d;
}

std::string downloads_dir() {
    std::string d = home_dir() + "/Downloads";
    mkdir(d.c_str(), 0755);
    return d;
}

// The full view's Chromium keeps its own cookies, cache and settings here.
std::string engine_dir() { return data_dir() + "/chromium"; }

// "url<TAB>title" lines.
Bookmarks read_list(const std::string& path) {
    Bookmarks out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        size_t t = line.find('\t');
        std::string url = line.substr(0, t), title = t == std::string::npos ? "" : line.substr(t + 1);
        if (!url.empty()) out.push_back({url, title});
    }
    return out;
}

void write_list(const std::string& path, const Bookmarks& list) {
    std::string s;
    for (auto& e : list) {
        std::string t = e.second;
        std::replace(t.begin(), t.end(), '\t', ' ');
        std::replace(t.begin(), t.end(), '\n', ' ');
        s += e.first + "\t" + t + "\n";
    }
    write_file_atomic(path, s, 0600);
}

// Delete a folder and what is in it.
void remove_tree(const std::string& path) {
    nftw(path.c_str(), [](const char* p, const struct stat*, int, struct FTW*) { return remove(p); }, 16,
         FTW_DEPTH | FTW_PHYS);
}

std::string size_text(long long bytes) {
    if (bytes < 1024) return fmt("%lld B", bytes);
    if (bytes < 1024 * 1024) return fmt("%lld KB", bytes / 1024);
    return fmt("%.1f MB", double(bytes) / (1024.0 * 1024.0));
}

#ifdef __EMSCRIPTEN__
// ---- fetching in the browser simulator ------------------------------------------
//
// No curl and no threads in a web page: the page's own fetch(), started here
// and polled from tick(). A web page may only read a site that allows it
// (CORS): GitHub's raw files, Wikipedia's API and many picture hosts do, most
// sites don't. The Cardputer itself has no such limit.

EM_JS(int, zs_web_fetch_start, (const char* url, const char* post), {
    const jobs = Module.zsFetches || (Module.zsFetches = {});
    const id = Module.zsFetchNext = (Module.zsFetchNext || 0) + 1;
    const job = jobs[id] = {state: 0};
    const opts = {credentials: 'omit', redirect: 'follow'};
    const body = UTF8ToString(post);
    if (body) {
        opts.method = 'POST';
        opts.body = body;
        opts.headers = {'Content-Type': 'application/x-www-form-urlencoded'};
    }
    fetch(UTF8ToString(url), opts).then(async (r) => {
        job.status = r.status;
        job.parts = [null, new TextEncoder().encode(r.headers.get('content-type') || ''),
                     new TextEncoder().encode(r.url || '')];
        job.parts[0] = new Uint8Array(await r.arrayBuffer());
        job.state = 1;
    }).catch(() => { job.state = -1; });
    return id;
});
// 0: still loading, 1: done, -1: couldn't fetch (offline, or the site doesn't allow it).
EM_JS(int, zs_web_fetch_state, (int id), {
    const j = (Module.zsFetches || {})[id];
    return j ? j.state : -1;
});
EM_JS(int, zs_web_fetch_status, (int id), { return Module.zsFetches[id].status; });
// part 0: the body, 1: the content type, 2: the address after redirects
EM_JS(int, zs_web_fetch_size, (int id, int part), { return Module.zsFetches[id].parts[part].length; });
EM_JS(void, zs_web_fetch_copy, (int id, int part, char* out), {
    HEAPU8.set(Module.zsFetches[id].parts[part], out);
});
EM_JS(void, zs_web_fetch_free, (int id), {
    if (Module.zsFetches) delete Module.zsFetches[id];
});

std::string web_part(int id, int part) {
    std::string s(size_t(zs_web_fetch_size(id, part)), '\0');
    if (!s.empty()) zs_web_fetch_copy(id, part, &s[0]);
    return s;
}

// Pages here are served over https, so http:// can't be fetched: try https.
std::string web_url(const std::string& url) {
    std::string u = url.compare(0, 7, "http://") == 0 ? "https://" + url.substr(7) : url;
    std::string out;
    for (char ch : u) out += ch == ' ' ? std::string("%20") : std::string(1, ch);
    return out;
}

// A finished fetch as Fetched (false while it is still loading). Frees it.
bool web_poll(int id, const std::string& url, Fetched& f) {
    int st = zs_web_fetch_state(id);
    if (st == 0) return false;
    f = Fetched{};
    f.url = url;
    if (st < 0) {
        f.error = "The simulator can't open this site: it doesn't let other web pages read it (CORS), "
                  "or you're offline. The Cardputer opens any site.";
    } else {
        int code = zs_web_fetch_status(id);
        f.status = code;
        f.content_type = web_part(id, 1);
        std::string u = web_part(id, 2);
        if (!u.empty()) f.url = u;
        if (code < 200 || code >= 300) {
            f.error = code == 404 ? "Not found (404)" : fmt("The server said %d", code);
        } else {
            f.body = web_part(id, 0);
            if (f.body.size() > kMaxPageBytes) f.error = "Too large to show";
            else f.ok = true;
        }
    }
    zs_web_fetch_free(id);
    return true;
}
#endif

struct Job {
    std::mutex m;
    bool done = false;
    Fetched result;
    std::atomic<int> pid{0};
    Request req;
    int web_id = 0;              // the simulator: the fetch() in flight
    bool readme_tried = false;   // the simulator: a GitHub folder's README.md was tried
};

// The pictures of one page, fetched and decoded one after another.
struct PictureJob {
    struct Want {
        int image;
        std::string url;   // resolved, or a data: URI
        int w, h;          // the size the page asks for (0: not given)
    };
    std::vector<Want> wants;
    std::string page;      // the page they are on (the Referer some picture hosts check)
    int max_w = 0, max_h = 0;

    std::mutex m;
    std::vector<std::pair<int, std::shared_ptr<Picture>>> ready;   // taken by tick()
    bool done = false;
    std::atomic<bool> cancel{false};
    std::atomic<int> pid{0};

    void add(const Want& w, const std::string& bytes) {
        auto p = std::make_shared<Picture>();
        if (!decode_picture(bytes, w.w, w.h, max_w, max_h, kBg, *p)) return;
        std::lock_guard<std::mutex> l(m);
        ready.push_back({w.image, std::move(p)});
    }

    // On its own thread (the Cardputer).
    void run() {
        for (auto& w : wants) {
            if (cancel) break;
            std::string bytes;
            if (!data_uri(w.url, bytes)) {
                Request r;
                r.url = w.url;
                r.picture = true;
                r.referer = page;
                Fetched f = load(r, true, &pid);
                if (!f.ok || f.status >= 300 || cancel) continue;
                bytes = std::move(f.body);
            }
            add(w, bytes);
        }
        std::lock_guard<std::mutex> l(m);
        done = true;
    }

#ifdef __EMSCRIPTEN__
    // The simulator: one step per tick, a fetch() at a time.
    size_t next = 0;
    int web_id = 0;

    void step() {
        for (int decoded = 0; decoded < 2 && !done;) {
            if (web_id) {
                Fetched f;
                if (!web_poll(web_id, wants[next].url, f)) return;
                web_id = 0;
                if (f.ok) {
                    cache_put(wants[next].url, f);
                    add(wants[next], f.body);
                }
                ++next;
                ++decoded;
                continue;
            }
            if (next >= wants.size()) {
                done = true;
                return;
            }
            std::string bytes;
            Fetched cached;
            if (data_uri(wants[next].url, bytes) || (cache_get(wants[next].url, cached) && !cached.body.empty())) {
                add(wants[next], bytes.empty() ? cached.body : bytes);
                ++next;
                ++decoded;
                continue;
            }
            web_id = zs_web_fetch_start(web_url(wants[next].url).c_str(), "");
            return;
        }
    }

    ~PictureJob() {
        if (web_id) zs_web_fetch_free(web_id);
    }
#endif
};

// A file on its way to Downloads.
struct Download {
    std::string name, path;   // "report.pdf", ~/Downloads/report.pdf
    std::mutex m;
    bool done = false;
    Fetched result;
    std::atomic<int> pid{0};
    std::thread worker;
};

// A decoded picture as LVGL draws it (the descriptor points into pic).
struct Shown {
    std::shared_ptr<Picture> pic;
    lv_image_dsc_t dsc{};
};

void describe(lv_image_dsc_t& dsc, const Picture& pic) {
    dsc = lv_image_dsc_t{};
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    dsc.header.w = uint32_t(pic.w);
    dsc.header.h = uint32_t(pic.h);
    dsc.header.stride = uint32_t(pic.w * 2);
    dsc.data_size = uint32_t(pic.pixels.size() * 2);
    dsc.data = reinterpret_cast<const uint8_t*>(pic.pixels.data());
}

// What has the keys' attention in the page Chromium shows, as JSON: a text
// box (typing goes to it), a list to choose from, a tick box, something else
// that Enter presses, or nothing.
const char* const kActiveJs =
    "(() => {"
    "  let e = document.activeElement;"
    "  while (e && e.shadowRoot && e.shadowRoot.activeElement) e = e.shadowRoot.activeElement;"
    "  if (!e || e === document.body || e === document.documentElement) return JSON.stringify({kind: 'none'});"
    "  const tag = e.tagName.toLowerCase();"
    "  if (tag === 'select') return JSON.stringify({kind: 'select', selected: e.selectedIndex,"
    "    options: Array.from(e.options).map(o => o.disabled ? null : (o.label || o.text || '').trim().slice(0, 80))});"
    "  const t = (e.getAttribute('type') || 'text').toLowerCase();"
    "  if (tag === 'input' && (t === 'checkbox' || t === 'radio')) return JSON.stringify({kind: 'check'});"
    "  const texty = tag === 'textarea' || e.isContentEditable ||"
    "    (tag === 'input' && !/^(button|submit|reset|file|image|range|color|hidden)$/.test(t));"
    "  return JSON.stringify({kind: texty ? 'text' : 'other'});"
    "})()";

// ---- the screen -------------------------------------------------------------------

const lv_font_t* font_for(Style s) {
    switch (s) {
        case Style::H1: return &zs_font_20;
        case Style::H2: return &zs_font_16;
        case Style::H3: return &zs_font_14;
        default: return &zs_font_12;
    }
}

uint32_t color_for(Style s) {
    switch (s) {
        case Style::Strong: return kText;
        case Style::Code: return kInfo;
        case Style::Muted:
        case Style::Quote: return kMuted;
        case Style::H1:
        case Style::H2:
        case Style::H3: return kText;
        default: return kGrey7;
    }
}

class BrowserApp : public App {
public:
    ~BrowserApp() override {
        stop();
        stop_pictures();
        for (auto& d : downloads_) {
            if (int pid = d->pid.load()) kill(pid, SIGTERM);
            if (d->worker.joinable()) d->worker.join();
        }
        if (full_timer_) lv_timer_delete(full_timer_);
        engine_.reset();
    }

    void build(lv_obj_t* root) override {
        root_ = root;
        title_ = label(root, "", &zs_font_12, kAccent);
        lv_obj_set_pos(title_, kPad, 1);
        lv_obj_set_width(title_, kScreenW - 2 * kPad - 40);
        lv_label_set_long_mode(title_, LV_LABEL_LONG_DOT);
        pos_ = label(root, "", &zs_font_12, kMuted);
        lv_obj_align(pos_, LV_ALIGN_TOP_RIGHT, -kPad, 1);

        view_ = lv_obj_create(root);
        style_plain(view_);
        lv_obj_set_pos(view_, 0, kTitleH);
        lv_obj_set_size(view_, kScreenW, view_h());
        lv_obj_remove_flag(view_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(view_, LV_OBJ_FLAG_CLICKABLE);

        metrics_.width = [](const std::string& s, Style st) {
            return int(lv_text_get_width(s.c_str(), uint32_t(s.size()), font_for(st), 0));
        };
        metrics_.height = [](Style st) { return int(lv_font_get_line_height(font_for(st))); };
        metrics_.image_size = [this](int i, int& w, int& h) {
            auto it = shown_.find(i);
            if (it == shown_.end()) return false;
            w = it->second->pic->w;
            h = it->second->pic->h;
            return true;
        };

        NetSetup net;
        net.cache_dir = cache_dir();
        net.cookie_jar = data_dir() + "/cookies.txt";
        net.language = language_from_env(std::getenv("LANG"));
        net_setup(net);

        bookmarks_ = read_list(data_dir() + "/bookmarks");
        visited_ = read_list(data_dir() + "/history");
        std::ifstream set(data_dir() + "/settings");
        std::string line;
        while (std::getline(set, line))
            if (line == "pictures=off") pictures_on_ = false;

        // The full view's pictures come at their own pace, faster than tick().
        full_timer_ = lv_timer_create([](lv_timer_t* t) { static_cast<BrowserApp*>(lv_timer_get_user_data(t))->full_poll(); },
                                      40, this);

        tabs_.emplace_back();
        set_actions();
        std::string arg = shell_app_arg();
        if (!arg.empty() && arg[0] == '/') arg = "file://" + arg;
        go(arg.empty() ? kHomeUrl : arg);
    }

    void tick() override {
        take_pictures();
        take_downloads();
        // Chromium costs memory: once the full view has been left a while, it goes.
        if (engine_ && !full_ && ++engine_idle_ > kEngineIdleTicks) engine_.reset();
        if (full_) {
            ++dots_;
            update_pos();
        }
        if (grab_.active) grab_tick();
        if (!job_) return;
#ifdef __EMSCRIPTEN__
        if (job_->web_id) {
            Fetched f;
            if (web_poll(job_->web_id, job_->req.url, f)) {
                job_->web_id = 0;
                // A folder on GitHub ("apps/battery" from a README): try its README, as load() does.
                std::string last = job_->req.url.substr(job_->req.url.rfind('/') + 1);
                if (!f.ok && f.status == 404 && !job_->readme_tried &&
                    job_->req.url.find("raw.githubusercontent.com/") != std::string::npos &&
                    last.find('.') == std::string::npos) {
                    job_->readme_tried = true;
                    std::string alt = job_->req.url + (job_->req.url.back() == '/' ? "" : "/") + "README.md";
                    job_->web_id = zs_web_fetch_start(alt.c_str(), "");
                } else {
                    Fetched cached;
                    if (f.ok) cache_put(cache_key(job_->req), f);
                    else if (!job_->req.is_post && cache_get(cache_key(job_->req), cached)) {
                        cached.error = f.error;   // shown as "offline copy"
                        f = std::move(cached);
                    }
                    job_->result = std::move(f);
                    job_->done = true;
                }
            }
        }
#endif
        {
            std::lock_guard<std::mutex> l(job_->m);
            if (!job_->done) {
                ++dots_;
                update_pos();
                return;
            }
        }
        Fetched f = std::move(job_->result);
        if (worker_.joinable()) worker_.join();
        job_.reset();
        loaded(f);
    }

    bool on_key(uint32_t key) override {
        if (input_) return sites_ && site_key(key);   // typing
        if (picker_) return picker_list_.key(key);
        if (full_) return full_key(key);
        if (install_offer_ && (key == LV_KEY_ENTER || key == '\r')) {
            install_engine();
            return true;
        }
        switch (key) {
            case LV_KEY_DOWN: case 'j': scroll(1); return true;
            case LV_KEY_UP: case 'k': scroll(-1); return true;
            case kKeyPageDown: page(1); return true;
            case kKeyPageUp: page(-1); return true;
            case LV_KEY_HOME: top(); return true;
            case LV_KEY_END: bottom(); return true;
            case LV_KEY_RIGHT: next_link(1); return true;
            case LV_KEY_LEFT: next_link(-1); return true;
            case LV_KEY_ENTER: case '\r': follow(); return true;
            case LV_KEY_BACKSPACE: return on_back();
            case 'c': case 'C': open_contents(); return true;
            case 'i': case 'I': toggle_pictures(); return true;
            case 'o': case 'O': open_in_tab(); return true;
            case 'd': case 'D': save(); return true;
            case 'u': case 'U': toggle_source(); return true;
            default: return common_key(key);
        }
    }

    bool on_back() override {
        if (input_) {
            auto cancel = std::move(cancel_);
            cancel_ = nullptr;
            close_input();
            if (cancel) cancel();
            return true;
        }
        if (picker_) {
            auto cancel = std::move(picker_cancel_);
            close_picker();
            if (cancel) cancel();
            return true;
        }
        if (full_) {
            if (fmode_ != FullMode::Browse) {   // out of typing or the pointer first
                set_full_mode(FullMode::Browse);
                return true;
            }
            if (engine_) engine_->back();   // AtStart: the page before the full view (back_step())
            return true;
        }
        if (job_ || grab_.active) {   // stop loading
            stop();
            show_message(LV_SYMBOL_CLOSE " Stopped");
            return true;
        }
        return back_step();
    }

private:
    struct Visit {
        std::string url;        // with #fragment
        size_t top = 0;
        bool is_post = false;   // a form sent with POST...
        std::string post;       // ...its body...
        bool multipart = false;
        std::vector<Submission::Part> parts;   // ...or its parts, if it sends files
        std::string referer;    // the page the link or form was on
        bool full = false;      // shown in the full view
        bool source = false;    // shown as its source
        bool keep_page_view = false;   // V chose the page view: it doesn't jump to the full view by itself
        bool via_engine = false;       // the page view of what Chromium loaded (a site curl is turned away from)
        int more = 0;                  // via_engine: how many times "More posts" asked for a longer page
    };
    // A page Chromium is loading out of sight, to be read into the page view once it has settled.
    struct Grab {
        bool active = false;
        std::string url;       // the address it ended up at
        bool loaded = false;   // Chromium says the page has loaded
        bool asked = false;    // waiting for an answer about its size
        bool taking = false;   // the page itself has been asked for
        int ticks = 0;
        int more = 0;          // further parts of a list to fetch with the page
        int size = -1;         // its size when last asked: the same twice means it has settled
        int asks = 0;
    };
    struct Tab {
        std::vector<Visit> back;      // this tab's Back steps; the last is the page showing
        std::vector<Visit> forward;   // what Back left, for N
        std::string title;
    };
    enum class FullMode { Browse, Type, Point };

    int view_h() const { return kBodyH - kTitleH; }
    std::vector<Visit>& hist() { return tabs_[tab_].back; }

    void set_actions() {
        std::vector<Action> a;
        if (full_ && fmode_ == FullMode::Type) {
            a.push_back({"Typing in the page", 0, nullptr, nullptr});
            a.push_back({"Done", 0, "Esc", nullptr});
            a.push_back({"Send", 0, "Enter", nullptr});
            shell_set_actions(std::move(a));
            return;
        }
        if (full_ && fmode_ == FullMode::Point) {
            a.push_back({"Click", 0, "Enter", nullptr});
            a.push_back({"Move", 0, LV_SYMBOL_LEFT LV_SYMBOL_RIGHT LV_SYMBOL_UP LV_SYMBOL_DOWN, nullptr});
            a.push_back({"Scroll", 0, "J K", nullptr});
            a.push_back({"Done", 0, "Esc", nullptr});
            shell_set_actions(std::move(a));
            return;
        }
        a.push_back({full_ ? "Press" : "Open", 0, "Enter", nullptr});
        a.push_back({"Address", 'g', "G", [this] { ask_address(); }});
        a.push_back({"Search", 's', "S", [this] { ask_search(); }});
        a.push_back({"Links", 0, LV_SYMBOL_LEFT LV_SYMBOL_RIGHT, nullptr});
        a.push_back({"Back", 0, "Esc", nullptr});
        a.push_back({full_ ? "Page view" : "Full view", 'v', "V", [this] { toggle_view(); }});
        a.push_back({"Tabs", 't', "T", [this] { open_tabs(); }});
        if (full_) {
            a.push_back({"Pointer", 'm', "M", [this] { set_full_mode(FullMode::Point); }});
            a.push_back({"Zoom", 'z', "Z", [this] { zoom(); }});
        }
        a.push_back({"Forward", 'n', "N", [this] { forward_step(); }});
        a.push_back({"Bookmark", 'b', "B", [this] { toggle_bookmark(); }});
        a.push_back({"History", 'l', "L", [this] { open_history(); }});
        if (!full_) {
            a.push_back({"Open in a new tab", 'o', "O", [this] { open_in_tab(); }});
            a.push_back({"Save to Downloads", 'd', "D", [this] { save(); }});
            a.push_back({"Contents", 'c', "C", [this] { open_contents(); }});
        }
        a.push_back({"Find on page", 'f', "F", [this] { ask_find(); }});
        if (!full_) {
            a.push_back({pictures_on_ ? "Pictures off" : "Pictures on", 'i', "I", [this] { toggle_pictures(); }});
            a.push_back({"Page source", 'u', "U", [this] { toggle_source(); }});
        }
        a.push_back({"Reload", 'r', "R", [this] { reload(); }});
        a.push_back({"Home", 'h', "H", [this] { go(kHomeUrl); }});
        a.push_back({"Close tab", 'w', "W", [this] { close_tab(); }});
        if (!downloads_.empty()) a.push_back({"Stop saving", 'x', nullptr, [this] { stop_downloads(); }});
        Action clear{"Clear history and cookies", 'y', nullptr, [this] { clear_data(); }};
        clear.danger = true;
        clear.confirm = "Clear history, cookies and saved pages?";
        a.push_back(clear);
        a.push_back({"Page " LV_SYMBOL_DOWN, 0, "PgDn", nullptr});
        a.push_back({"Page " LV_SYMBOL_UP, 0, "PgUp", nullptr});
        a.push_back({"Scroll", 0, "J K", nullptr});
        shell_set_actions(std::move(a));
    }

    // The keys that mean the same in the page view and the full view.
    bool common_key(uint32_t key) {
        switch (key) {
            case 'g': case 'G': ask_address(); return true;
            case 's': case 'S': ask_search(); return true;
            case 'f': case 'F': ask_find(); return true;
            case 'b': case 'B': toggle_bookmark(); return true;
            case 'l': case 'L': open_history(); return true;
            case 'r': case 'R': reload(); return true;
            case 'h': case 'H': go(kHomeUrl); return true;
            case 'v': case 'V': toggle_view(); return true;
            case 't': case 'T': open_tabs(); return true;
            case 'w': case 'W': close_tab(); return true;
            case 'n': case 'N': forward_step(); return true;
            default: break;
        }
        // 1 to 9: that tab, once there is more than one
        if (key >= '1' && key <= '9' && tabs_.size() > 1) {
            if (size_t(key - '1') < tabs_.size()) switch_tab(size_t(key - '1'));
            return true;
        }
        return false;
    }

    // ---- navigation

    // The request that fetches a visit.
    Request request_for(const Visit& v) {
        Request r;
        r.url = v.url;
        split_fragment(r.url);
        r.is_post = v.is_post;
        r.post = v.post;
        r.multipart = v.multipart;
        r.parts = v.parts;
        r.referer = v.referer;
        auto it = sign_ins_.find(url_host(r.url));
        if (it != sign_ins_.end()) {
            r.user = it->second.first;
            r.password = it->second.second;
        }
        return r;
    }

    // Open a link or typed address as a new step in the history. sub: a
    // form being sent.
    void go(const std::string& url_in, const Submission* sub = nullptr) {
        std::string url = url_in == kHomeUrl ? url_in : rewrite_url(url_in);
        std::string scheme = lower(url.substr(0, url.find(':')));
        bool ours = url == kHomeUrl || scheme == "http" || scheme == "https" || scheme == "file";
        if (!ours || url.find("://") == std::string::npos) {
            if (url != kHomeUrl) {
                shell_toast(scheme == "mailto" ? "Mail links need a mail app" : "Can't open " + scheme + ": links");
                return;
            }
        }
        bool was_full = !hist().empty() && hist().back().full;
        // Reddit turns curl away (its pages want JavaScript first, its plain site a sign-in), so its pages are
        // loaded by Chromium and read into the page view from there. Without Chromium: its plain site, as far as it lets you.
        bool have_engine = false;
#ifndef __EMSCRIPTEN__
        have_engine = !Engine::find_browser().empty();
#endif
        bool reddit = reddit_url(url);
        if (reddit) url = reddit_on(url, have_engine ? "www" : "old");
        // Files the page view can't show are saved instead. (The full view asks Chromium, which may show them.)
        if (!sub && !was_full && scheme != "file" && unsupported_by_name(url)) {
            start_download(url, page_url_);
            return;
        }
        if (!hist().empty()) hist().back().top = top_;
        // Same page, other heading: no reload.
        std::string frag_url = url, frag = split_fragment(frag_url);
        if (!job_ && !sub && !full_ && frag_url == page_url_ && !frag.empty() && !lines_.empty()) {
            Visit v = hist().back();
            v.url = url;
            v.top = top_;
            hist().push_back(v);
            tabs_[tab_].forward.clear();
            jump_to(frag);
            return;
        }
        Visit v;
        v.url = url;
        if (sub) {
            v.is_post = sub->is_post;
            v.post = sub->post;
            v.multipart = sub->is_post && sub->multipart;
            if (v.multipart) v.parts = sub->parts;
        }
        if (page_url_ != kHomeUrl) v.referer = page_url_;
        // In the full view you stay there, but for the home page and local files.
        v.full = was_full && url != kHomeUrl && scheme != "file";
        // ...and a site being read through Chromium is read that way from link to link.
        bool same_site = !hist().empty() && hist().back().via_engine && url_host(hist().back().url) == url_host(url);
        v.via_engine = !v.full && !sub && have_engine && (reddit || same_site);
        hist().push_back(v);
        tabs_[tab_].forward.clear();
        redirects_ = 0;
        open(hist().back(), false);
    }

    // Show a page: from the history (back: the saved copy, where it was) or fresh.
    void open(const Visit& v_in, bool from_history) {
        Visit v = v_in;   // open() may change the history it came from
        stop();
        stop_pictures();
        install_offer_ = false;
        if (v.full) {
            open_full(v);
            return;
        }
        std::string url = v.url;
        pending_frag_ = split_fragment(url);
        restore_top_ = from_history ? v.top : 0;
        if (v.via_engine) {
            Fetched saved;
            if (!(from_history && cache_get(cache_key(request_for(v)), saved))) {
                open_via_engine(v);
                return;
            }
        }
        leave_full();
        if (url == kHomeUrl) {
            Fetched f;
            f.ok = true;
            f.url = kHomeUrl;
            f.content_type = "text/markdown";
            f.body = home_page(bookmarks_);
            loaded(f);
            return;
        }
        Request req = request_for(v);
        if (url.compare(0, 7, "file://") == 0) {   // local: quick, no thread
            loaded(load(req, false, nullptr));
            return;
        }
        loading_url_ = url;
        title_text_ = short_url(url);
        show_message("Loading " + short_url(url));
        job_ = std::make_shared<Job>();
        job_->req = req;
        auto job = job_;
        bool cache = from_history;
#ifdef __EMSCRIPTEN__
        Fetched cached;
        if (cache && cache_get(cache_key(req), cached)) {
            job->result = std::move(cached);
            job->done = true;
            return;
        }
        job->web_id = zs_web_fetch_start(web_url(url).c_str(), req.is_post ? (req.post.empty() ? "=" : req.post.c_str()) : "");
#else
        worker_ = std::thread([job, cache] {
            Fetched f = load(job->req, cache, &job->pid);
            std::lock_guard<std::mutex> l(job->m);
            job->result = std::move(f);
            job->done = true;
        });
#endif
    }

    void reload() {
        if (hist().empty()) return;
        if (full_) {
            if (engine_ && engine_->running()) engine_->reload();
            else open(hist().back(), false);
            return;
        }
        if (hist().back().is_post) {   // a form: sending it twice can buy two of something
            shell_confirm("Send the form again?", "Reloading this page sends what you filled in once more.", "Send",
                          [this] { reload_now(); });
            return;
        }
        reload_now();
    }

    void reload_now() {
        if (hist().empty()) return;
        hist().back().top = top_;
        Visit v = hist().back();
        open(v, false);
        restore_top_ = v.top;
    }

    // One step back in this tab. False: there is none (the shell leaves the app).
    bool back_step() {
        if (hist().size() <= 1) return false;
        hist().back().top = top_;
        tabs_[tab_].forward.push_back(hist().back());
        hist().pop_back();
        open(hist().back(), true);
        return true;
    }

    void forward_step() {
        if (full_ && engine_ && fmode_ == FullMode::Browse) {
            engine_->forward();   // AtEnd: this tab's own forward steps (forward_tab())
            return;
        }
        forward_tab();
    }

    void forward_tab() {
        auto& fwd = tabs_[tab_].forward;
        if (fwd.empty()) {
            shell_toast("No page to go forward to");
            return;
        }
        if (!hist().empty()) hist().back().top = top_;
        hist().push_back(fwd.back());
        fwd.pop_back();
        open(hist().back(), true);
    }

    void stop() {
#ifdef __EMSCRIPTEN__
        if (job_ && job_->web_id) zs_web_fetch_free(job_->web_id);   // its answer is ignored
#endif
        if (job_)
            if (int pid = job_->pid.load()) kill(pid, SIGTERM);
        if (worker_.joinable()) worker_.join();
        job_.reset();
        if (grab_.active) {
            grab_ = Grab{};
            if (engine_ && engine_->running() && !full_) engine_->navigate("about:blank");
        }
    }

    // Have Chromium load the page out of sight; grab_tick() reads it into the page view when it has settled.
    void open_via_engine(const Visit& v) {
        std::string url = v.url;
        split_fragment(url);
        leave_full();
        if (!ensure_engine()) return;   // why not is on the screen
        loading_url_ = url;
        title_text_ = short_url(url);
        show_message("Loading " + short_url(url) + "\n\nThis site needs JavaScript: Chromium is loading it, and it will be shown here as text.");
        grab_ = Grab{};
        grab_.active = true;
        grab_.url = url;
        // Reddit's pages come with their posts and comments already in them; its scripts, which draw the
        // site around them, take more memory than the Cardputer has. So only the page itself is loaded
        // (and the small check Reddit runs first, which is in the page), not its scripts, styles and pictures.
        bool reddit = reddit_url(url);
        engine_->block(reddit ? std::vector<std::string>{"*redditstatic.com*", "*.redd.it*", "*redditmedia.com*",
                                                         "*doubleclick*", "*googletagmanager*", "*google-analytics*",
                                                         "*alb.reddit.com*", "*recaptcha*"}
                              : std::vector<std::string>{});
        // The rest comes in parts (25 posts, 10 comments): some to start with, more each time "More" is asked for.
        grab_.more = !reddit ? 0 : url.find("/comments/") == std::string::npos ? 1 + 2 * v.more : 2 + 3 * v.more;
        engine_->navigate(url);
    }

    void grab_tick() {
        if (!engine_ || !engine_->running()) {
            grab_ = Grab{};
            show_message(LV_SYMBOL_WARNING " Chromium stopped before the page loaded. R tries again.");
            return;
        }
        engine_idle_ = 0;
        ++dots_;
        update_pos();
        if (++grab_.ticks > 400) grab_.loaded = true;   // 40 s: what is there will do
        if (!grab_.loaded || grab_.asked || grab_.taking || grab_.ticks % 10) return;
        grab_.asked = true;
        engine_->eval("String(document.documentElement.outerHTML.length)", "grab-size");
    }

    // The page's size came back: once it has stopped growing, scroll for more or take it.
    void grab_size(int size) {
        grab_.asked = false;
        bool settled = (size == grab_.size && size > 0) || ++grab_.asks > 15;
        grab_.size = size;
        if (!settled) return;
        grab_.asks = 0;
        grab_.size = -1;
        grab_.taking = true;
        // The page as it stands, and the next parts of its list of posts or comments (the page names where
        // each is). "<zs-more>" in front says there is more still: parse_reddit() makes that a link.
        engine_->eval(std::string("(async (rounds) => {"
                          "  const html = document.documentElement.outerHTML;"
                          "  const pick = (t) => {"
                          "    let m = [...t.matchAll(/<faceplate-partial[^>]*\\ssrc=\"([^\"]*more-posts[^\"]*)\"/g)], post = false;"
                          "    if (!m.length) {"   // a thread: the next comments at its top level, which the page asks for with POST
                          "      m = [...t.matchAll(/<faceplate-partial[^>]*\\ssrc=\"([^\"]*more-comments[^\"]*top-level=1[^\"]*)\"/g)];"
                          "      post = true;"
                          "    }"
                          "    return m.length ? {src: m[m.length - 1][1].replace(/&amp;/g, '&'), post} : null;"
                          "  };"
                          "  let next = pick(html), extra = '';"
                          "  for (let n = 0; n < rounds && next; n++) {"
                          "    let t = '';"
                          "    try {"
                          "      const opt = {credentials: 'same-origin', headers: {accept: 'text/vnd.reddit.partial+html, text/html;q=0.9'}};"
                          "      if (next.post) {"
                          "        opt.method = 'POST';"
                          "        opt.headers['content-type'] = 'application/x-www-form-urlencoded';"
                          "        opt.body = '';"
                          "      }"
                          "      const r = await fetch(next.src, opt);"
                          "      if (!r.ok) break;"
                          "      t = await r.text();"
                          "    } catch (e) { break; }"
                          "    extra += t;"
                          "    next = pick(t);"
                          "  }"
                          // without what the page view has no use for (two thirds of a Reddit page is icons and scripts)
                          "  const lean = (html + extra).replace(/<svg[\\s\\S]*?<\\/svg>|<script[\\s\\S]*?<\\/script>|<style[\\s\\S]*?<\\/style>/g, '');"
                          "  return ((next ? '<zs-more></zs-more>' : '') + lean).slice(0, 3500000);"
                          "})(") + std::to_string(grab_.more) + ")",
                      "grab-page", true);
    }

    void grab_done(const std::string& html) {
        Fetched f;
        f.ok = true;
        f.status = 200;
        f.url = reddit_url(grab_.url) ? reddit_plain(grab_.url) : grab_.url;
        f.content_type = "text/html; charset=utf-8";
        f.body = html;
        grab_ = Grab{};
        if (!hist().empty()) {
            cache_put(cache_key(request_for(hist().back())), f);   // Back and the tabs show it without Chromium
            Request at;
            at.url = f.url;
            cache_put(cache_key(at), f);
        }
        if (full_) leave_full();   // V in the full view: the page it was showing
        else if (engine_ && engine_->running()) engine_->navigate("about:blank");   // the page stops running
        loaded(f);
    }

    static std::string engine_error(const std::string& e) {
        return e.find("NAME_NOT_RESOLVED") != std::string::npos ? "Couldn't find that site. Check the name, and that Wi-Fi is on"
               : e.find("INTERNET_DISCONNECTED") != std::string::npos ? "No internet connection"
               : e.find("CERT_") != std::string::npos ? "The site's security certificate isn't valid, so the page wasn't loaded"
               : e.find("TIMED_OUT") != std::string::npos ? "The site took too long to answer"
               : e.find("CONNECTION_") != std::string::npos ? "Couldn't connect: the site isn't answering"
               : "The page didn't load (" + e + ")";
    }

    void loaded(const Fetched& f) {
        Visit* v = hist().empty() ? nullptr : &hist().back();
        if (f.too_big) {   // not a page: a file
            show_message(LV_SYMBOL_DOWNLOAD " This is too big to show as a page, so it is being saved to Downloads.", f.url);
            start_download(f.url, v ? v->referer : "");
            return;
        }
        if (f.wants_sign_in) {
            show_message(LV_SYMBOL_WARNING " " + f.error, f.url);
            ask_sign_in(f);
            return;
        }
        if (!f.ok) {
            show_message(LV_SYMBOL_WARNING " " + f.error, f.url.empty() ? loading_url_ : f.url);
            update_pos();
            return;
        }
        Kind k = content_kind(f.url, f.content_type, f.body);
        if (f.url.compare(0, 7, "file://") == 0 && f.content_type.empty() && k == Kind::Html &&
            f.url.find(".htm") == std::string::npos)
            k = Kind::Text;
        std::string page_url = f.url;
        split_fragment(page_url);
        std::string name = page_url.substr(page_url.find_last_of('/') + 1);
        name = name.substr(0, name.find('?'));
        bool picture = k == Kind::Unsupported &&
                       (f.content_type.compare(0, 6, "image/") == 0 || image_by_name(f.url));
        if (k == Kind::Unsupported && !picture) {   // a file that came as a page: keep it
            if (f.url.compare(0, 7, "file://") == 0) {
                show_message(LV_SYMBOL_WARNING " Can't show this kind of file. Files or Media may open it.", f.url);
                return;
            }
            std::string dir = downloads_dir();
            std::string file = free_name(dir, download_name(f.url, f.content_type));
            if (write_file(dir + "/" + file, f.body, 0644))
                show_message(LV_SYMBOL_DOWNLOAD " Saved to Downloads: " + fold(file) + " (" + size_text((long long)f.body.size()) +
                             "). The browser can't show this kind of file; Files or Media may open it.", f.url);
            else
                show_message(LV_SYMBOL_WARNING " Can't show this kind of file, and couldn't save it (is the card full?)", f.url);
            return;
        }
        clear_pictures();
        if (picture) {   // a picture on its own: a page with just it
            doc_ = Doc{};
            doc_.title = name;
            doc_.images.push_back({page_url, name, 0, 0, -1});
            Block b;
            b.kind = Block::Image;
            b.image = 0;
            b.runs.push_back({name, Style::Muted, -1, -1});
            doc_.blocks.push_back(b);
        } else {
            std::string body = to_utf8(f.body, f.content_type);
            if (v && v->source) doc_ = parse_text(body);
            else doc_ = k == Kind::Markdown ? parse_markdown(body)
                        : k == Kind::Html ? (v && v->via_engine ? parse_reddit(body) : parse_html(body))
                        : k == Kind::Feed ? parse_feed(body) : parse_text(body);
        }
        page_url_ = page_url;
        page_type_ = f.content_type;
        // Relative links resolve against the address after redirects (or the page's <base>).
        link_base_ = doc_.base.empty() ? page_url_ : resolve_url(page_url_, doc_.base);
        // Search results open at the first result, not at the search form above them.
        if (doc_.main_block == 0) doc_.main_block = search_results_start(doc_, page_url_);
        if (v && f.url != kHomeUrl && !f.from_cache) {
            std::string frag = split_fragment(v->url);
            v->url = page_url_ + (frag.empty() ? "" : "#" + frag);
        }
        // A page that only says "go there" (<meta http-equiv="refresh">): go there.
        if (v && !v->source && !doc_.refresh.empty() && doc_.refresh_delay <= 10 && redirects_ < 5) {
            std::string to = resolve_url(link_base_, doc_.refresh);
            if (to != page_url_) {
                ++redirects_;
                Visit next;
                next.url = rewrite_url(to);
                next.referer = page_url_;
                *v = next;
                open(*v, false);
                return;
            }
        }
        title_text_ = f.url == kHomeUrl ? std::string(LV_SYMBOL_HOME " Home")
                      : !doc_.title.empty() ? doc_.title : !name.empty() ? name : short_url(page_url_);
        if (v && v->source) title_text_ = "Source: " + title_text_;
        tabs_[tab_].title = title_text_;
        focus_ = -1;
        lines_ = layout(doc_, kScreenW - 2 * kPad, metrics_);
        index_links();
        top_ = std::min(restore_top_, lines_.empty() ? 0 : lines_.size() - 1);
        // A fresh page starts at its own content, past the site's menus (Home goes up to them).
        if (restore_top_ == 0 && doc_.main_block > 0 && !f.from_cache)
            for (size_t i = 0; i < lines_.size(); ++i)
                if (lines_[i].block >= doc_.main_block) {
                    top_ = std::min(i, max_top());
                    break;
                }
        if (!pending_frag_.empty()) jump_to(pending_frag_, false);
        render();
        if (f.from_cache && !f.error.empty()) shell_toast("Offline: showing a saved copy");
        else if (f.status >= 400) shell_toast(f.error);
        if (f.url != kHomeUrl) remember_visit();
        // Nothing to read, and scripts: the page is drawn by JavaScript. The full view shows those.
        if (v && doc_.needs_js && !v->keep_page_view && !v->via_engine && !v->source && !v->is_post &&
            page_url_.compare(0, 4, "http") == 0) {
#ifndef __EMSCRIPTEN__
            if (!Engine::find_browser().empty()) {
                shell_toast("This page needs JavaScript: opening the full view");
                v->full = true;
                open(*v, false);
                return;
            }
#endif
            shell_toast("This page needs JavaScript: V is the full view");
        }
        start_pictures();
    }

    // The site asks who you are (HTTP authentication): user name, then password.
    void ask_sign_in(const Fetched& f) {
        std::string host = url_host(f.url);
        bool wrong = sign_ins_.erase(host) > 0;
        if (wrong) shell_toast("Wrong user name or password");
        std::string what = f.realm.empty() ? host : fold(f.realm) + " (" + host + ")";
        ask("User name for " + what, "", [this, host](const std::string& user) {
            if (user.empty()) return;
            ask("Password for " + user, "", [this, host, user](const std::string& password) {
                sign_ins_[host] = {user, password};   // for this session; never written to the card
                reload_now();
            }, "", true);
        });
    }

    void index_links() {
        link_line_.assign(doc_.links.size(), -1);
        for (size_t i = 0; i < lines_.size(); ++i) {
            if (lines_[i].link >= 0 && link_line_[size_t(lines_[i].link)] < 0) link_line_[size_t(lines_[i].link)] = int(i);
            for (auto& p : lines_[i].pieces)
                if (p.link >= 0 && link_line_[size_t(p.link)] < 0) link_line_[size_t(p.link)] = int(i);
        }
    }

    // Lay the page out again (a picture arrived, a form control changed),
    // keeping the same text at the top of the screen.
    void relayout() {
        if (full_) return;
        size_t block = 0, into = 0;
        if (top_ < lines_.size()) {
            block = lines_[top_].block;
            size_t first = top_;
            while (first > 0 && lines_[first - 1].block == block) --first;
            into = top_ - first;
        }
        bool at_top = top_ == 0;
        lines_ = layout(doc_, kScreenW - 2 * kPad, metrics_);
        index_links();
        if (at_top) {
            top_ = 0;
        } else {
            size_t i = 0;
            while (i < lines_.size() && lines_[i].block < block) ++i;
            size_t n = 0;
            while (n < into && i + n + 1 < lines_.size() && lines_[i + n + 1].block == block) ++n;
            top_ = std::min(i + n, lines_.empty() ? 0 : lines_.size() - 1);
        }
        settle_focus();
        render();
    }

    void jump_to(const std::string& frag, bool redraw = true) {
        auto it = doc_.anchors.find(frag);
        if (it == doc_.anchors.end()) it = doc_.anchors.find(url_path_decode(frag));
        if (it != doc_.anchors.end()) {
            for (size_t i = 0; i < lines_.size(); ++i)
                if (lines_[i].block >= it->second) {
                    top_ = i;
                    break;
                }
        } else if (redraw) {
            shell_toast("No \"" + frag + "\" on this page");
        }
        focus_ = -1;
        if (redraw) render();
    }

    // What relative links on this page are relative to.
    std::string link_base() const { return page_url_ == kHomeUrl ? std::string("https://") : link_base_; }

    // The focused link's address, or "" (nothing focused, or a form control).
    std::string focused_link() const {
        if (focus_ < 0 || size_t(focus_) >= doc_.links.size()) return "";
        const std::string& href = doc_.links[size_t(focus_)];
        if (href_field(href) >= 0 || href == "zs-more:") return "";
        return resolve_url(link_base(), href);
    }

    void follow() {
        if (focus_ < 0 || size_t(focus_) >= doc_.links.size()) {
            shell_toast("No link chosen: Left and Right pick one");
            return;
        }
        std::string href = doc_.links[size_t(focus_)];
        int field = href_field(href);
        if (field >= 0 && size_t(field) < doc_.fields.size()) {
            use_field(field);
            return;
        }
        if (href == "zs-more:") {   // "More posts": the same page, read further down
            if (hist().empty()) return;
            hist().back().top = top_;
            ++hist().back().more;
            Visit v = hist().back();
            open(v, false);
            restore_top_ = v.top;
            return;
        }
        go(resolve_url(link_base(), href));
    }

    void open_in_tab() {
        std::string url = focused_link();
        if (url.empty()) {
            shell_toast("Choose a link first (Left and Right)");
            return;
        }
        new_tab(url);
    }

    void toggle_source() {
        if (hist().empty() || hist().back().url == kHomeUrl || lines_.empty()) return;
        hist().back().top = 0;
        hist().back().source = !hist().back().source;
        open(hist().back(), true);
    }

    // ---- forms

    void use_field(int fi) {
        Field& f = doc_.fields[size_t(fi)];
        switch (f.type) {
            case Field::Text:
            case Field::TextArea:
            case Field::Password: {
                std::string title = !f.label.empty() ? f.label : !f.name.empty() ? f.name : "Text";
                if (title.size() > 40) title = title.substr(0, 40);
                ask(fold(title), f.value, [this, fi](const std::string& v) {
                    Field& f = doc_.fields[size_t(fi)];
                    f.value = v;
                    update_field(doc_, fi);
                    // A search box (the form's only one): Enter sends it. Otherwise on to the next box.
                    if (f.type != Field::TextArea && f.form >= 0 && text_fields(doc_, f.form) == 1) {
                        submit(f.form, -1);
                        return;
                    }
                    relayout();
                    next_link(1);
                }, "", f.type == Field::Password, f.type == Field::TextArea);
                break;
            }
            case Field::Checkbox:
            case Field::Radio:
                toggle_field(doc_, fi);
                relayout();
                break;
            case Field::Select: {
                std::vector<std::string> rows;
                for (auto& o : f.options) rows.push_back(fold(o.first));
                open_picker(rows, f.selected, "No choices", [this, fi](int i) {
                    doc_.fields[size_t(fi)].selected = i;
                    update_field(doc_, fi);
                    relayout();
                });
                break;
            }
            case Field::File:
                pick_file(home_dir(), [this, fi](const std::string& path) {
                    doc_.fields[size_t(fi)].value = path;
                    update_field(doc_, fi);
                    relayout();
                });
                break;
            case Field::Submit:
                if (f.form < 0) shell_toast("This button needs JavaScript: V is the full view");
                else submit(f.form, fi);
                break;
            case Field::Hidden: break;
        }
    }

    void submit(int form, int button) {
        Submission s = submit_form(doc_, form, button, link_base());
        if (s.url.empty()) return;
        go(s.url, &s);
    }

    // Choose a file on the card (for a form that uploads one): a folder at a time.
    void pick_file(const std::string& dir, std::function<void(const std::string&)> done) {
        struct E {
            std::string name;
            bool dir;
        };
        auto es = std::make_shared<std::vector<E>>();
        if (dir != "/") es->push_back({"..", true});
        size_t fixed = es->size();
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d)) {
                std::string n = e->d_name;
                if (n.empty() || n[0] == '.') continue;
                struct stat st{};
                if (stat((dir + "/" + n).c_str(), &st) != 0) continue;
                if (S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)) es->push_back({n, S_ISDIR(st.st_mode)});
            }
            closedir(d);
        }
        std::sort(es->begin() + long(fixed), es->end(),
                  [](const E& a, const E& b) { return a.dir != b.dir ? a.dir : a.name < b.name; });
        std::vector<std::string> rows;
        for (auto& e : *es) rows.push_back(e.name == ".." ? ".. (up)" : fold(e.name) + (e.dir ? "/" : ""));
        open_picker(rows, 0, "Empty folder", [this, dir, es, done](int i) {
            const E& e = (*es)[size_t(i)];
            std::string path = dir == "/" ? "/" + e.name : dir + "/" + e.name;
            if (e.name == "..") {
                path = dir.substr(0, dir.rfind('/'));
                if (path.empty()) path = "/";
            }
            if (e.dir) pick_file(path, done);
            else done(path);
        }, "File to send, from " + fold(dir));
    }

    // ---- pictures

    void clear_pictures() {
        stop_pictures();
        if (view_) lv_obj_clean(view_);   // no image widget may point at a descriptor about to go
        full_img_ = nullptr;
        cursor_ = nullptr;
        for (auto& s : shown_) lv_image_cache_drop(&s.second->dsc);
        shown_.clear();
    }

    void start_pictures() {
        if (!pictures_on_ || doc_.images.empty() || full_) return;
        auto job = std::make_shared<PictureJob>();
        job->max_w = kScreenW - 2 * kPad;
        job->max_h = view_h() - 8;
        job->page = page_url_;
        for (size_t i = 0; i < doc_.images.size() && job->wants.size() < kMaxPictures; ++i) {
            if (shown_.count(int(i))) continue;
            const Image& im = doc_.images[i];
            std::string url = im.src.compare(0, 5, "data:") == 0 ? im.src : resolve_url(link_base(), im.src);
            if (url.compare(0, 5, "data:") != 0 && url.find("://") == std::string::npos) continue;
            job->wants.push_back({int(i), url, im.w, im.h});
        }
        if (job->wants.empty()) return;
        pictures_ = job;
#ifndef __EMSCRIPTEN__
        picture_worker_ = std::thread([job] { job->run(); });   // the simulator steps it in take_pictures()
#endif
    }

    void stop_pictures() {
        if (!pictures_) return;
        pictures_->cancel = true;
        if (int pid = pictures_->pid.load()) kill(pid, SIGTERM);
        if (picture_worker_.joinable()) picture_worker_.join();
        pictures_.reset();
    }

    // Pictures that arrived since the last tick go into the page.
    void take_pictures() {
        if (!pictures_) return;
#ifdef __EMSCRIPTEN__
        pictures_->step();
#endif
        std::vector<std::pair<int, std::shared_ptr<Picture>>> got;
        bool done;
        {
            std::lock_guard<std::mutex> l(pictures_->m);
            got.swap(pictures_->ready);
            done = pictures_->done;
        }
        for (auto& g : got) {
            auto s = std::make_unique<Shown>();
            s->pic = g.second;
            describe(s->dsc, *s->pic);
            shown_[g.first] = std::move(s);
        }
        if (done) {
            if (picture_worker_.joinable()) picture_worker_.join();
            pictures_.reset();
        }
        if (!got.empty() && !lines_.empty()) relayout();
    }

    void toggle_pictures() {
        pictures_on_ = !pictures_on_;
        write_file_atomic(data_dir() + "/settings", pictures_on_ ? "pictures=on\n" : "pictures=off\n", 0600);
        shell_toast(pictures_on_ ? "Pictures on" : "Pictures off");
        set_actions();
        if (pictures_on_) {
            start_pictures();
        } else {
            clear_pictures();
            if (!lines_.empty()) relayout();
        }
    }

    // ---- downloads

    void start_download(const std::string& url, const std::string& referer) {
#ifdef __EMSCRIPTEN__
        (void)url;
        (void)referer;
        shell_toast("The simulator can't save files. The Cardputer saves them to Downloads");
#else
        if (downloads_.size() >= kMaxDownloads) {
            shell_toast("Three files are being saved already: wait for one to finish");
            return;
        }
        auto d = std::make_unique<Download>();
        std::string dir = downloads_dir();
        d->name = free_name(dir, download_name(url, ""));
        d->path = dir + "/" + d->name;
        Request r;
        r.url = url;
        split_fragment(r.url);
        r.referer = referer;
        r.save_to = d->path;
        auto it = sign_ins_.find(url_host(r.url));
        if (it != sign_ins_.end()) {
            r.user = it->second.first;
            r.password = it->second.second;
        }
        Download* raw = d.get();
        d->worker = std::thread([raw, r] {
            Fetched f = fetch_http(r, &raw->pid);
            std::lock_guard<std::mutex> l(raw->m);
            raw->result = std::move(f);
            raw->done = true;
        });
        shell_toast("Saving " + fold(d->name) + " to Downloads");
        downloads_.push_back(std::move(d));
        set_actions();
        update_pos();
#endif
    }

    // Downloads that finished since the last tick; the first one's progress.
    void take_downloads() {
        if (downloads_.empty()) return;
        bool changed = false;
        for (size_t i = 0; i < downloads_.size();) {
            Download& d = *downloads_[i];
            bool done;
            {
                std::lock_guard<std::mutex> l(d.m);
                done = d.done;
            }
            if (!done) {
                ++i;
                continue;
            }
            if (d.worker.joinable()) d.worker.join();
            if (d.result.ok && d.result.status < 300) shell_toast("Saved to Downloads: " + fold(d.name));
            else if (d.result.stopped) shell_toast("Stopped saving " + fold(d.name));
            else shell_toast("Couldn't save " + fold(d.name) + ": " + d.result.error);
            downloads_.erase(downloads_.begin() + long(i));
            changed = true;
        }
        if (changed) set_actions();
        update_pos();
    }

    void stop_downloads() {
        for (auto& d : downloads_)
            if (int pid = d->pid.load()) kill(pid, SIGTERM);
    }

    // "45%" or "1.2 MB" for the download that started first.
    std::string download_progress() const {
        if (downloads_.empty()) return "";
        const Download& d = *downloads_.front();
        struct stat st{};
        long long have = stat((d.path + ".part").c_str(), &st) == 0 ? (long long)st.st_size : 0;
        long long total = 0;
        std::ifstream hdr(d.path + ".hdr");
        std::string line;
        while (std::getline(hdr, line)) {   // the last one: after the redirects
            if (line.size() > 15 && lower(line.substr(0, 15)) == "content-length:") total = std::atoll(line.c_str() + 15);
        }
        if (total > 0 && have <= total) return fmt("%d%%", int(have * 100 / total));
        return size_text(have);
    }

    // D: save the focused link's file, or else the page itself.
    void save() {
        std::string url = focused_link();
        if (!url.empty()) {
            if (url.compare(0, 4, "http") != 0) shell_toast("That link isn't a file on the web");
            else start_download(rewrite_url(url), page_url_);
            return;
        }
        if (hist().empty() || page_url_ == kHomeUrl || page_url_.compare(0, 4, "http") != 0 || lines_.empty()) {
            shell_toast("Open a web page to save it");
            return;
        }
        Fetched f;
        if (!cache_get(cache_key(request_for(hist().back())), f)) {
            start_download(page_url_, hist().back().referer);
            return;
        }
        std::string dir = downloads_dir();
        std::string file = free_name(dir, download_name(page_url_, f.content_type.empty() ? page_type_ : f.content_type));
        if (write_file(dir + "/" + file, f.body, 0644)) shell_toast("Saved to Downloads: " + fold(file));
        else shell_toast("Couldn't save the page (is the card full?)");
    }

    // ---- bookmarks, history, tabs

    void toggle_bookmark() {
        if (hist().empty() || hist().back().url == kHomeUrl || (lines_.empty() && !full_)) {
            shell_toast("Open a page to bookmark it");
            return;
        }
        std::string url = hist().back().url;
        auto it = std::find_if(bookmarks_.begin(), bookmarks_.end(), [&](auto& b) { return b.first == url; });
        if (it != bookmarks_.end()) {
            bookmarks_.erase(it);
            shell_toast("Bookmark removed");
        } else {
            bookmarks_.push_back({url, title_text_});
            shell_toast("Bookmarked: on the home page (H)");
        }
        write_list(data_dir() + "/bookmarks", bookmarks_);
    }

    void remember_visit() {
        if (hist().empty() || hist().back().is_post || hist().back().source) return;
        std::string url = hist().back().url;
        split_fragment(url);
        if (url.compare(0, 6, "about:") == 0 || url.empty()) return;
        visited_.erase(std::remove_if(visited_.begin(), visited_.end(), [&](auto& v) { return v.first == url; }),
                       visited_.end());
        visited_.push_back({url, title_text_});
        if (visited_.size() > kMaxHistory) visited_.erase(visited_.begin(), visited_.end() - kMaxHistory);
        write_list(data_dir() + "/history", visited_);
    }

    void open_history() {
        if (visited_.empty()) {
            shell_toast("No pages visited yet");
            return;
        }
        std::vector<std::string> rows;
        Bookmarks list(visited_.rbegin(), visited_.rend());   // newest first
        for (auto& v : list) rows.push_back(v.second.empty() ? short_url(v.first) : v.second);
        open_picker(rows, 0, "No pages", [this, list](int i) { go(list[size_t(i)].first); });
    }

    void new_tab(const std::string& url) {
        if (tabs_.size() >= kMaxTabs) {
            shell_toast("Nine tabs are open: close one first (W)");
            return;
        }
        if (!hist().empty()) hist().back().top = top_;
        std::string from = page_url_;
        tabs_.emplace_back();
        tab_ = tabs_.size() - 1;
        page_url_ = from == kHomeUrl ? "" : from;   // what the new page is told it came from
        go(url);
    }

    void switch_tab(size_t i) {
        if (i >= tabs_.size() || i == tab_) return;
        if (!hist().empty()) hist().back().top = top_;
        tab_ = i;
        if (hist().empty()) go(kHomeUrl);
        else open(hist().back(), true);
    }

    void close_tab() {
        if (tabs_.size() == 1) {   // the last one: an empty tab in its place
            tabs_[0] = Tab{};
            page_url_.clear();
            go(kHomeUrl);
            return;
        }
        tabs_.erase(tabs_.begin() + long(tab_));
        if (tab_ >= tabs_.size()) tab_ = tabs_.size() - 1;
        if (hist().empty()) go(kHomeUrl);
        else open(hist().back(), true);
    }

    void open_tabs() {
        std::vector<std::string> rows;
        for (size_t i = 0; i < tabs_.size(); ++i) {
            const Tab& t = tabs_[i];
            std::string name = !t.title.empty() ? t.title : t.back.empty() ? std::string("New tab") : short_url(t.back.back().url);
            rows.push_back(name);
        }
        rows.push_back(LV_SYMBOL_PLUS " New tab");
        open_picker(rows, int(tab_), "No tabs", [this](int i) {
            if (size_t(i) >= tabs_.size()) new_tab(kHomeUrl);
            else switch_tab(size_t(i));
        });
    }

    void clear_data() {
        engine_.reset();   // Chromium is using its folder
        bool was_full = full_;
        visited_.clear();
        write_list(data_dir() + "/history", visited_);
        unlink((data_dir() + "/cookies.txt").c_str());
        sign_ins_.clear();
        remove_tree(cache_dir());
        remove_tree(engine_dir());
        shell_toast("History, cookies and saved pages cleared");
        if (was_full && !hist().empty()) open(hist().back(), false);
    }

    // ---- the full view

    // Chromium, started if it isn't running. False (and why, on the screen) if this device has none.
    bool ensure_engine() {
        engine_idle_ = 0;
        if (engine_ && engine_->running()) return true;
        engine_.reset();
        std::string bin = Engine::find_browser();
        if (!bin.empty()) {
            EngineOptions o;
            o.binary = bin;
            o.profile_dir = engine_dir();
            o.download_dir = downloads_dir();
            o.language = net_setup().language;
            o.width = kScreenW;
            o.height = view_h();
            engine_ = std::make_unique<Engine>();
            if (engine_->start(o)) return true;
            engine_.reset();
        }
        leave_full();
#ifdef __EMSCRIPTEN__
        show_message("The full view shows pages that need JavaScript, with Chromium. The simulator doesn't have it; "
                     "the Cardputer does once Chromium is installed.");
#else
        show_message(bin.empty() ? "The full view shows pages that need JavaScript. It uses Chromium, which isn't on this "
                                   "Cardputer yet (about 220 MB).\n\nEnter installs it in the Terminal (it asks for your "
                                   "password). The Dock app brings Chromium too."
                                 : LV_SYMBOL_WARNING " Chromium didn't start, so there is no full view just now.");
        install_offer_ = bin.empty();
        if (install_offer_) shell_set_actions({{"Install Chromium", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
#endif
        return false;
    }

    void install_engine() {
        install_offer_ = false;
        // The small Chromium without windows if the system has it, else the whole browser.
        if (!shell_open_terminal("sudo apt-get install -y chromium-headless-shell || sudo apt-get install -y chromium"))
            shell_toast("Install it with: sudo apt install chromium-headless-shell");
    }

    void open_full(const Visit& v) {
        if (!ensure_engine()) {   // no Chromium: this visit is a page-view one after all
            if (!hist().empty()) {
                hist().back().full = false;
                hist().back().keep_page_view = true;
            }
            return;
        }
        clear_pictures();
        lines_.clear();
        doc_ = Doc{};
        link_line_.clear();
        focus_ = -1;
        top_ = 0;
        full_ = true;
        fmode_ = FullMode::Browse;
        full_loading_ = true;
        frame_.reset();
        lv_image_cache_drop(&full_dsc_);
        full_img_ = lv_image_create(view_);
        lv_obj_set_pos(full_img_, 0, 0);
        std::string url = v.url;
        page_url_ = url;
        split_fragment(page_url_);
        link_base_ = page_url_;
        title_text_ = short_url(url);
        tabs_[tab_].title = title_text_;
        lv_obj_t* note = label(view_, ("Loading " + short_url(url)).c_str(), &zs_font_12, kMuted);
        lv_obj_set_pos(note, kPad, 8);
        lv_obj_set_width(note, kScreenW - 2 * kPad);
        lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
        full_note_ = note;
        engine_->block({});   // the whole page, as it is
        engine_->navigate(url);
        set_actions();
        show_title();
        update_pos();
    }

    // Out of the full view (the page view is about to draw). Chromium stays for a while, showing nothing.
    void leave_full() {
        if (!full_) return;
        full_ = false;
        fmode_ = FullMode::Browse;
        full_loading_ = false;
        lv_obj_clean(view_);
        full_img_ = nullptr;
        cursor_ = nullptr;
        full_note_ = nullptr;
        lv_image_cache_drop(&full_dsc_);
        frame_.reset();
        engine_idle_ = 0;
        if (engine_ && engine_->running()) engine_->navigate("about:blank");   // the page stops running
        set_actions();
    }

    void toggle_view() {
        if (hist().empty()) return;
        Visit& v = hist().back();
        if (v.url == kHomeUrl) {
            shell_toast("The home page has no full view: open a web page first");
            return;
        }
        if (full_ && engine_ && engine_->running() && !grab_.active) {
            // Back to the page view: of the page as Chromium has it, which is more than curl would be sent.
            v.full = false;
            v.keep_page_view = true;
            v.via_engine = true;
            v.source = false;
            v.top = 0;
            restore_top_ = 0;
            pending_frag_.clear();
            grab_ = Grab{};
            grab_.active = grab_.loaded = true;
            grab_.url = page_url_;
            shell_toast("Reading the page...");
            return;
        }
        if (!full_) v.top = top_;
        v.full = !full_;
        v.keep_page_view = !v.full;
        v.source = false;
        Visit copy = v;
        open(copy, !copy.full);   // back to the page view: the saved copy will do
    }

    void set_full_mode(FullMode m) {
        if (!full_) return;
        fmode_ = m;
        if (cursor_) {
            lv_obj_delete(cursor_);
            cursor_ = nullptr;
        }
        if (m == FullMode::Point) {
            px_ = std::clamp(px_, 0, kScreenW - 1);
            py_ = std::clamp(py_, 0, view_h() - 1);
            // a cross-hair: two bars, light with a dark edge so it shows on any page
            cursor_ = lv_obj_create(view_);
            style_plain(cursor_);
            lv_obj_remove_flag(cursor_, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_size(cursor_, 11, 11);
            for (int bar = 0; bar < 2; ++bar) {
                lv_obj_t* b = lv_obj_create(cursor_);
                style_plain(b);
                lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_set_size(b, bar ? 3 : 11, bar ? 11 : 3);
                lv_obj_set_pos(b, bar ? 4 : 0, bar ? 0 : 4);
                lv_obj_set_style_bg_color(b, c(kAccent), 0);
                lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(b, 1, 0);
                lv_obj_set_style_border_color(b, c(0x000000), 0);
                lv_obj_set_style_border_opa(b, LV_OPA_COVER, 0);
                lv_obj_set_style_radius(b, 0, 0);
            }
            place_cursor();
            if (engine_) engine_->move(px_, py_);
        }
        set_actions();
        update_pos();
    }

    void place_cursor() {
        if (cursor_) lv_obj_set_pos(cursor_, px_ - 5, py_ - 5);
    }

    void zoom() {
        if (!engine_) return;
        int w = engine_->page_width();
        w = w < kScreenW * 3 / 2 ? kScreenW * 3 / 2 : w < kScreenW * 2 ? kScreenW * 2 : w < kScreenW * 3 ? kScreenW * 3 : kScreenW;
        engine_->set_page_width(w);
        shell_toast(w == kScreenW ? "Page at its real size" : fmt("Zoomed out: the page is %d wide", w));
    }

    void full_scroll(int dy) {
        if (engine_) engine_->wheel(fmode_ == FullMode::Point ? px_ : kScreenW / 2, fmode_ == FullMode::Point ? py_ : view_h() / 2, 0, dy);
    }

    // A typed character as UTF-8.
    static std::string utf8(uint32_t cp) {
        std::string out;
        if (cp < 0x80) {
            out += char(cp);
        } else if (cp < 0x800) {
            out += char(0xC0 | (cp >> 6));
            out += char(0x80 | (cp & 0x3F));
        } else {
            out += char(0xE0 | (cp >> 12));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        }
        return out;
    }

    bool full_key(uint32_t key) {
        if (!engine_) return false;
        engine_idle_ = 0;
        if (is_shell_key(key) && key != kKeyPageDown && key != kKeyPageUp) return false;   // volume, brightness...
        if (is_ctrl_key(key) || key == kKeyNext) return false;                              // the menu and its letters
        if (fmode_ == FullMode::Type) {   // every key goes to the page; Esc (on_back) ends it
            switch (key) {
                case LV_KEY_ENTER: case '\r': engine_->key("Enter"); return true;
                case LV_KEY_BACKSPACE: engine_->key("Backspace"); return true;
                case LV_KEY_DEL: engine_->key("Delete"); return true;
                case LV_KEY_LEFT: engine_->key("ArrowLeft"); return true;
                case LV_KEY_RIGHT: engine_->key("ArrowRight"); return true;
                case LV_KEY_UP: engine_->key("ArrowUp"); return true;
                case LV_KEY_DOWN: engine_->key("ArrowDown"); return true;
                case LV_KEY_HOME: engine_->key("Home"); return true;
                case LV_KEY_END: engine_->key("End"); return true;
                case kKeyPageDown: full_scroll(view_h() - 20); return true;
                case kKeyPageUp: full_scroll(-(view_h() - 20)); return true;
                default: break;
            }
            if (key >= 0x20 && key != 0x7F && key < 0xE000) {
                engine_->type(utf8(key));
                return true;
            }
            return false;
        }
        switch (key) {
            case 'j': full_scroll(40); return true;
            case 'k': full_scroll(-40); return true;
            case kKeyPageDown: full_scroll(view_h() - 20); return true;
            case kKeyPageUp: full_scroll(-(view_h() - 20)); return true;
            case LV_KEY_HOME: engine_->eval("window.scrollTo(0, 0), ''", ""); return true;
            case LV_KEY_END: engine_->eval("window.scrollTo(0, document.documentElement.scrollHeight), ''", ""); return true;
            case LV_KEY_BACKSPACE: return on_back();
            default: break;
        }
        if (fmode_ == FullMode::Point) {
            int dx = key == LV_KEY_LEFT ? -1 : key == LV_KEY_RIGHT ? 1 : 0;
            int dy = key == LV_KEY_UP ? -1 : key == LV_KEY_DOWN ? 1 : 0;
            if (dx || dy) {
                // a held key gathers speed
                uint32_t now = lv_tick_get();
                step_ = key == last_move_ && now - last_move_at_ < 250 ? std::min(step_ + 2, 24) : 4;
                last_move_ = key;
                last_move_at_ = now;
                int nx = px_ + dx * step_, ny = py_ + dy * step_;
                if (ny < 0 || ny >= view_h()) engine_->wheel(px_, py_, 0, dy * 40);   // past the edge: the page moves
                if (nx < 0 || nx >= kScreenW) engine_->wheel(px_, py_, dx * 40, 0);
                px_ = std::clamp(nx, 0, kScreenW - 1);
                py_ = std::clamp(ny, 0, view_h() - 1);
                place_cursor();
                engine_->move(px_, py_);
                return true;
            }
            if (key == LV_KEY_ENTER || key == '\r') {
                engine_->click(px_, py_);
                engine_->eval(kActiveJs, "clicked");   // a text box or a list under the pointer?
                return true;
            }
            if (key == 'm' || key == 'M') {
                set_full_mode(FullMode::Browse);
                return true;
            }
            return common_key(key);
        }
        switch (key) {
            case LV_KEY_DOWN: full_scroll(40); return true;
            case LV_KEY_UP: full_scroll(-40); return true;
            case LV_KEY_RIGHT: engine_->key("Tab"); return true;
            case LV_KEY_LEFT: engine_->key("Tab", true); return true;
            case LV_KEY_ENTER: case '\r': engine_->eval(kActiveJs, "enter"); return true;
            case 'm': case 'M': set_full_mode(FullMode::Point); return true;
            case 'z': case 'Z': zoom(); return true;
            case 'c': case 'C': case 'i': case 'I': case 'u': case 'U': case 'o': case 'O': case 'd': case 'D':
                shell_toast("That's for the page view (V)");
                return true;
            default: return common_key(key);
        }
    }

    // What Enter (or a click) landed on in the page.
    void full_active(const std::string& tag, const std::string& json) {
        Json j;
        if (!Json::parse(json, j)) return;
        std::string kind = j["kind"].str();
        if (kind == "text") {
            set_full_mode(FullMode::Type);
            shell_toast("Typing in the page: Esc when done");
        } else if (kind == "select") {
            auto index = std::make_shared<std::vector<int>>();   // row -> the option's number
            std::vector<std::string> rows;
            int focus = 0;
            for (size_t i = 0; i < j["options"].a.size(); ++i) {
                const Json& o = j["options"].a[i];
                if (o.type != Json::Str) continue;   // an option that can't be chosen
                if (int(i) == j["selected"].integer()) focus = int(rows.size());
                rows.push_back(fold(o.s));
                index->push_back(int(i));
            }
            open_picker(rows, focus, "No choices", [this, index](int i) {
                if (!engine_) return;
                engine_->eval(fmt("(() => { const e = document.activeElement; if (!e || e.tagName !== 'SELECT') return '';"
                                  " e.selectedIndex = %d; e.dispatchEvent(new Event('input', {bubbles: true}));"
                                  " e.dispatchEvent(new Event('change', {bubbles: true})); return ''; })()",
                                  (*index)[size_t(i)]), "");
            });
        } else if (tag == "enter") {
            if (kind == "none") shell_toast("Left and Right pick a link or a box. M is a pointer");
            else if (kind == "check") engine_->type(" ");   // Space ticks a box
            else engine_->key("Enter");
        }
    }

    void full_event(const EngineEvent& ev) {
        switch (ev.type) {
            case EngineEvent::Navigated: {
                if (grab_.active && ev.a.compare(0, 4, "http") == 0) grab_.url = ev.a.substr(0, ev.a.find('#'));
                // only real pages: not the empty one Chromium starts with, nor its own error page
                if (!full_ || (ev.a.compare(0, 4, "http") != 0 && ev.a.compare(0, 7, "file://") != 0)) break;
                page_url_ = ev.a;
                split_fragment(page_url_);
                link_base_ = page_url_;
                if (!hist().empty()) hist().back().url = ev.a;
                title_text_ = short_url(ev.a);
                tabs_[tab_].title = title_text_;
                show_title();
                break;
            }
            case EngineEvent::Title:
                if (!full_ || ev.a.empty()) break;
                title_text_ = fold(ev.a);
                tabs_[tab_].title = title_text_;
                show_title();
                remember_visit();
                break;
            case EngineEvent::Loading:
                if (!full_) break;
                full_loading_ = true;
                if (fmode_ == FullMode::Type) set_full_mode(FullMode::Browse);   // what was typed has been sent
                update_pos();
                break;
            case EngineEvent::Loaded:
                if (grab_.active) grab_.loaded = true;
                full_loading_ = false;
                update_pos();
                break;
            case EngineEvent::Failed:
                if (grab_.active && !grab_.taking) {
                    grab_ = Grab{};
                    show_message(std::string(LV_SYMBOL_WARNING " ") + engine_error(ev.a), hist().empty() ? "" : hist().back().url);
                    break;
                }
                if (!full_) break;
                // In words, in place of Chromium's own error page. The visit stays a full-view one: R tries again.
                show_message(std::string(LV_SYMBOL_WARNING " ") + engine_error(ev.a), hist().empty() ? "" : hist().back().url);
                break;
            case EngineEvent::Dialog: {
                if (!full_ || !engine_) {
                    if (engine_) engine_->dialog(false);
                    break;
                }
                std::string text = fold(ev.a.size() > 300 ? ev.a.substr(0, 300) : ev.a);
                if (ev.b == "prompt") {
                    ask(text.empty() ? "The page asks" : text, ev.c, [this](const std::string& v) {
                        if (engine_) engine_->dialog(true, v);
                    }, "", false, false, [this] {
                        if (engine_) engine_->dialog(false);
                    });
                } else if (ev.b == "confirm") {
                    open_picker({"OK", "Cancel"}, 0, "", [this](int i) {
                        if (engine_) engine_->dialog(i == 0);
                    }, text, [this] {
                        if (engine_) engine_->dialog(false);
                    });
                } else if (ev.b == "alert") {
                    open_picker({"OK"}, 0, "", [this](int) {
                        if (engine_) engine_->dialog(true);
                    }, text, [this] {
                        if (engine_) engine_->dialog(true);
                    });
                } else {   // "leave this page?": yes
                    engine_->dialog(true);
                }
                break;
            }
            case EngineEvent::Eval:
                if (ev.a == "grab-size" && grab_.active && grab_.asked) grab_size(std::atoi(ev.b.c_str()));
                else if (ev.a == "grab-page" && grab_.active && grab_.taking) grab_done(ev.b);
                else if (full_ && (ev.a == "enter" || ev.a == "clicked")) full_active(ev.a, ev.b);
                else if (full_ && ev.a == "find" && ev.b != "true") shell_toast("\"" + find_ + "\" isn't on this page");
                break;
            case EngineEvent::DownloadStarted: shell_toast("Saving " + fold(ev.a) + " to Downloads"); break;
            case EngineEvent::DownloadDone: shell_toast("Saved to Downloads: " + fold(ev.a)); break;
            case EngineEvent::DownloadFailed: shell_toast("Couldn't save " + fold(ev.a)); break;
            case EngineEvent::FileChooser: {
                if (!full_) break;
                int control = ev.n;
                pick_file(home_dir(), [this, control](const std::string& path) {
                    if (engine_) engine_->set_file(control, path);
                });
                break;
            }
            case EngineEvent::AtStart:
                // nothing before this in Chromium: the page before the full view, or out of the app
                if (full_ && !back_step()) shell_go_home();
                break;
            case EngineEvent::AtEnd:
                if (full_) forward_tab();
                break;
            case EngineEvent::Crashed:
            case EngineEvent::Exited: {
                bool was_full = full_, was_grab = grab_.active;
                grab_ = Grab{};
                leave_full();
                engine_.reset();
                if (was_grab && !was_full) {
                    show_message(LV_SYMBOL_WARNING " Chromium stopped: this page needs more memory than the Cardputer "
                                 "has free. R tries again.");
                } else if (was_full) {
                    lines_.clear();
                    show_message(LV_SYMBOL_WARNING " The full view stopped: this page needs more memory than the Cardputer "
                                 "has free. R tries again, V is the page view.");
                    full_stopped_ = true;
                }
                break;
            }
            case EngineEvent::Ready: break;
        }
    }

    // The full view's timer: what Chromium said, and its newest picture of the page.
    void full_poll() {
        if (!engine_) return;
        for (auto& ev : engine_->take_events()) {
            full_event(ev);
            if (!engine_) return;   // it stopped
        }
        if (!full_ || !full_img_) return;
        std::shared_ptr<Picture> f;
        if (!engine_->take_frame(f)) return;
        // The first pictures are of the empty page Chromium starts with: wait for the real one.
        if (page_url_.empty()) return;
        std::shared_ptr<Picture> old = frame_;   // alive until the widget has let go of it
        lv_image_cache_drop(&full_dsc_);
        frame_ = f;
        describe(full_dsc_, *frame_);
        lv_image_set_src(full_img_, &full_dsc_);
        lv_obj_invalidate(full_img_);
        if (full_note_) {
            lv_obj_delete(full_note_);
            full_note_ = nullptr;
        }
    }

    // ---- moving around

    size_t last_visible() const {   // index past the last line that fits
        int y = 0;
        size_t i = top_;
        for (; i < lines_.size(); ++i) {
            if (y + lines_[i].th > view_h()) break;
            y += lines_[i].h;
        }
        return i;
    }

    size_t max_top() const {   // the top line that shows the end of the page
        int y = 0;
        size_t i = lines_.size();
        while (i > 0) {
            int add = lines_[i - 1].h;
            if (y + (i == lines_.size() ? lines_[i - 1].th : add) > view_h()) break;
            y += add;
            --i;
        }
        return i;
    }

    void scroll(int dir) {
        if (lines_.empty()) return;
        size_t t = top_;
        if (dir > 0 && top_ < max_top()) ++top_;
        if (dir < 0 && top_ > 0) --top_;
        if (t != top_) settle_focus();
        render();
    }

    void page(int dir) {
        if (lines_.empty()) return;
        if (dir > 0) {
            size_t end = last_visible();
            top_ = std::min(end > top_ + 1 ? end - 1 : top_ + 1, max_top());   // keep one line for context
        } else {
            int y = 0;
            size_t i = top_;
            while (i > 0 && y + lines_[i - 1].h <= view_h() - lines_[top_].h) y += lines_[--i].h;
            top_ = i;
        }
        settle_focus();
        render();
    }

    void top() {
        top_ = 0;
        focus_ = -1;
        render();
    }

    void bottom() {
        top_ = max_top();
        focus_ = -1;
        render();
    }

    bool link_visible(int link) const {
        if (link < 0 || size_t(link) >= link_line_.size() || link_line_[size_t(link)] < 0) return false;
        size_t l = size_t(link_line_[size_t(link)]);
        return l >= top_ && l < last_visible();
    }

    // A focused link that scrolled away is no longer focused: Enter must
    // never open something you can't see.
    void settle_focus() {
        if (focus_ >= 0 && !link_visible(focus_)) focus_ = -1;
    }

    void next_link(int dir) {
        if (lines_.empty()) return;
        int n = int(doc_.links.size());
        for (int pass = 0; pass < 2; ++pass) {
            int start = focus_ >= 0 ? focus_ + dir : dir > 0 ? 0 : n - 1;
            for (int i = start; i >= 0 && i < n; i += dir)
                if (link_visible(i)) {
                    focus_ = i;
                    render();
                    return;
                }
            // none left on this screen: turn the page and take its first (or last) link
            if (pass == 1) break;
            size_t before = top_;
            if (dir > 0) page(1);
            else page(-1);
            if (top_ == before) break;
            focus_ = -1;
        }
        render();
    }

    // ---- drawing

    void show_message(const std::string& msg, const std::string& url = "") {
        leave_full();
        clear_pictures();
        lines_.clear();
        doc_ = Doc{};
        link_line_.clear();
        focus_ = -1;
        top_ = 0;
        full_stopped_ = false;
        lv_obj_clean(view_);
        lv_obj_t* l = label(view_, msg.c_str(), &zs_font_12, kText);
        lv_obj_set_pos(l, kPad, 8);
        lv_obj_set_width(l, kScreenW - 2 * kPad);
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        if (!url.empty()) {
            lv_obj_t* u = label(view_, short_url(url).c_str(), &zs_font_12, kMuted);
            lv_obj_update_layout(l);   // under the message, however many lines it took
            lv_obj_set_pos(u, kPad, 8 + lv_obj_get_height(l) + 8);
            lv_obj_set_width(u, kScreenW - 2 * kPad);
            lv_label_set_long_mode(u, LV_LABEL_LONG_WRAP);
        }
        show_title();
        update_pos();
    }

    // The title row: which tab, and the page's title. With a link in focus: where it goes.
    void show_title() {
        std::string t;
        if (tabs_.size() > 1) t = fmt("%d/%d ", int(tab_ + 1), int(tabs_.size()));
        std::string link = full_ ? "" : focused_link();
        t += link.empty() ? title_text_ : short_url(link);
        lv_label_set_text(title_, t.c_str());
        lv_obj_set_style_text_color(title_, c(link.empty() ? kAccent : kMuted), 0);
    }

    // The right of the title row: a file being saved, then how far down the
    // page you are (or that it is loading; in the full view, what the keys do).
    void update_pos() {
        static const char* const dots[] = {"", ".", "..", "..."};
        std::string s;
        if (!downloads_.empty()) s = std::string(LV_SYMBOL_DOWNLOAD " ") + download_progress() + "  ";
        if (full_) {
            s += fmode_ == FullMode::Type ? LV_SYMBOL_KEYBOARD : fmode_ == FullMode::Point ? LV_SYMBOL_GPS
                 : full_loading_ ? dots[(dots_ / 3) % 4] : "";
        } else if (job_ || grab_.active) {
            s += dots[(dots_ / 3) % 4];
        } else if (!lines_.empty()) {
            size_t mt = max_top();
            if (mt) s += fmt("%d%%", int(std::min<size_t>(100, top_ * 100 / mt)));
        }
        if (s != pos_text_) {
            pos_text_ = s;
            lv_label_set_text(pos_, s.c_str());
            lv_obj_set_width(title_, kScreenW - 2 * kPad - (downloads_.empty() ? 40 : 110));
        }
    }

    lv_obj_t* box(int x, int y, int w, int h, uint32_t color) {
        lv_obj_t* o = lv_obj_create(view_);
        style_plain(o);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(o, x, y);
        lv_obj_set_size(o, w, h);
        lv_obj_set_style_bg_color(o, c(color), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(o, 0, 0);
        return o;
    }

    void render() {
        if (full_) return;
        lv_obj_clean(view_);
        show_title();
        int y = 0;
        size_t end = last_visible();
        for (size_t i = top_; i < end; ++i) {
            const Line& ln = lines_[i];
            if (ln.image >= 0) {
                // the whole picture, once, from its first strip on screen (the view clips it)
                bool first = i == top_ || lines_[i - 1].image != ln.image;
                auto it = shown_.find(ln.image);
                if (first && it != shown_.end()) {
                    lv_obj_t* im = lv_image_create(view_);
                    lv_image_set_src(im, &it->second->dsc);
                    lv_obj_set_pos(im, kPad + ln.image_x, y - ln.image_y);
                    if (ln.link >= 0 && ln.link == focus_) {
                        lv_obj_set_style_outline_width(im, 2, 0);
                        lv_obj_set_style_outline_color(im, c(kAccent), 0);
                        lv_obj_set_style_outline_pad(im, 1, 0);
                    }
                }
                y += ln.h;
                continue;
            }
            if (ln.shade) {
                bool more = i + 1 < lines_.size() && lines_[i + 1].shade && lines_[i + 1].block == ln.block;
                box(kPad - 2, y, kScreenW - 2 * kPad + 4, more ? ln.h : ln.th + 1, kSurface);
            }
            if (ln.bar) box(kPad + 2, y, 2, ln.h, kSurface2);
            if (ln.rule) box(kPad, ln.pieces.empty() ? y + 4 : y + ln.th + 1, kScreenW - 2 * kPad, 1, kSurface2);
            for (auto& p : ln.pieces) {
                bool is_link = p.link >= 0;
                bool focused = is_link && p.link == focus_;
                bool field = is_link && p.style == Style::Code && href_field(doc_.links[size_t(p.link)]) >= 0;
                int lh = int(lv_font_get_line_height(font_for(p.style)));
                if (field && !focused) {   // a text box: a lighter box behind it
                    int tw = metrics_.width(p.text, p.style);
                    lv_obj_t* b = box(kPad + p.x, y + ln.th - lh, tw, lh, kSurface);
                    lv_obj_set_style_border_width(b, 1, 0);
                    lv_obj_set_style_border_color(b, c(kMuted), 0);
                    lv_obj_set_style_border_opa(b, LV_OPA_COVER, 0);
                }
                lv_obj_t* l = lv_label_create(view_);
                lv_label_set_text(l, p.text.c_str());
                lv_obj_set_style_text_font(l, font_for(p.style), 0);
                lv_obj_set_style_text_color(
                    l, c(focused ? kOnAccent : field ? kText : is_link ? kAccent : color_for(p.style)), 0);
                if (is_link && !focused && !field) lv_obj_set_style_text_decor(l, LV_TEXT_DECOR_UNDERLINE, 0);
                if (focused) {
                    look::focus_fill(l, 0);
                } else if (p.style == Style::Code && !field) {
                    lv_obj_set_style_bg_color(l, c(kSurface), 0);
                    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
                }
                // headings sit on the baseline of their (taller) line
                lv_obj_set_pos(l, kPad + p.x, y + ln.th - lh);
            }
            y += ln.h;
        }
        update_pos();
    }

    // ---- address, find, contents

    using Done = std::function<void(const std::string&)>;
    // A text box over the page (a Text screen while it is up). lines: a box
    // of several lines, where Enter is a new line and Ctrl + D is done.
    // cancel: what Esc does besides closing it.
    void ask(const std::string& title, const std::string& initial, Done done, const std::string& hint = "",
             bool password = false, bool lines = false, std::function<void()> cancel = nullptr) {
        close_input();
        done_ = std::move(done);
        cancel_ = std::move(cancel);
        if (lines)
            shell_set_actions({{"New line", 0, "Enter", nullptr}, {"Done", 'd', "Ctrl D", [this] { finish_input(); }},
                               {"Cancel", 0, "Esc", nullptr}});
        else
            shell_set_actions({{"OK", 0, "Enter", nullptr}, {"Cancel", 0, "Esc", nullptr}});
        input_ = lv_obj_create(root_);
        look::raised(input_);
        lv_obj_set_size(input_, 300, lines ? 112 : 64);
        lv_obj_align(input_, LV_ALIGN_TOP_MID, 0, lines ? 8 : 18);
        lv_obj_remove_flag(input_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t* t = label(input_, title.c_str(), &zs_font_12, kMuted);
        lv_obj_set_width(t, 280);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        lv_obj_t* ta = lv_textarea_create(input_);
        look::field(ta);
        lv_textarea_set_one_line(ta, !lines);
        lv_textarea_set_password_mode(ta, password);
        lv_textarea_set_text(ta, initial.c_str());
        if (!hint.empty()) lv_textarea_set_placeholder_text(ta, hint.c_str());
        lv_obj_set_width(ta, 280);
        lv_obj_set_style_text_font(ta, &zs_font_12, 0);
        lv_obj_set_scrollbar_mode(ta, LV_SCROLLBAR_MODE_OFF);
        // under the title, whatever height the box's own style gives a line
        lv_obj_update_layout(input_);
        int edges = int(lv_obj_get_height(input_)) - int(lv_obj_get_content_height(input_));
        if (lines) lv_obj_set_height(ta, int(lv_obj_get_content_height(input_)) - 18);
        else lv_obj_set_height(input_, 18 + int(lv_obj_get_height(ta)) + edges);   // the box fits its one line
        lv_obj_align(ta, LV_ALIGN_TOP_MID, 0, 18);
        lv_obj_add_event_cb(ta, [](lv_event_t* e) {
            static_cast<BrowserApp*>(lv_event_get_user_data(e))->finish_input();
        }, LV_EVENT_READY, this);
        input_ta_ = ta;
        lv_group_add_obj(group, ta);
        lv_group_focus_obj(ta);
        lv_group_set_editing(group, true);
    }

    void finish_input() {
        if (!input_ || !input_ta_) return;
        std::string v = lv_textarea_get_text(input_ta_);
        Done d = std::move(done_);
        done_ = nullptr;
        cancel_ = nullptr;
        if (lv_indev_t* in = lv_indev_active()) lv_indev_wait_release(in);
        close_input();
        if (d) d(v);
    }

    void close_input() {
        if (!input_) return;
        lv_group_set_editing(group, false);
        lv_obj_t* in = input_;
        input_ = nullptr;
        input_ta_ = nullptr;
        sites_ = nullptr;   // went with the box
        site_list_.clear();
        site_taken_ = false;
        lv_obj_delete_async(in);
        set_actions();
    }

    void ask_address() {
        // Empty, so typing starts a new address; the current one is the hint.
        std::string cur = hist().empty() || hist().back().url == kHomeUrl ? "" : short_url(hist().back().url);
        ask("Address, or words to search for", "", [this](const std::string& v) {
            std::string u = typed_url(v, home_dir());
            if (!u.empty()) go(u);
        }, cur);
        address_box();
    }

    // ---- the address box's websites (address.h)
    //
    // Under the address, up to three websites that finish what is typed: the
    // bookmarks, the sites visited and well-known ones. Tab types the bright
    // one, Tab again swaps it for the next, Backspace straight after Tab
    // takes it back. With none showing, the row lists the Ctrl keys that type
    // https://, www. and the endings (they are in the Tab menu too).
    //
    // ZeroOS's word suggestions (its bar over the status bar) would offer
    // words for a website's name, so they are off here (a LVGL flag the OS
    // reads, kNoSuggestFlag in its ui/suggest_bar.h), until a space makes it
    // a search: then they are words again.
    static constexpr lv_obj_flag_t kNoWordsFlag = LV_OBJ_FLAG_USER_4;

    void address_box() {
        if (!input_ || !input_ta_) return;
        site_bookmarks_.clear();
        site_history_.clear();
        for (auto& b : bookmarks_) site_bookmarks_.push_back(b.first);
        for (auto& v : visited_) site_history_.push_back(v.first);
        shell_set_actions({{"OK", 0, "Enter", nullptr},
                           {"Cancel", 0, "Esc", nullptr},
                           {"https:// (again: http://)", 'h', nullptr, [this] { site_edit(cycle_scheme(ta_text(), ta_cursor()), true); }},
                           {"www.", 'w', nullptr, [this] { site_edit(toggle_www(ta_text(), ta_cursor()), true); }},
                           {".com", 'c', nullptr, [this] { site_ending(".com"); }},
                           {".org", 'o', nullptr, [this] { site_ending(".org"); }},
                           {".net", 'n', nullptr, [this] { site_ending(".net"); }},
                           {"Next ending (.co.uk, .io ...)", 'e', nullptr,
                            [this] { site_ending(next_ending(ta_text(), ta_cursor())); }}});
        lv_obj_update_layout(input_);
        int below = 18 + int(lv_obj_get_height(input_ta_));
        lv_obj_set_height(input_, lv_obj_get_height(input_) + 16);
        sites_ = lv_obj_create(input_);
        style_plain(sites_);
        lv_obj_set_size(sites_, 280, 14);
        lv_obj_align(sites_, LV_ALIGN_TOP_MID, 0, below + 2);
        lv_obj_remove_flag(sites_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(sites_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(sites_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(sites_, 7, 0);
        site_chip_ = lv_obj_create(sites_);
        style_plain(site_chip_);
        lv_obj_set_size(site_chip_, LV_SIZE_CONTENT, 13);
        lv_obj_set_style_pad_hor(site_chip_, 3, 0);
        lv_obj_set_style_radius(site_chip_, 3, 0);
        lv_obj_set_style_bg_color(site_chip_, c(kAccent), 0);
        lv_obj_set_style_bg_opa(site_chip_, LV_OPA_COVER, 0);
        lv_obj_remove_flag(site_chip_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_center(label(site_chip_, "Tab", &zs_font_12, kOnAccent));
        for (auto& l : site_labels_) l = label(sites_, "", &zs_font_12, kMuted);
        lv_obj_add_event_cb(input_ta_, [](lv_event_t* e) {
            auto* self = static_cast<BrowserApp*>(lv_event_get_user_data(e));
            if (self->site_internal_ || !self->sites_) return;
            self->site_taken_ = false;
            self->refresh_sites();
        }, LV_EVENT_VALUE_CHANGED, this);
        refresh_sites();
    }

    std::string ta_text() const { return input_ta_ ? lv_textarea_get_text(input_ta_) : ""; }

    // The cursor as a byte offset into ta_text() (LVGL counts characters).
    size_t ta_cursor() const {
        if (!input_ta_) return 0;
        const char* t = lv_textarea_get_text(input_ta_);
        uint32_t chars = lv_textarea_get_cursor_pos(input_ta_);
        size_t i = 0;
        while (t[i] && chars > 0) {
            ++i;
            while ((static_cast<unsigned char>(t[i]) & 0xC0) == 0x80) ++i;
            --chars;
        }
        return i;
    }

    // Put `t` in the box. typed: as if typed (the websites follow it);
    // otherwise Tab is putting a website there and the list stays.
    void site_edit(const Typed& t, bool typed) {
        if (!input_ta_) return;
        site_internal_ = !typed;
        lv_textarea_set_text(input_ta_, t.text.c_str());
        uint32_t chars = 0;
        for (size_t i = 0; i < t.cursor && i < t.text.size(); ++i)
            if ((static_cast<unsigned char>(t.text[i]) & 0xC0) != 0x80) ++chars;
        lv_textarea_set_cursor_pos(input_ta_, int32_t(chars));
        site_internal_ = false;
        if (typed) {
            site_taken_ = false;
            refresh_sites();
        }
    }

    void site_ending(const std::string& ending) { site_edit(type_ending(ta_text(), ta_cursor(), ending), true); }

    void refresh_sites() {
        if (!sites_) return;
        std::string text = ta_text();
        // A space: it is a search, so ZeroOS's word suggestions are back.
        if (text.find(' ') != std::string::npos) lv_obj_remove_flag(input_ta_, kNoWordsFlag);
        else lv_obj_add_flag(input_ta_, kNoWordsFlag);
        site_list_ = site_suggestions(text, site_bookmarks_, site_history_);
        site_sel_ = 0;
        render_sites();
    }

    void render_sites() {
        if (!sites_) return;
        bool any = !site_list_.empty();
        if (any) lv_obj_remove_flag(site_chip_, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(site_chip_, LV_OBJ_FLAG_HIDDEN);
        for (size_t i = 0; i < kMaxSites; ++i) {
            lv_obj_t* l = site_labels_[i];
            if (i < site_list_.size()) {
                // A long one is cut short here (Tab types all of it); the row clips the rest.
                std::string s = site_list_[i];
                if (s.size() > 24) s = s.substr(0, 22) + "..";
                lv_label_set_text(l, s.c_str());
                lv_obj_set_style_text_color(l, c(int(i) == site_sel_ ? kText : kMuted), 0);
                lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN);
            } else if (i == 0 && !any && ta_text().find(' ') == std::string::npos) {
                lv_label_set_text(l, "Ctrl + H https://  W www.  C .com  E more");
                lv_obj_set_style_text_color(l, c(kMuted), 0);
                lv_obj_remove_flag(l, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    // A key while the address box is up, before the box types it.
    bool site_key(uint32_t key) {
        if (key == LV_KEY_NEXT && !site_list_.empty()) {   // Tab: type the bright one
            if (!site_taken_) site_typed_ = ta_text();
            std::string s = site_list_[site_sel_];
            site_edit({s, s.size()}, false);
            site_taken_ = true;
            if (site_list_.size() == 1) site_list_.clear();   // nothing else: Tab is the menu again
            else site_sel_ = (site_sel_ + 1) % int(site_list_.size());
            render_sites();
            return true;
        }
        if (key == LV_KEY_BACKSPACE && site_taken_) {   // straight after Tab: what was typed comes back
            site_edit({site_typed_, site_typed_.size()}, true);
            return true;
        }
        if (key != LV_KEY_NEXT) site_taken_ = false;
        return false;
    }

    void ask_search() {
        ask("Search the web (DuckDuckGo)", "", [this](const std::string& v) {
            std::string t = v;
            t.erase(0, t.find_first_not_of(' '));
            if (t.empty()) return;
            // The search page is a plain one: the page view shows it best, wherever you searched from.
            if (!hist().empty()) hist().back().top = top_;
            Visit s;
            s.url = search_url(t);
            hist().push_back(s);
            tabs_[tab_].forward.clear();
            open(hist().back(), false);
        });
    }

    void ask_find() {
        if (lines_.empty() && !full_) return;
        ask("Find on this page", find_, [this](const std::string& v) {
            bool again = v == find_;
            find_ = v;
            if (full_) {
                if (engine_ && !find_.empty()) engine_->eval("String(window.find(" + json_quote(find_) + ", false, false, true))", "find");
                return;
            }
            find(again);
        });
    }

    static std::string lower(std::string s) {
        for (auto& ch : s) ch = char(std::tolower((unsigned char)ch));
        return s;
    }

    void find(bool again) {
        if (find_.empty() || lines_.empty()) return;
        std::string q = lower(find_);
        size_t n = lines_.size();
        size_t from = again ? top_ + 1 : top_;
        for (size_t k = 0; k < n; ++k) {
            size_t i = (from + k) % n;
            std::string t;
            for (auto& p : lines_[i].pieces) t += p.text;
            if (lower(t).find(q) != std::string::npos) {
                if (from + k >= n) shell_toast("From the top");
                top_ = std::min(i, max_top());
                focus_ = -1;
                render();
                return;
            }
        }
        shell_toast("\"" + find_ + "\" isn't on this page");
    }

    void open_contents() {
        std::vector<size_t> heads;
        for (size_t i = 0; i < doc_.blocks.size(); ++i)
            if (doc_.blocks[i].kind == Block::Heading && doc_.blocks[i].level <= 3) heads.push_back(i);
        if (heads.empty()) {
            shell_toast("No headings on this page");
            return;
        }
        std::vector<std::string> rows;
        int focus = 0;
        size_t here = lines_.empty() ? 0 : lines_[top_].block;
        for (size_t b : heads) {
            const Block& blk = doc_.blocks[b];
            std::string t(size_t(blk.level - 1) * 3, ' ');
            for (auto& r : blk.runs) t += r.text;
            if (b <= here) focus = int(rows.size());
            rows.push_back(t);
        }
        open_picker(rows, focus, "No headings", [this, heads](int i) { contents_pick(heads[size_t(i)]); });
    }

    // A List screen over the page (contents, history, tabs, a form's
    // choices): typing narrows it, Enter picks a row. heading: a question
    // above the rows. cancel: what Esc does besides closing it.
    void open_picker(const std::vector<std::string>& rows, int focus, const char* empty,
                     std::function<void(int)> pick, const std::string& heading = "",
                     std::function<void()> cancel = nullptr) {
        close_picker();
        picker_cancel_ = std::move(cancel);
        shell_set_actions({{"Choose", 0, "Enter", nullptr}, {"Close", 0, "Esc", nullptr}});
        picker_ = lv_obj_create(root_);
        style_panel(picker_);
        lv_obj_set_size(picker_, kScreenW - 8, kBodyH - 4);
        lv_obj_set_pos(picker_, 4, 2);
        lv_obj_set_style_pad_all(picker_, 2, 0);
        lv_obj_remove_flag(picker_, LV_OBJ_FLAG_SCROLLABLE);
        int y = 0;
        if (!heading.empty()) {
            lv_obj_t* h = label(picker_, heading.c_str(), &zs_font_12, kText);
            lv_obj_set_pos(h, 4, 2);
            lv_obj_set_width(h, kScreenW - 24);
            lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
            lv_obj_update_layout(h);
            int hh = std::min(int(lv_obj_get_height(h)), kBodyH - 8 - 48);   // room for two rows under it
            lv_obj_set_height(h, hh);
            y = hh + 6;
        }
        picker_list_.build(picker_, 0, y, kScreenW - 12, kBodyH - 8 - y);
        picker_list_.set_empty_text(empty);
        for (size_t i = 0; i < rows.size(); ++i)
            picker_list_.add(nullptr, rows[i], "", [this, pick, i] {
                picker_cancel_ = nullptr;
                close_picker();   // ListView runs this after the key, so the list may go
                pick(int(i));
            });
        picker_list_.finish();
        picker_list_.focus(focus);
    }

    void close_picker() {
        if (!picker_) return;
        picker_cancel_ = nullptr;
        lv_obj_t* p = picker_;
        picker_ = nullptr;
        lv_group_remove_all_objs(group);
        picker_list_.reset();
        lv_obj_delete_async(p);
        set_actions();
    }

    void contents_pick(size_t block) {
        for (size_t i = 0; i < lines_.size(); ++i)
            if (lines_[i].block >= block) {
                top_ = std::min(i, max_top());
                break;
            }
        if (!hist().empty()) hist().back().top = top_;
        focus_ = -1;
        render();
    }

    lv_obj_t* root_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* pos_ = nullptr;
    lv_obj_t* view_ = nullptr;
    lv_obj_t* input_ = nullptr;
    lv_obj_t* input_ta_ = nullptr;
    lv_obj_t* sites_ = nullptr;   // the address box's websites (address_box())
    lv_obj_t* site_chip_ = nullptr;
    lv_obj_t* site_labels_[kMaxSites] = {};
    std::vector<std::string> site_list_, site_bookmarks_, site_history_;
    int site_sel_ = 0;            // the one Tab types next
    bool site_taken_ = false;     // the text is one Tab typed (Backspace takes it back)
    bool site_internal_ = false;  // Tab is changing the text: the list stays
    std::string site_typed_;      // what was typed before Tab
    lv_obj_t* picker_ = nullptr;
    ListView picker_list_;
    Done done_;
    std::function<void()> cancel_, picker_cancel_;

    Metrics metrics_;
    Doc doc_;
    std::vector<Line> lines_;
    std::vector<int> link_line_;   // first line of each link
    std::string page_url_, page_type_, link_base_, title_text_, loading_url_, pending_frag_, find_, pos_text_;
    std::vector<Tab> tabs_;
    size_t tab_ = 0;
    Bookmarks bookmarks_, visited_;
    std::map<std::string, std::pair<std::string, std::string>> sign_ins_;   // host -> (user, password), this session
    size_t top_ = 0, restore_top_ = 0;
    int focus_ = -1;
    int dots_ = 0;
    int redirects_ = 0;   // <meta refresh> hops since the last link

    std::shared_ptr<Job> job_;
    std::thread worker_;

    bool pictures_on_ = true;
    std::map<int, std::unique_ptr<Shown>> shown_;   // Doc::images index -> picture
    std::shared_ptr<PictureJob> pictures_;
    std::thread picture_worker_;

    std::vector<std::unique_ptr<Download>> downloads_;

    // the full view
    std::unique_ptr<Engine> engine_;
    lv_timer_t* full_timer_ = nullptr;
    bool full_ = false;            // the screen shows Chromium's picture of the page
    bool full_loading_ = false;
    bool full_stopped_ = false;    // it ran out of memory on this page
    bool install_offer_ = false;   // the screen says "Enter installs Chromium"
    FullMode fmode_ = FullMode::Browse;
    int engine_idle_ = 0;          // ticks since the full view was left
    Grab grab_;
    lv_obj_t* full_img_ = nullptr;
    lv_obj_t* full_note_ = nullptr;
    lv_obj_t* cursor_ = nullptr;
    lv_image_dsc_t full_dsc_{};
    std::shared_ptr<Picture> frame_;
    int px_ = kScreenW / 2, py_ = 60;   // the pointer
    int step_ = 4;
    uint32_t last_move_ = 0, last_move_at_ = 0;
};
}  // namespace

std::unique_ptr<App> make_browser_app() { return std::make_unique<BrowserApp>(); }

}  // namespace zs
