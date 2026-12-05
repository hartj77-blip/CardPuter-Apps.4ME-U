// Picture processing (develop.h). The camera's own image processor already
// did auto exposure and auto white balance; these are the adjustments a
// 2000s point-and-shoot put on top, done on YUV with tables.
#include "apps/camera/develop.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <cstring>
#include <ctime>

namespace zs::digicam {
namespace {

inline int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// An S-curve about mid grey: slope `amount` there, ends fixed, never folds back.
double smooth_contrast(double x, double amount) {
    double r = x - (amount - 1) * std::sin(2 * M_PI * x) / (2 * M_PI);
    return r < 0 ? 0 : r > 1 ? 1 : r;
}

}  // namespace

Developer::Developer(const Look& look) {
    // Exposure: thirds of a stop, in roughly linear light (gamma 2.2), with
    // a shoulder so highlights roll off instead of clipping.
    double ev = look.ev / 3.0, contrast = 1.0, lift = 0.0, fade = 0.0, fill = look.flash ? 0.45 : 0.0;
    double sat = 1.0;
    scene_ = look.scene;
    switch (look.scene) {
    case Scene::Auto: break;
    case Scene::Portrait: ev += 0.33; contrast = 0.88; sat = 0.9; cr_shift_ += 6; cb_shift_ -= 5; break;
    case Scene::Landscape: contrast = 1.2; sat = 1.4; cb_shift_ += 2; break;
    case Scene::Night: ev += 1.0; lift = 0.07; sat = 0.85; break;
    case Scene::Sports: contrast = 1.16; sat = 1.15; break;
    }
    double r = 1, g = 1, b = 1;
    switch (look.wb) {
    case Wb::Auto: break;
    case Wb::Daylight: r = 1.04; b = 0.95; break;
    case Wb::Cloudy: r = 1.10; b = 0.86; break;
    case Wb::Tungsten: r = 0.78; b = 1.30; break;
    case Wb::Fluorescent: r = 1.07; g = 0.94; b = 1.04; break;
    }
    switch (look.effect) {
    case Effect::Off: break;
    case Effect::Vivid: sat *= 1.45; contrast *= 1.12; break;
    case Effect::Neutral: sat *= 0.72; contrast *= 0.94; break;
    case Effect::Sepia: mono_ = true; cb_shift_ = -16; cr_shift_ = 13; contrast *= 1.04; break;
    case Effect::BW: mono_ = true; cb_shift_ = cr_shift_ = 0; contrast *= 1.08; break;
    case Effect::Retro: sat *= 0.7; fade = 0.09; r *= 1.05; g *= 1.02; b *= 0.88; break;
    }
    double gain = std::pow(2.0, ev);
    for (int i = 0; i < 256; ++i) {
        double x = i / 255.0;
        double lin = std::pow(x, 2.2) * gain;
        lin = lin / (1 + lin * 0.18) * 1.18;                    // shoulder (no change at 1.0)
        double y = std::pow(lin < 0 ? 0 : lin, 1 / 2.2);
        if (fill > 0) y = y + fill * (1 - y) * (1 - y) * std::sqrt(y < 0 ? 0 : y > 1 ? 1 : y);
        y = lift + (1 - lift) * (y > 1 ? 1 : y);
        y = smooth_contrast(y, contrast);
        y = fade + (1 - 2 * fade * 0.6) * y;
        tone_[i] = uint8_t(clamp255(int(std::lround(y * 255))));
    }
    sat_ = mono_ ? 0 : int(std::lround(sat * 256));
    double mult[3] = {r, g, b};
    for (int c = 0; c < 3; ++c)
        for (int v = 0; v < 256; ++v) gain_[c][v] = clamp255(int(std::lround(v * mult[c])));
}

inline void Developer::pixel(int y, int u, int v, uint8_t* out) const {
    int Y = tone_[y] << 16;
    int cb = (((u - 128) * sat_) >> 8) + cb_shift_, cr = (((v - 128) * sat_) >> 8) + cr_shift_;
    out[0] = uint8_t(gain_[0][clamp255((Y + 91881 * cr + 32768) >> 16)]);
    out[1] = uint8_t(gain_[1][clamp255((Y - 22554 * cb - 46802 * cr + 32768) >> 16)]);
    out[2] = uint8_t(gain_[2][clamp255((Y + 116130 * cb + 32768) >> 16)]);
}

void Developer::develop(const Yuv& s, double zoom, int ow, int oh, uint8_t* rgb, int stride) const {
    if (zoom < 1) zoom = 1;
    Crop cr = crop(s.w, s.h, zoom, ow, oh);
    double cw = cr.w, ch = cr.h, x0 = cr.x0, y0 = cr.y0;
    // 16.16 fixed point source positions of pixel centres.
    const int64_t sx = int64_t(cw / ow * 65536), sy = int64_t(ch / oh * 65536);
    const int64_t bx = int64_t((x0 + cw / ow / 2 - 0.5) * 65536), by = int64_t((y0 + ch / oh / 2 - 0.5) * 65536);
    const int cwid = s.w / 2, chgt = s.h / 2;
    for (int y = 0; y < oh; ++y) {
        int64_t fy = by + sy * y;
        if (fy < 0) fy = 0;
        int iy = int(fy >> 16), wy = int(fy & 0xffff) >> 8;
        int iy1 = iy + 1 < s.h ? iy + 1 : s.h - 1;
        const uint8_t* r0 = s.y + size_t(iy) * s.w;
        const uint8_t* r1 = s.y + size_t(iy1) * s.w;
        int cy = iy / 2 < chgt ? iy / 2 : chgt - 1;
        const uint8_t* ur = s.u + size_t(cy) * cwid;
        const uint8_t* vr = s.v + size_t(cy) * cwid;
        uint8_t* o = rgb + size_t(s.turned ? oh - 1 - y : y) * stride;
        for (int x = 0; x < ow; ++x) {
            int64_t fx = bx + sx * x;
            if (fx < 0) fx = 0;
            int ix = int(fx >> 16), wx = int(fx & 0xffff) >> 8;
            int ix1 = ix + 1 < s.w ? ix + 1 : s.w - 1;
            int top = r0[ix] * (256 - wx) + r0[ix1] * wx, bot = r1[ix] * (256 - wx) + r1[ix1] * wx;
            int Y = (top * (256 - wy) + bot * wy + 32768) >> 16;
            int cx = ix / 2 < cwid ? ix / 2 : cwid - 1;
            pixel(Y, ur[cx], vr[cx], o + (s.turned ? ow - 1 - x : x) * 3);
        }
    }
    finish(rgb, ow, oh, stride);
}

void Developer::preview(const Yuv& s, double zoom, int ow, int oh, uint16_t* out, int stride_px) const {
    if (zoom < 1) zoom = 1;
    Crop cr = crop(s.w, s.h, zoom, ow, oh);
    int cw = int(cr.w), ch = int(cr.h), x0 = int(cr.x0), y0 = int(cr.y0);
    std::vector<uint8_t> rgb(size_t(ow) * oh * 3);
    for (int y = 0; y < oh; ++y) {
        int sy = y0 + y * ch / oh;
        const uint8_t* yr = s.y + size_t(sy) * s.w;
        const uint8_t* ur = s.u + size_t(sy / 2) * (s.w / 2);
        const uint8_t* vr = s.v + size_t(sy / 2) * (s.w / 2);
        uint8_t* o = &rgb[size_t(s.turned ? oh - 1 - y : y) * ow * 3];
        for (int x = 0; x < ow; ++x) {
            int sx = x0 + x * cw / ow;
            pixel(yr[sx], ur[sx / 2], vr[sx / 2], o + (s.turned ? ow - 1 - x : x) * 3);
        }
    }
    finish(rgb.data(), ow, oh, ow * 3);
    for (int y = 0; y < oh; ++y) {
        const uint8_t* p = &rgb[size_t(y) * ow * 3];
        uint16_t* o = out + size_t(y) * stride_px;
        for (int x = 0; x < ow; ++x, p += 3) o[x] = uint16_t(((p[0] & 0xf8) << 8) | ((p[1] & 0xfc) << 3) | (p[2] >> 3));
    }
}

namespace {

// A box blur of radius r (each pixel the mean of a (2r+1)^2 square), in
// two running-sum passes: the same cost at any radius.
std::vector<uint8_t> box_blur(const uint8_t* src, int w, int h, int stride, int r) {
    std::vector<uint8_t> tmp(size_t(w) * h * 3), out(size_t(w) * h * 3);
    int n = 2 * r + 1;
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = src + size_t(y) * stride;
        uint8_t* t = &tmp[size_t(y) * w * 3];
        for (int c = 0; c < 3; ++c) {
            int sum = 0;
            for (int k = -r; k <= r; ++k) sum += row[std::clamp(k, 0, w - 1) * 3 + c];
            for (int x = 0; x < w; ++x) {
                t[x * 3 + c] = uint8_t(sum / n);
                sum += row[std::min(x + r + 1, w - 1) * 3 + c] - row[std::max(x - r, 0) * 3 + c];
            }
        }
    }
    for (int x = 0; x < w; ++x)
        for (int c = 0; c < 3; ++c) {
            auto at = [&](int y) { return int(tmp[(size_t(std::clamp(y, 0, h - 1)) * w + x) * 3 + c]); };
            int sum = 0;
            for (int k = -r; k <= r; ++k) sum += at(k);
            for (int y = 0; y < h; ++y) {
                out[(size_t(y) * w + x) * 3 + c] = uint8_t(sum / n);
                sum += at(y + r + 1) - at(y - r);
            }
        }
    return out;
}

}  // namespace

