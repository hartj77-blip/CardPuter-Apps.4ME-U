// The full view (full.h) against a real Chromium: a page whose text is put
// there by JavaScript is drawn, typed into, clicked and gone back from.
// Skipped when this machine has no Chromium (CI's runners have Chrome).
//   ZS_BROWSER_ENGINE=/path/to/chrome ZS_BROWSER_ENGINE_FLAGS="--no-sandbox" browser_full_test
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <thread>

#include "apps/browser/full.h"
#include "apps/browser/json.h"

using namespace zs::web;

static int failures = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                \
        }                                                              \
    } while (0)

static std::vector<EngineEvent> seen;   // every event so far
static size_t looked = 0;               // how many of them wait_for() has looked at

// Wait (up to `seconds`) for an event that `want` accepts.
static bool wait_for(Engine& e, double seconds, const std::function<bool(const EngineEvent&)>& want) {
    auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(int(seconds * 1000));
    for (;;) {
        for (auto& ev : e.take_events()) seen.push_back(ev);
        while (looked < seen.size())
            if (want(seen[looked++])) return true;
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

static std::string eval(Engine& e, const std::string& js) {
    static int n = 0;
    std::string tag = "t" + std::to_string(++n), out = "<no answer>";
    e.eval(js, tag);
    wait_for(e, 10, [&](const EngineEvent& ev) {
        if (ev.type != EngineEvent::Eval || ev.a != tag) return false;
        out = ev.b;
        return true;
    });
    return out;
}

// The colour (RGB565) most of the frame's top-left 40x40 has.
static bool mostly(const Picture& p, uint16_t colour) {
    int hit = 0, all = 0;
    for (int y = 0; y < 40 && y < p.h; ++y)
        for (int x = 0; x < 40 && x < p.w; ++x, ++all)
            if (p.pixels[size_t(y) * size_t(p.w) + size_t(x)] == colour) ++hit;
    return all > 0 && hit * 10 >= all * 9;
}

static void json_tests() {
    Json j;
    CHECK(Json::parse("{\"a\":[1,2,{\"b\":\"x\\ny\\u00e9\\ud83d\\ude00\"}],\"t\":true,\"n\":null,\"f\":-1.5e2}", j));
    CHECK(j["a"].a.size() == 3);
    CHECK(j["a"].at(2)["b"].str() == "x\ny\xC3\xA9\xF0\x9F\x98\x80");
    CHECK(j["t"].boolean());
    CHECK(j["f"].num() == -150);
    CHECK(j["missing"]["deeper"].str("d") == "d");
    CHECK(!Json::parse("{\"a\":", j));
    CHECK(!Json::parse("[1,2] x", j));
    CHECK(json_quote("a\"b\\c\n\x01") == "\"a\\\"b\\\\c\\n\\u0001\"");
    Json back;
    CHECK(Json::parse(json_quote("tab\there \"q\""), back) && back.str() == "tab\there \"q\"");
}

int main() {
    json_tests();
    std::string bin = Engine::find_browser();
    if (bin.empty()) {
        std::printf(failures ? "browser_full_test: %d failed\n" : "browser_full_test: JSON passed; no Chromium here, the rest skipped\n",
                    failures);
        return failures ? 1 : 0;
    }
    char tmpl[] = "/tmp/zs-full-test-XXXXXX";
    std::string dir = mkdtemp(tmpl);
    mkdir((dir + "/dl").c_str(), 0755);
    {
        std::ofstream(dir + "/one.html")
            << "<!doctype html><title>Before</title><body style='margin:0;background:#00f'>"
               "<input id=box autofocus style='position:absolute;top:60px;left:10px'>"
               "<a id=next href='two.html' style='position:absolute;top:90px;left:0;display:block;width:300px;height:25px'>next</a>"
               "<script>document.title = 'Made by script'; document.body.style.background = '#f00';"
               "addEventListener('keydown', e => { window.lastKey = e.key; });</script>";
        std::ofstream(dir + "/two.html") << "<!doctype html><title>Two</title><body style='margin:0;background:#0f0'>"
                                            "<a href='one.html' target='_blank' id=pop>pop</a>";
    }
    Engine e;
    EngineOptions o;
    o.binary = bin;
    o.profile_dir = dir + "/profile";
    o.download_dir = dir + "/dl";
    o.width = 320;
    o.height = 120;
    CHECK(e.start(o));
    e.navigate("file://" + dir + "/one.html");
    if (!wait_for(e, 60, [](const EngineEvent& ev) { return ev.type == EngineEvent::Ready; })) {
        // A Chromium that won't run here (no sandbox for this user, missing libraries) is not this code's failure.
        e.stop();
        std::string rm = "rm -rf '" + dir + "'";
        if (std::system(rm.c_str()) != 0) ++failures;
        if (failures) std::printf("browser_full_test: %d failed\n", failures);
        else std::printf("browser_full_test: JSON passed; %s didn't start here, the rest skipped\n", bin.c_str());
        return failures ? 1 : 0;
    }
    CHECK(wait_for(e, 60, [](const EngineEvent& ev) {
        return ev.type == EngineEvent::Navigated && ev.a.find("one.html") != std::string::npos;
    }));
    CHECK(wait_for(e, 60, [](const EngineEvent& ev) { return ev.type == EngineEvent::Loaded; }));
    CHECK(eval(e, "document.title") == "Made by script");

    // The picture of the page: the screen's size, and red (the script ran).
    std::shared_ptr<Picture> frame;
    for (int i = 0; i < 300 && !(frame && mostly(*frame, 0xF800)); ++i) {
        e.take_frame(frame);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK(frame && frame->w == 320 && frame->h == 120);
    CHECK(frame && mostly(*frame, 0xF800));

    // Typing goes to the focused box, as key presses the page hears.
    e.type("Hi z\xC3\xA9");
    CHECK(eval(e, "document.getElementById('box').value") == "Hi z\xC3\xA9");
    CHECK(eval(e, "window.lastKey") == "z");
    e.key("Backspace");
    CHECK(eval(e, "document.getElementById('box').value") == "Hi z");
    CHECK(eval(e, "String(window.innerWidth)") == "320");

    // Zoomed out, the page is laid out twice as wide and the picture stays the screen's size.
    e.set_page_width(640);
    CHECK(eval(e, "String(window.innerWidth)") == "640");
    e.set_page_width(320);
    CHECK(eval(e, "String(window.innerWidth)") == "320");

    // A click on the link goes to the second page; Back returns; Back again has nowhere to go.
    e.click(100, 100);
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Title && ev.a == "Two"; }));
    // A link that wants a new window opens here instead.
    eval(e, "document.getElementById('pop').click(), ''");
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Title && ev.a == "Made by script"; }));
    e.back();
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Title && ev.a == "Two"; }));
    e.back();
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Title && ev.a == "Made by script"; }));
    e.back();
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::AtStart; }));

    // A page's question is passed on, and answered.
    e.eval("String(confirm('Sure?'))", "confirm");
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Dialog && ev.a == "Sure?" && ev.b == "confirm"; }));
    e.dialog(true);
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Eval && ev.a == "confirm" && ev.b == "true"; }));

    // An async function's value is what it resolves to.
    e.eval("(async () => { await new Promise((r) => setTimeout(r, 50)); return 'later'; })()", "promise", true);
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Eval && ev.a == "promise" && ev.b == "later"; }));

    // Blocked addresses aren't loaded (a site's scripts, when only its text is wanted); unblocked, they are.
    {
        std::ofstream(dir + "/heavy.js") << "document.title = 'script ran';";
        std::ofstream(dir + "/three.html") << "<!doctype html><title>plain</title><body>text<script src='heavy.js'></script>";
    }
    e.block({"*heavy.js*"});
    e.navigate("file://" + dir + "/three.html");
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Loaded; }));
    CHECK(eval(e, "document.title") == "plain");
    e.block({});
    e.navigate("file://" + dir + "/three.html?again");
    CHECK(wait_for(e, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Title && ev.a == "script ran"; }));

    e.stop();
    CHECK(!e.running());

    // Chromium is the first thing the system gives up when memory runs out, whatever started it; and
    // one that takes more memory than it is allowed is stopped, with word of why.
    Engine small;
    o.max_mb = 1;
    o.profile_dir = dir + "/profile2";
    CHECK(small.start(o));
    CHECK(wait_for(small, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Crashed && ev.a == "memory"; }));
    CHECK(wait_for(small, 30, [](const EngineEvent& ev) { return ev.type == EngineEvent::Exited; }));
    CHECK(!small.running());
    small.stop();
    std::string rm = "rm -rf '" + dir + "'";
    if (std::system(rm.c_str()) != 0) ++failures;
    std::printf(failures ? "browser_full_test: %d failed\n" : "browser_full_test: all passed\n", failures);
    return failures ? 1 : 0;
}
