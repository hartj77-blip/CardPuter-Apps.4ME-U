// EinkView: mirror a headless app's e-paper render onto the Cardputer LCD.
//
// Bjorn and Ragnar are written for a 2.13" e-paper HAT. Headless on ZeroOS
// there is no panel, but each still renders its frame and its web server
// serves it as a PNG (http://127.0.0.1:8000/web/screen.png). This fetches
// that PNG on a background thread, turns the portrait e-paper image the long
// way round to fit the landscape LCD, and hands the app RGB565 frames to blit
// (the app owns the lv_image, as LVGL is single-threaded).
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace zs::kit {

class EinkView {
public:
    ~EinkView() { stop(); }

    // Begin fetching `url` (a PNG) every ~300 ms on a background thread.
    void start(const std::string& url);
    // Stop fetching and join the thread (safe to call more than once).
    void stop();

    // If a newer frame has arrived since the last call, copy it out as RGB565
    // (w*h uint16_t, row-major) and return true; otherwise return false.
    bool take_frame(std::vector<uint16_t>& out, int& w, int& h);

    // Whether a frame has ever been fetched (for a "connecting..." hint).
    bool had_frame() const { return had_frame_.load(); }

private:
    void run();

    std::thread thread_;
    std::mutex mu_;
    std::vector<uint16_t> frame_;
    int fw_ = 0, fh_ = 0;
    bool fresh_ = false;
    std::atomic<bool> stop_{false};
    std::atomic<bool> had_frame_{false};
    std::string url_;
};

}  // namespace zs::kit
