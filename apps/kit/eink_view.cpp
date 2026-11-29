#include "apps/kit/eink_view.h"

#include <cstdio>
#include <chrono>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace zs::kit {
namespace {

// Fetch a URL into memory with curl. Localhost only, a fixed URL from the
// caller (no user input), so the fixed argv is safe. Empty on any failure.
std::string http_get(const std::string& url) {
    std::string cmd = "curl -s --max-time 3 '" + url + "'";
    FILE* f = popen(cmd.c_str(), "r");
    if (!f) return {};
    std::string out;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    pclose(f);
    return out;
}

inline uint16_t gray565(uint8_t g) {
    return uint16_t(((g & 0xF8) << 8) | ((g & 0xFC) << 3) | (g >> 3));
}

// The LCD composition. Bjorn/Ragnar render one tall portrait e-paper frame
// (nominally 122x250) stacked as: title+badges, status, speech, then the
// character with its stats. That does not fit a 320x170 landscape screen
// upright, so we cut it into those regions and lay them out two columns wide:
//   left  : the character (top), the status line (below it)
//   right : title + badges (top), the speech (below it)
// Region boundaries are the panel's fixed divider rows, scaled by the actual
// frame height so an unusual render still lands about right.
constexpr int kOutW = 320, kOutH = 136;  // 320x150 content minus the 14px soft-key bar

// Copy rows [sy0,sy1) of an sw-wide grayscale source, scaled to dstW wide
// (nearest-neighbour, aspect kept), into dst at (dx,dy). Returns the drawn
// height. Clipped to the kOutW x kOutH frame.
int blit_region(uint16_t* dst, const uint8_t* src, int sw, int sh, int sy0, int sy1,
                int dx, int dy, int dstW) {
    if (sy0 < 0) sy0 = 0;
    if (sy1 > sh) sy1 = sh;
    int rh = sy1 - sy0;
    if (rh <= 0 || dstW <= 0) return 0;
    int dstH = int(double(rh) * dstW / sw + 0.5);
    for (int y = 0; y < dstH; ++y) {
        int oy = dy + y;
        if (oy < 0 || oy >= kOutH) continue;
        int sy = sy0 + int(double(y) * rh / dstH);
        if (sy >= sh) sy = sh - 1;
        const uint8_t* row = src + size_t(sy) * sw;
        for (int x = 0; x < dstW; ++x) {
            int ox = dx + x;
            if (ox < 0 || ox >= kOutW) continue;
            int sx = int(double(x) * sw / dstW);
            if (sx >= sw) sx = sw - 1;
            dst[size_t(oy) * kOutW + ox] = gray565(row[sx]);
        }
    }
    return dstH;
}

// Tile a source row band [sy0,sy1) (the e-paper's viking knot divider) across
// the full width as a top border. Returns the band height drawn.
int knot_border(uint16_t* dst, const uint8_t* src, int sw, int sh, int sy0, int sy1) {
    if (sy0 < 0) sy0 = 0;
    if (sy1 > sh) sy1 = sh;
    int bh = sy1 - sy0;
    if (bh <= 0) return 0;
    for (int y = 0; y < bh && y < kOutH; ++y) {
        const uint8_t* row = src + size_t(sy0 + y) * sw;
        for (int x = 0; x < kOutW; ++x)
            dst[size_t(y) * kOutW + x] = gray565(row[x % sw]);
    }
    return bh;
}

void hline(uint16_t* dst, int x0, int x1, int y) {
    if (y < 0 || y >= kOutH) return;
    for (int x = x0; x < x1 && x < kOutW; ++x)
        if (x >= 0) dst[size_t(y) * kOutW + x] = 0;
}
void vline(uint16_t* dst, int x, int y0, int y1) {
    if (x < 0 || x >= kOutW) return;
    for (int y = y0; y < y1 && y < kOutH; ++y)
        if (y >= 0) dst[size_t(y) * kOutW + x] = 0;
}

}  // namespace

void EinkView::start(const std::string& url) {
    stop();
    stop_ = false;
    had_frame_ = false;
    url_ = url;
    thread_ = std::thread([this] { run(); });
}

void EinkView::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::mutex> lock(mu_);
    frame_.clear();
    fw_ = fh_ = 0;
    fresh_ = false;
}

void EinkView::run() {
    while (!stop_) {
        std::string png = http_get(url_);
        if (!stop_ && !png.empty()) {
            int sw = 0, sh = 0, comp = 0;
            // One grayscale channel: the e-paper image is black on white.
            stbi_uc* px = stbi_load_from_memory(
                reinterpret_cast<const stbi_uc*>(png.data()), int(png.size()), &sw, &sh, &comp, 1);
            if (px && sw > 0 && sh > 0 && sw <= 2000 && sh <= 2000) {
                // Lay the portrait regions out across the landscape screen.
                std::vector<uint16_t> dst(size_t(kOutW) * kOutH, 0xFFFF);  // white
                auto ry = [&](int v) { return int(double(v) * sh / 250.0 + 0.5); };
                // Viking knot border along the top (the e-paper's own divider).
                int top = knot_border(dst.data(), px, sw, sh, ry(161), ry(170)) + 2;
                constexpr int kDiv = 145, kGap = 4;
                // Left column: the character, then the status line.
                int lw = kDiv - 6;
                int vh = blit_region(dst.data(), px, sw, sh, ry(171), ry(249), 2, top, lw);
                blit_region(dst.data(), px, sw, sh, ry(60), ry(87), 2, top + vh + kGap + 2, lw);
                // Right column: title + badges, then the speech.
                int rx = kDiv + 6, rw = kOutW - rx - 2;
                int bh = blit_region(dst.data(), px, sw, sh, ry(2), ry(59), rx, top, rw);
                blit_region(dst.data(), px, sw, sh, ry(88), ry(114), rx, top + bh + kGap + 4, rw);
                // Clean dividers: the column rule, the split under each top
                // panel, and a base line (the app's URL footer sits below it).
                vline(dst.data(), kDiv, top, kOutH);
                hline(dst.data(), 2, kDiv - 4, top + vh + 2);
                hline(dst.data(), rx, kOutW - 2, top + bh + 2);
                hline(dst.data(), 0, kOutW, kOutH - 1);
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    frame_.swap(dst);
                    fw_ = kOutW;
                    fh_ = kOutH;
                    fresh_ = true;
                }
                had_frame_ = true;
            }
            if (px) stbi_image_free(px);
        }
        // ~3 fps: the e-paper face animates slowly, and this is a 60 KB fetch.
        for (int i = 0; i < 30 && !stop_; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

bool EinkView::take_frame(std::vector<uint16_t>& out, int& w, int& h) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!fresh_) return false;
    out = frame_;
    w = fw_;
    h = fh_;
    fresh_ = false;
    return true;
}

}  // namespace zs::kit