void Developer::finish(uint8_t* rgb, int w, int h, int stride) const {
    if (scene_ == Scene::Auto || w < 8 || h < 8) return;
    // Radii follow the picture's size, so the live view looks like the photo.
    int r = scene_ == Scene::Portrait ? std::max(2, w / 55) : scene_ == Scene::Night ? std::max(1, w / 400)
                                                                                    : std::max(1, w / 640);
    std::vector<uint8_t> blur = box_blur(rgb, w, h, stride, r);
    double amount = scene_ == Scene::Landscape ? 0.9 : scene_ == Scene::Sports ? 0.6 : 0;
    for (int y = 0; y < h; ++y) {
        uint8_t* o = rgb + size_t(y) * stride;
        const uint8_t* b = &blur[size_t(y) * w * 3];
        double dy = (y - h / 2.0) / (h / 2.0);
        for (int x = 0; x < w; ++x) {
            for (int c = 0; c < 3; ++c) {
                int v = o[x * 3 + c], bv = b[x * 3 + c];
                if (scene_ == Scene::Portrait) {
                    // Sharp in the middle, soft toward the edges: the
                    // background a portrait lens throws out of focus.
                    double dx = (x - w / 2.0) / (w / 2.0);
                    double d = std::sqrt(dx * dx * 0.8 + dy * dy * 1.2);
                    double m = std::clamp((d - 0.45) / 0.45, 0.0, 1.0);
                    m = m * m * (3 - 2 * m) * 0.95;
                    v = int(v + (bv - v) * m + 0.5);
                } else if (scene_ == Scene::Night) {
                    v = (v + bv + 1) / 2;   // half the grain
                } else {
                    v = int(v + (v - bv) * amount + 0.5);   // unsharp mask
                }
                o[x * 3 + c] = uint8_t(clamp255(v));
            }
        }
    }
}

