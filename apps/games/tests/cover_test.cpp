// Covers (cover.h): the names and addresses libretro-thumbnails has them
// under, a link to another name's picture, finding your own, and fitting
// one into the box beside the list. cmake ... && ctest, or run cover_test.
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "apps/games/cover.h"

using namespace zs::games;

static int failures = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                \
        }                                                              \
    } while (0)

// A minimal PNG writer (RGBA, uncompressed deflate), to make test pictures.
static uint32_t crc(const std::vector<uint8_t>& d, size_t from) {
    uint32_t c = 0xffffffffu;
    for (size_t i = from; i < d.size(); ++i) {
        c ^= d[i];
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}
static void be32(std::vector<uint8_t>& d, uint32_t v) {
    for (int i = 3; i >= 0; --i) d.push_back(uint8_t(v >> (8 * i)));
}
static void chunk(std::vector<uint8_t>& f, const char* type, const std::vector<uint8_t>& data) {
    be32(f, uint32_t(data.size()));
    size_t at = f.size();
    f.insert(f.end(), type, type + 4);
    f.insert(f.end(), data.begin(), data.end());
    be32(f, crc(f, at));
}
static bool write_png(const std::string& path, int w, int h, const std::vector<uint8_t>& rgba) {
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);   // no filter
        raw.insert(raw.end(), rgba.begin() + y * w * 4, rgba.begin() + (y + 1) * w * 4);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) a = (a + v) % 65521, b = (b + a) % 65521;
    for (size_t i = 0; i < raw.size() || i == 0; i += 65535) {
        size_t n = std::min<size_t>(65535, raw.size() - i);
        z.push_back(i + n >= raw.size() ? 1 : 0);
        z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8)), z.push_back(uint8_t(~n)), z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + long(i), raw.begin() + long(i + n));
    }
    be32(z, (b << 16) | a);
    std::vector<uint8_t> ihdr;
    be32(ihdr, uint32_t(w)), be32(ihdr, uint32_t(h));
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});
    std::vector<uint8_t> f = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    chunk(f, "IHDR", ihdr);
    chunk(f, "IDAT", z);
    chunk(f, "IEND", {});
    FILE* out = std::fopen(path.c_str(), "wb");
    if (!out) return false;
    bool ok = std::fwrite(f.data(), 1, f.size(), out) == f.size();
    return std::fclose(out) == 0 && ok;
}

static std::vector<uint8_t> bytes(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

static const std::string kRaw = "https://raw.githubusercontent.com/libretro-thumbnails/";

static void name_tests() {
    // RetroArch's replacements: & * / : ` < > ? \ | are "_".
    CHECK(thumb_name("Pokemon - Red Version (USA, Europe) (SGB Enhanced)") ==
          "Pokemon - Red Version (USA, Europe) (SGB Enhanced)");
    CHECK(thumb_name("Mario & Luigi: Superstar Saga (USA)") == "Mario _ Luigi_ Superstar Saga (USA)");
    CHECK(thumb_name("a*b/c`d<e>f?g\\h|i") == "a_b_c_d_e_f_g_h_i");

    // A name with its tags: only itself. Without: the common regions too.
    CHECK(thumb_names("Tetris (World) (Rev 1)", false) == std::vector<std::string>{"Tetris (World) (Rev 1)"});
    auto t = thumb_names("Tetris", false);
    CHECK(t.size() == 6 && t[0] == "Tetris" && t[1] == "Tetris (World)" && t[2] == "Tetris (USA)");
    // Several discs: the first disc's name after the game's own.
    auto ff = thumb_names("Final Fantasy VII (USA)", true);
    CHECK(ff == (std::vector<std::string>{"Final Fantasy VII (USA)", "Final Fantasy VII (USA) (Disc 1)"}));
    CHECK(thumb_names("", false).empty());

    CHECK(url_escape("Tetris (World) (Rev 1).png") == "Tetris%20%28World%29%20%28Rev%201%29.png");
    CHECK(url_escape("Girl's Garden, #1+%") == "Girl%27s%20Garden%2C%20%231%2B%25");
    CHECK(url_escape("\xc3\xa9") == "%C3%A9");   // UTF-8 bytes each

    // The console's repository, and by extension where one folder has several.
    CHECK(thumb_repos("nes", "/g/nes/Zelda.nes")[0] == "Nintendo_-_Nintendo_Entertainment_System");
    CHECK(thumb_repos("nes", "/g/nes/Zelda.FDS")[0] == "Nintendo_-_Family_Computer_Disk_System");
    CHECK(thumb_repos("sms", "/g/sms/Sonic.gg")[0] == "Sega_-_Game_Gear");
    CHECK(thumb_repos("sms", "/g/sms/Girl.sg")[0] == "Sega_-_SG-1000");
    CHECK(thumb_repos("sms", "/g/sms/Alex.sms")[0] == "Sega_-_Master_System_-_Mark_III");
    CHECK(thumb_repos("ws", "/g/ws/FF.wsc")[0] == "Bandai_-_WonderSwan_Color");
    CHECK(thumb_repos("gb", "/g/gb/x.gb").size() == 2);   // Game Boy Color's art too
    CHECK(thumb_repos("md", "") == std::vector<std::string>{"Sega_-_Mega_Drive_-_Genesis"});
    CHECK(thumb_repos("test", "/g/test/a.zstest").empty());
    CHECK(thumb_repos("nope", "").empty());

    // Each console's repository is one libretro-thumbnails has.
    for (const char* sys : {"nes", "gb", "gbc", "gba", "snes", "md", "sms", "pce", "a26", "psx", "ws"})
        CHECK(!thumb_repos(sys, "").empty());

    auto u = cover_urls("gba", "/home/pi/Games/gba/Metroid Fusion (USA).gba");
    CHECK(u.size() == 1);
    CHECK(u[0] == kRaw + "Nintendo_-_Game_Boy_Advance/master/Named_Boxarts/Metroid%20Fusion%20%28USA%29.png");
    // Game Boy: its own repository with every name first, then Game Boy Color's with its own name only.
    auto g = cover_urls("gb", "/g/gb/Tetris.gb");
    CHECK(g.size() == 7);
    CHECK(g[0] == kRaw + "Nintendo_-_Game_Boy/master/Named_Boxarts/Tetris.png");
    CHECK(g[1] == kRaw + "Nintendo_-_Game_Boy/master/Named_Boxarts/Tetris%20%28World%29.png");
    CHECK(g[6] == kRaw + "Nintendo_-_Game_Boy_Color/master/Named_Boxarts/Tetris.png");
    auto p = cover_urls("psx", "/g/psx/Final Fantasy VII (USA).m3u");
    CHECK(p.size() == 2 && p[1] == kRaw + "Sony_-_PlayStation/master/Named_Boxarts/"
                                          "Final%20Fantasy%20VII%20%28USA%29%20%28Disc%201%29.png");
    CHECK(cover_urls("test", "/g/test/a.zstest").empty());
    CHECK(thumb_base("Atari_-_2600") == kRaw + "Atari_-_2600/master/Named_Boxarts/");
}

static void link_tests() {
    // What GitHub serves for a link in the repository: the other file's name.
    CHECK(thumb_link(bytes("Final Fantasy VII (USA).png")) == "Final Fantasy VII (USA).png");
    CHECK(thumb_link(bytes("Pokemon - Crystal Version (USA, Europe).png\n")) ==
          "Pokemon - Crystal Version (USA, Europe).png");
    // Not a link: GitHub's "404: Not Found", a path out of the folder, a PNG.
    CHECK(thumb_link(bytes("404: Not Found")).empty());
    CHECK(thumb_link(bytes("../../etc/passwd.png")).empty());
    CHECK(thumb_link(bytes("sub/dir.png")).empty());
    CHECK(thumb_link(bytes(".png")).empty());
    CHECK(thumb_link(bytes("a\nb.png")).empty());
    CHECK(thumb_link(bytes(std::string(600, 'a') + ".png")).empty());
    CHECK(thumb_link({}).empty());
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0};
    CHECK(is_png(png));
    CHECK(thumb_link(png).empty());
    CHECK(!is_png(bytes("Final Fantasy VII (USA).png")));
    CHECK(!is_png({}));
}

