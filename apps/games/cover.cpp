// See cover.h.
#include "apps/games/cover.h"

#include <algorithm>
#include <cctype>
#include <fstream>

#include "apps/games/image.h"

namespace zs::games {
namespace {

std::string lower_ext(const std::string& path) {
    size_t slash = path.find_last_of('/');
    size_t dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    std::string e = path.substr(dot + 1);
    for (auto& ch : e) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return e;
}

uint16_t pack(unsigned r, unsigned g, unsigned b) {
    return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

}  // namespace

std::string covers_dir(const std::string& games_dir, const std::string& system) {
    return games_dir + "/covers/" + system;
}

std::string find_cover(const std::string& dir, const std::string& game) {
    if (game.empty()) return "";
    for (const char* ext : {".png", ".jpg", ".jpeg", ".PNG", ".JPG", ".JPEG"}) {
        std::string p = dir + "/" + game + ext;
        if (std::ifstream(p).good()) return p;
    }
    return "";
}

std::string cover_file(const std::string& dir, const std::string& game) { return dir + "/" + game + ".png"; }

std::vector<std::string> thumb_repos(const std::string& system, const std::string& path) {
    std::string ext = lower_ext(path);
    if (system == "nes") {
        if (ext == "fds") return {"Nintendo_-_Family_Computer_Disk_System"};
        return {"Nintendo_-_Nintendo_Entertainment_System"};
    }
    // Many Game Boy Color games also play on a Game Boy, and are kept in
    // either folder: try the other console's art too.
    if (system == "gb") return {"Nintendo_-_Game_Boy", "Nintendo_-_Game_Boy_Color"};
    if (system == "gbc") return {"Nintendo_-_Game_Boy_Color", "Nintendo_-_Game_Boy"};
    if (system == "gba") return {"Nintendo_-_Game_Boy_Advance"};
    if (system == "snes") return {"Nintendo_-_Super_Nintendo_Entertainment_System"};
    if (system == "md") return {"Sega_-_Mega_Drive_-_Genesis"};
    if (system == "sms") {
        if (ext == "gg") return {"Sega_-_Game_Gear"};
        if (ext == "sg") return {"Sega_-_SG-1000"};
        return {"Sega_-_Master_System_-_Mark_III"};
    }
    if (system == "pce") return {"NEC_-_PC_Engine_-_TurboGrafx_16"};
    if (system == "a26") return {"Atari_-_2600"};
    if (system == "psx") return {"Sony_-_PlayStation"};
    if (system == "ws") {
        if (ext == "wsc") return {"Bandai_-_WonderSwan_Color"};
        return {"Bandai_-_WonderSwan", "Bandai_-_WonderSwan_Color"};
    }
    return {};
}

std::string thumb_name(const std::string& title) {
    std::string s = title;
    for (auto& ch : s)
        if (std::string("&*/:`<>?\\|").find(ch) != std::string::npos) ch = '_';
    return s;
}

std::vector<std::string> thumb_names(const std::string& title, bool m3u) {
    std::string base = thumb_name(title);
    std::vector<std::string> v;
    if (base.empty()) return v;
    v.push_back(base);
    if (base.find('(') == std::string::npos)
        for (const char* r : {" (World)", " (USA)", " (USA, Europe)", " (Europe)", " (Japan)"})
            v.push_back(base + r);
    if (m3u) {
        size_t n = v.size();
        for (size_t i = 0; i < n; ++i) v.push_back(v[i] + " (Disc 1)");
    }
    return v;
}

std::string url_escape(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char ch : s) {
        if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            out += char(ch);
        } else {
            out += '%';
            out += hex[ch >> 4];
            out += hex[ch & 15];
        }
    }
    return out;
}

std::string thumb_base(const std::string& repo) {
    return "https://raw.githubusercontent.com/libretro-thumbnails/" + repo + "/master/Named_Boxarts/";
}

std::vector<std::string> cover_urls(const std::string& system, const std::string& path) {
    std::vector<std::string> urls;
    std::string file = path.substr(path.find_last_of('/') + 1);
    size_t dot = file.find_last_of('.');
    std::string title = dot == std::string::npos || dot == 0 ? file : file.substr(0, dot);
    bool m3u = lower_ext(path) == "m3u";
    auto repos = thumb_repos(system, path);
    auto names = thumb_names(title, m3u);
    for (size_t r = 0; r < repos.size(); ++r)
        for (const std::string& n : names) {
            // The other console's art: the game's own name only.
            if (r > 0 && n != thumb_name(title) && n != thumb_name(title) + " (Disc 1)") continue;
            urls.push_back(thumb_base(repos[r]) + url_escape(n + ".png"));
        }
    return urls;
}

std::string thumb_link(const std::vector<uint8_t>& bytes) {
    if (bytes.empty() || bytes.size() > 512) return "";
    std::string s(bytes.begin(), bytes.end());
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    if (s.size() < 5 || s.compare(s.size() - 4, 4, ".png") != 0) return "";
    for (unsigned char ch : s)
        if (ch < 0x20 || ch == 0x7f || ch == '/' || ch == '\\') return "";
    if (s.find("..") != std::string::npos || s[0] == '.') return "";
    return s;
}

bool is_png(const std::vector<uint8_t>& bytes) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    return bytes.size() >= 8 && std::equal(sig, sig + 8, bytes.begin());
}

void fit_cover(const uint8_t* rgba, int sw, int sh, int bw, int bh, Cover& out) {
    out = Cover{};
    if (!rgba || sw <= 0 || sh <= 0 || bw <= 0 || bh <= 0) return;
    double s = std::min({double(bw) / sw, double(bh) / sh, 2.0});
    int w = std::max(1, int(sw * s + 0.5)), h = std::max(1, int(sh * s + 0.5));
    w = std::min(w, bw);
    h = std::min(h, bh);
    out.w = w;
    out.h = h;
    out.px.assign(size_t(w) * size_t(h), 0);
    for (int y = 0; y < h; ++y) {
        int ya = std::clamp(int(double(y) * sh / h), 0, sh - 1);
        int yb = std::clamp(int(double(y + 1) * sh / h), ya + 1, sh);
        for (int x = 0; x < w; ++x) {
            int xa = std::clamp(int(double(x) * sw / w), 0, sw - 1);
            int xb = std::clamp(int(double(x + 1) * sw / w), xa + 1, sw);
            // Each pixel on screen is the average of the ones it covers, over black.
            uint64_t r = 0, g = 0, b = 0, n = 0;
            for (int yy = ya; yy < yb; ++yy) {
                const uint8_t* p = rgba + (size_t(yy) * size_t(sw) + size_t(xa)) * 4;
                for (int xx = xa; xx < xb; ++xx, p += 4) {
                    r += uint64_t(p[0]) * p[3];
                    g += uint64_t(p[1]) * p[3];
                    b += uint64_t(p[2]) * p[3];
                    ++n;
                }
            }
            n *= 255;
            out.px[size_t(y) * size_t(w) + size_t(x)] = pack(unsigned(r / n), unsigned(g / n), unsigned(b / n));
        }
    }
}

bool load_cover(const std::string& path, int bw, int bh, Cover& out) {
    out = Cover{};
    std::vector<uint8_t> file;
    if (!read_bytes(path, file, size_t(32) << 20)) return false;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    std::string error;
    if (!decode_picture(file, w, h, rgba, error)) return false;
    fit_cover(rgba.data(), w, h, bw, bh, out);
    return !out.empty();
}

}  // namespace zs::games