Developer::Crop Developer::crop(int sw, int sh, double zoom, int ow, int oh) {
    if (zoom < 1) zoom = 1;
    double w = sw / zoom, h = sh / zoom;
    if (ow > 0 && oh > 0) {
        double want = double(ow) / oh;
        if (w / h > want) w = h * want;   // wider than the output: trim the sides
        else h = w / want;                // taller: trim top and bottom
    }
    return {(sw - w) / 2, (sh - h) / 2, w, h};
}

double Developer::brightness(const Yuv& s) {
    long sum = 0, n = 0;
    for (int y = s.h / 4; y < s.h * 3 / 4; y += 8)
        for (int x = s.w / 4; x < s.w * 3 / 4; x += 8) {
            sum += s.y[size_t(y) * s.w + x];
            ++n;
        }
    double mean = n ? double(sum) / n : 118;
    return std::log2((mean < 1 ? 1 : mean) / 118.0);
}

std::string stamp_text(long t, bool with_time) {
    std::time_t tt = t;
    std::tm lt{};
    localtime_r(&tt, &lt);
    char buf[32];
    std::strftime(buf, sizeof buf, with_time ? "'%y %m %d  %H:%M" : "'%y %m %d", &lt);
    return buf;
}

void stamp_date(uint8_t* rgb, int w, int h, int stride, long t, bool with_time) {
    // Segments: a top, b top right, c bottom right, d bottom, e bottom left, f top left, g middle.
    static const uint8_t kSeg[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    std::string text = stamp_text(t, with_time);
    int H = h / 20 < 10 ? 10 : h / 20, W = H * 11 / 20, T = H / 7 < 2 ? 2 : H / 7, gap = H / 4;
    auto width_of = [&](char c) { return c >= '0' && c <= '9' ? W + gap : c == ' ' ? W / 2 : T * 2 + gap; };
    int total = 0;
    for (char c : text) total += width_of(c);
    int x = w - total - H, y0 = h - H - H * 2 / 3;
    if (x < 0) x = 0;
    auto rect = [&](int rx, int ry, int rw, int rh, const uint8_t* col) {
        for (int yy = ry; yy < ry + rh; ++yy) {
            if (yy < 0 || yy >= h) continue;
            for (int xx = rx; xx < rx + rw; ++xx) {
                if (xx < 0 || xx >= w) continue;
                uint8_t* p = rgb + size_t(yy) * stride + xx * 3;
                p[0] = col[0];
                p[1] = col[1];
                p[2] = col[2];
            }
        }
    };
    static const uint8_t glow[3] = {150, 52, 0}, orange[3] = {255, 138, 28};
    for (int pass = 0; pass < 2; ++pass) {   // a darker halo first, then the digits
        int o = pass == 0 ? (T + 2) / 3 : 0;
        const uint8_t* col = pass == 0 ? glow : orange;
        int cx = x;
        for (char c : text) {
            if (c >= '0' && c <= '9') {
                uint8_t m = kSeg[c - '0'];
                int half = H / 2;
                if (m & 0x01) rect(cx + T - o, y0 - o, W - 2 * T + 2 * o, T + 2 * o, col);
                if (m & 0x02) rect(cx + W - T - o, y0 + T - o, T + 2 * o, half - T + 2 * o, col);
                if (m & 0x04) rect(cx + W - T - o, y0 + half - o, T + 2 * o, half - T + 2 * o, col);
                if (m & 0x08) rect(cx + T - o, y0 + H - T - o, W - 2 * T + 2 * o, T + 2 * o, col);
                if (m & 0x10) rect(cx - o, y0 + half - o, T + 2 * o, half - T + 2 * o, col);
                if (m & 0x20) rect(cx - o, y0 + T - o, T + 2 * o, half - T + 2 * o, col);
                if (m & 0x40) rect(cx + T - o, y0 + half - T / 2 - o, W - 2 * T + 2 * o, T + 2 * o, col);
            } else if (c == '\'') {
                rect(cx - o, y0 - o, T + 2 * o, H / 3 + 2 * o, col);
            } else if (c == ':') {
                rect(cx - o, y0 + H / 4 - o, T + 2 * o, T + 2 * o, col);
                rect(cx - o, y0 + H * 3 / 4 - T - o, T + 2 * o, T + 2 * o, col);
            }
            cx += width_of(c);
        }
    }
}

}  // namespace zs::digicam
