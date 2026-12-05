// The full view: pages drawn by Chromium, for the sites the page view can't
// show (they need JavaScript and CSS). Chromium runs without a window
// (headless) and is told what to do, and says what it drew, over its DevTools
// pipe: JSON messages, each ended by a zero byte. This class starts it, sends
// the keys and the pointer, and keeps the newest picture of the page.
//
// Chromium is not part of ZeroOS: the full view is there when it is installed
// (the Dock app brings it, or `sudo apt install chromium-headless-shell`).
// No LVGL in here; tests/full_test.cpp drives a real Chromium when the
// machine has one.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "apps/browser/picture.h"

namespace zs::web {

struct EngineEvent {
    enum Type {
        Ready,           // Chromium is up
        Navigated,       // a: the address now showing
        Title,           // a: the page's title
        Loading,
        Loaded,
        Failed,          // a: why the page didn't load
        Dialog,          // a page's alert/confirm/prompt. a: its text, b: "alert", "confirm", "prompt", c: prompt's default
        Eval,            // the answer to eval(). a: the tag, b: the value
        DownloadStarted, // a: the file's name
        DownloadDone,    // a: the file's name
        DownloadFailed,  // a: the file's name
        FileChooser,     // the page asks for a file to upload. n: which control
        AtStart,         // back(): there is no page before this one
        AtEnd,           // forward(): none after
        Crashed,         // the page's process died, or Chromium was stopped for taking too much memory (a: "memory")
        Exited,          // Chromium itself is gone
    };
    Type type;
    std::string a, b, c;
    int n = 0;
};

struct EngineOptions {
    std::string binary;        // from Engine::find_browser()
    std::string profile_dir;   // its cookies, cache and settings
    std::string download_dir;
    std::string language;      // "en-GB,en;q=0.8"
    int width = 320;           // the screen it draws for, in pixels
    int height = 120;
    // The most memory Chromium and its helpers may take, in MB. Past it they are
    // stopped (a Crashed event, a: "memory"): on 512 MB a page that keeps growing
    // otherwise takes the whole device down with it. 0: 70% of the device's RAM.
    int max_mb = 0;
};

class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // The Chromium on this machine ($ZS_BROWSER_ENGINE, chromium-headless-shell,
    // chromium ...), or "" if there is none.
    static std::string find_browser();

    // Start Chromium. False if it can't be started. Ready comes as an event.
    bool start(const EngineOptions& o);
    void stop();
    bool running() const;

    void navigate(const std::string& url);   // before Ready: kept, and opened then
    void reload();
    void stop_loading();
    void back();      // or AtStart
    void forward();   // or AtEnd

    // The page is laid out css_w wide and shown shrunk to the screen: 320 is
    // one to one, 640 shows twice as much, half the size.
    void set_page_width(int css_w);
    int page_width() const;
    int page_height() const;

    // A key with no text of its own ("Enter", "Tab", "ArrowDown", "Backspace",
    // "Escape", "PageDown" ...). shift: with Shift held.
    void key(const std::string& name, bool shift = false);
    // Typed text (UTF-8): a letter, or more.
    void type(const std::string& text);
    // The pointer, in screen pixels.
    void move(int x, int y);
    void click(int x, int y);
    void wheel(int x, int y, int dx, int dy);

    // Run JavaScript in the page; its value (make it a string) comes back as an Eval event with this tag.
    // wait: the JavaScript is a promise (an async function): its value is what it resolves to.
    void eval(const std::string& js, const std::string& tag, bool wait = false);
    // Addresses the page is not to load ("*example.com*", "*.woff*"): a site's
    // scripts, pictures and adverts, when only its text is wanted. Empty: load everything.
    void block(const std::vector<std::string>& patterns);
    // Answer a Dialog.
    void dialog(bool accept, const std::string& text = "");
    // Answer a FileChooser.
    void set_file(int control, const std::string& path);

    // The newest picture of the page, if there is one since the last call.
    bool take_frame(std::shared_ptr<Picture>& out);
    std::vector<EngineEvent> take_events();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

}  // namespace zs::web
