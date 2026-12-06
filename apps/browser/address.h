// The address box's helpers (browser.cpp, G): which websites could finish
// what is being typed, and the keys that type the parts of an address that
// are slow to type on a small keyboard (https://, www., .com ...).
//
// No LVGL and no network, so it builds and is tested on any machine
// (tests/address_test.cpp). The suggestions come from the bookmarks, the
// pages visited (a site visited often comes first) and a built-in list of
// well-known sites, about 4 KB of read-only text, scanned once per key.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace zs::web {

constexpr size_t kMaxSites = 3;   // suggestions shown at once

// Up to `max` addresses that finish `typed`, best first. `bookmarks` and
// `history` are full URLs (history oldest first, as the browser keeps it).
//
// Website names, not words: "yo" offers youtube.com, "wiki" offers
// wikipedia.org, "bbc" bbc.co.uk and bbc.com. A name matches from its start
// or from the start of one of its parts ("news" -> news.ycombinator.com).
// Typed with a slash ("github.com/m"), whole pages from the bookmarks and the
// history are offered instead. What was typed before the name (https://,
// www.) is kept in front of each suggestion. Nothing is offered for a search
// (words with a space), a local file (/ or ~), or an empty box.
std::vector<std::string> site_suggestions(const std::string& typed, const std::vector<std::string>& bookmarks,
                                          const std::vector<std::string>& history, size_t max = kMaxSites);

// An edit of the address box: the new text and where the cursor goes (bytes).
struct Typed {
    std::string text;
    size_t cursor;
};

// https:// in front of the address; again, http://; again, neither.
Typed cycle_scheme(const std::string& text, size_t cursor);
// www. in front of the name (after any https://); again, takes it away.
Typed toggle_www(const std::string& text, size_t cursor);
// Types an ending (".com") at the cursor. Straight after another ending
// (".org", typed by hand or by a key), it replaces that one instead, so the
// keys can be pressed until the right one is there.
Typed type_ending(const std::string& text, size_t cursor, const std::string& ending);
// The ending after the one just before the cursor in kEndings (the first if
// there is none): what Ctrl + E types next.
std::string next_ending(const std::string& text, size_t cursor);

// The endings next_ending() goes through, most used first.
extern const char* const kEndings[];
extern const size_t kEndingCount;

}  // namespace zs::web
