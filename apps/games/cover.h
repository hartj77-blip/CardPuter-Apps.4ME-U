// Covers: the box art beside a console's list of games.
//
// Your own pictures come first: ~/Games/covers/<console>/<game>.png (or
// .jpg), named like the game file without its extension. Get covers, in the
// menu, downloads the missing ones from libretro-thumbnails, the box art
// RetroArch shows (github.com/libretro-thumbnails, one repository a console,
// one PNG a game, named as the No-Intro and Redump databases name the game).
// So a game file named that way ("Tetris (World) (Rev 1).gb") finds its
// cover; a renamed one may not.
//
// No LVGL in here, so it is unit tested on any machine (tests/cover_test.cpp).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zs::games {

// ~/Games/covers/<system> (system: the systems.h id, "gb", "nes"...).
std::string covers_dir(const std::string& games_dir, const std::string& system);

// A game's own cover in dir: "<game>.png", ".jpg" or ".jpeg". "" if none.
std::string find_cover(const std::string& dir, const std::string& game);

// Where a downloaded cover is kept: "<dir>/<game>.png".
std::string cover_file(const std::string& dir, const std::string& game);

// The libretro-thumbnails repositories for a game, best first: from its
// console, and for some consoles its file's extension (a .gg in the sms
// folder is a Game Gear game). Empty for a console it has none for.
std::vector<std::string> thumb_repos(const std::string& system, const std::string& path);

// A game's name as libretro-thumbnails spells its file: & * / : ` < > ? \ |
// are each "_" there, as in RetroArch.
std::string thumb_name(const std::string& title);

// The names to try for a game, best first: its own, then, for a name with
// no "(...)" tags, the common regions ("Tetris" -> "Tetris (World)"...),
// and for a game on several discs (an .m3u) its first disc.
std::vector<std::string> thumb_names(const std::string& title, bool m3u);

// Percent-encode a name for a URL path: everything but A-Z a-z 0-9 - _ . ~
std::string url_escape(const std::string& s);

// The folder of a repository's box art, ending in "/".
std::string thumb_base(const std::string& repo);

// The URLs to try for a game, best first.
std::vector<std::string> cover_urls(const std::string& system, const std::string& path);

// libretro-thumbnails links some names to another's picture (a game on
// several discs, a re-release): GitHub then serves the link itself, a line
// of text with the other file's name. The name it points to ("Final Fantasy
// VII (USA).png"), or "" if the bytes aren't such a link. Only a plain name
// in the same folder is taken.
std::string thumb_link(const std::vector<uint8_t>& bytes);

// Is this a PNG file (its first 8 bytes)?
bool is_png(const std::vector<uint8_t>& bytes);

// A cover, scaled to fit a box and keep its shape, in RGB565.
struct Cover {
    int w = 0, h = 0;
    std::vector<uint16_t> px;
    bool empty() const { return px.empty(); }
};

// Scale RGBA pixels (sw x sh) to fit inside bw x bh, keeping the shape
// (never cropped, never bigger than the picture's own size times 2), over
// black where see-through.
void fit_cover(const uint8_t* rgba, int sw, int sh, int bw, int bh, Cover& out);

// Read a cover file (PNG or JPEG) and fit it to bw x bh. False if it
// can't be read.
bool load_cover(const std::string& path, int bw, int bh, Cover& out);

}  // namespace zs::games