static void fit_tests() {
    // A tall cover (2:3) in a 108 x 126 box: the box's height, its own shape.
    std::vector<uint8_t> red(200 * 300 * 4);
    for (size_t i = 0; i < red.size(); i += 4) red[i] = 255, red[i + 1] = 0, red[i + 2] = 0, red[i + 3] = 255;
    Cover c;
    fit_cover(red.data(), 200, 300, 108, 126, c);
    CHECK(c.h == 126 && c.w == 84);
    CHECK(c.px.size() == size_t(c.w * c.h));
    CHECK(c.px[0] == 0xF800 && c.px.back() == 0xF800);
    // A wide one: the box's width.
    fit_cover(red.data(), 300, 200, 108, 126, c);
    CHECK(c.w == 108 && c.h == 72);
    // A tiny one is made at most twice as big, not blown up to the box.
    fit_cover(red.data(), 20, 30, 108, 126, c);
    CHECK(c.w == 40 && c.h == 60);
    // See-through is black.
    std::vector<uint8_t> clear(4 * 4 * 4, 0);
    fit_cover(clear.data(), 4, 4, 8, 8, c);
    CHECK(!c.empty() && c.px[0] == 0);
    fit_cover(nullptr, 0, 0, 108, 126, c);
    CHECK(c.empty());
}

static void file_tests() {
    char dir[] = "/tmp/cover_test.XXXXXX";
    if (!mkdtemp(dir)) {
        CHECK(false);
        return;
    }
    std::string d = dir;
    CHECK(covers_dir("/home/pi/Games", "gb") == "/home/pi/Games/covers/gb");
    CHECK(cover_file(d, "Tetris (World)") == d + "/Tetris (World).png");
    CHECK(find_cover(d, "Tetris (World)").empty());
    std::vector<uint8_t> px(30 * 40 * 4, 255);
    CHECK(write_png(d + "/Tetris (World).png", 30, 40, px));
    CHECK(find_cover(d, "Tetris (World)") == d + "/Tetris (World).png");
    CHECK(find_cover(d, "Tetris").empty());
    CHECK(find_cover(d, "").empty());
    Cover c;
    CHECK(load_cover(d + "/Tetris (World).png", 108, 126, c));
    CHECK(c.w == 60 && c.h == 80 && c.px[0] == 0xFFFF);
    // Not a picture, or no file: nothing.
    FILE* f = std::fopen((d + "/Bad.jpg").c_str(), "wb");
    if (f) {
        std::fputs("not a picture", f);
        std::fclose(f);
    }
    CHECK(find_cover(d, "Bad") == d + "/Bad.jpg");
    CHECK(!load_cover(d + "/Bad.jpg", 108, 126, c) && c.empty());
    CHECK(!load_cover(d + "/None.png", 108, 126, c));
    if (std::system(("rm -rf '" + d + "'").c_str()) != 0) std::printf("(could not remove %s)\n", dir);
}

int main() {
    name_tests();
    link_tests();
    fit_tests();
    file_tests();
    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("cover_test: ok\n");
    return 0;
}
