// The address box's suggestions and its typing keys (address.h), without a
// screen. cmake ... && ctest, or run browser_address_test.
#include <cstdio>
#include <string>
#include <vector>

#include "apps/browser/address.h"

using namespace zs::web;
using List = std::vector<std::string>;

static int failures = 0;
static std::string show(const std::string& s) { return "\"" + s + "\""; }
static std::string show(size_t v) { return std::to_string(v); }
static std::string show(const List& l) {
    std::string s = "{";
    for (auto& e : l) s += (s.size() > 1 ? ", " : "") + show(e);
    return s + "}";
}
#define CHECK_EQ(a, b)                                                                                   \
    do {                                                                                                 \
        auto _a = (a);                                                                                   \
        decltype(_a) _b = (b);                                                                           \
        if (!(_a == _b)) {                                                                               \
            std::printf("FAIL %s:%d  %s\n   got: %s\n  want: %s\n", __FILE__, __LINE__, #a,              \
                        show(_a).c_str(), show(_b).c_str());                                             \
            ++failures;                                                                                  \
        }                                                                                                \
    } while (0)

static List sites(const std::string& typed, const List& bookmarks = {}, const List& history = {}) {
    return site_suggestions(typed, bookmarks, history);
}

int main() {
    // ---- website names, not words
    CHECK_EQ(sites("yo"), (List{"youtube.com"}));
    // google.com from its start first, then the names with "goo" further in
    CHECK_EQ(sites("goo"), (List{"google.com", "mail.google.com", "maps.google.com"}));
    CHECK_EQ(sites("go").size(), size_t(3));
    CHECK_EQ(sites("go")[0], "google.com");
    CHECK_EQ(sites("wiki"), (List{"wikipedia.org", "wikimedia.org", "wikihow.com"}));
    CHECK_EQ(sites("bbc"), (List{"bbc.co.uk", "bbc.com"}));
    // from the start of a later part of the name
    CHECK_EQ(sites("ycomb"), (List{"news.ycombinator.com"}));
    CHECK_EQ(sites("YOU"), (List{"youtube.com"}));
    // what is typed in front stays in front
    CHECK_EQ(sites("https://yo"), (List{"https://youtube.com"}));
    CHECK_EQ(sites("www.yo"), (List{"www.youtube.com"}));
    CHECK_EQ(sites("http://www.yo"), (List{"http://www.youtube.com"}));
    // a name that is already whole offers only longer ones
    CHECK_EQ(sites("youtube.com"), List{});
    CHECK_EQ(sites("github.co"), (List{"github.com"}));
    // nothing for searches, files, other schemes, an empty box
    CHECK_EQ(sites(""), List{});
    CHECK_EQ(sites("   "), List{});
    CHECK_EQ(sites("cheap fl"), List{});
    CHECK_EQ(sites("/home"), List{});
    CHECK_EQ(sites("~/No"), List{});
    CHECK_EQ(sites("file:///ho"), List{});
    CHECK_EQ(sites("https://"), List{});
    CHECK_EQ(sites("zzqx"), List{});

    // ---- the owner's own sites come first
    {
        List history = {"https://old.example.org/a", "https://yoursite.net/1", "https://yoursite.net/2",
                        "https://www.yoga.com/"};
        // visited sites before the built-in ones; the most pages visited first
        CHECK_EQ(sites("yo", {}, history), (List{"yoursite.net", "yoga.com", "youtube.com"}));
        // a bookmark before both
        CHECK_EQ(sites("yo", {"https://yoyo.dev/page#top"}, history),
                 (List{"yoyo.dev", "yoursite.net", "yoga.com"}));
        // but a name from its start before one matched in the middle
        CHECK_EQ(sites("ex", {}, history)[0], "expedia.com");
        CHECK_EQ(sites("examp", {}, history), (List{"old.example.org"}));
        // about:home and localhost are no sites to offer
        CHECK_EQ(sites("ab", {}, {"about:home", "http://localhost:8080/"})[0], "abcnews.go.com");
    }

    // ---- with a slash: whole pages, bookmarks then the newest visited
    {
        List bookmarks = {"https://github.com/me/notes"};
        List history = {"https://github.com/me/old", "https://github.com/me/new", "https://gitlab.com/me/x"};
        CHECK_EQ(sites("github.com/me/", bookmarks, history),
                 (List{"github.com/me/notes", "github.com/me/new", "github.com/me/old"}));
        CHECK_EQ(sites("https://github.com/me/o", bookmarks, history), (List{"https://github.com/me/old"}));
        CHECK_EQ(sites("github.com/x", bookmarks, history), List{});
    }

    // ---- https:// and www.
    {
        Typed t = cycle_scheme("example.com", 7);
        CHECK_EQ(t.text, "https://example.com");
        CHECK_EQ(t.cursor, size_t(15));
        t = cycle_scheme(t.text, t.cursor);
        CHECK_EQ(t.text, "http://example.com");
        CHECK_EQ(t.cursor, size_t(14));
        t = cycle_scheme(t.text, t.cursor);
        CHECK_EQ(t.text, "example.com");
        CHECK_EQ(t.cursor, size_t(7));
        CHECK_EQ(cycle_scheme("", 0).text, "https://");
        CHECK_EQ(cycle_scheme("", 0).cursor, size_t(8));
        CHECK_EQ(cycle_scheme("file:///x", 3).text, "file:///x");

        t = toggle_www("https://example.com", 19);
        CHECK_EQ(t.text, "https://www.example.com");
        CHECK_EQ(t.cursor, size_t(23));
        t = toggle_www(t.text, t.cursor);
        CHECK_EQ(t.text, "https://example.com");
        CHECK_EQ(t.cursor, size_t(19));
        CHECK_EQ(toggle_www("", 0).text, "www.");
        CHECK_EQ(toggle_www("", 0).cursor, size_t(4));
        CHECK_EQ(toggle_www("WWW.x.com", 2).text, "x.com");
        CHECK_EQ(toggle_www("WWW.x.com", 2).cursor, size_t(0));
    }

    // ---- endings
    {
        Typed t = type_ending("google", 6, ".com");
        CHECK_EQ(t.text, "google.com");
        CHECK_EQ(t.cursor, size_t(10));
        // pressed again, or another one: it replaces the ending, never doubles it
        CHECK_EQ(type_ending("google.com", 10, ".com").text, "google.com");
        CHECK_EQ(type_ending("google.com", 10, ".org").text, "google.org");
        CHECK_EQ(type_ending("bbc.co.uk", 9, ".com").text, "bbc.com");
        CHECK_EQ(type_ending("google.", 7, ".com").text, "google.com");
        // at the cursor, the rest stays after it
        t = type_ending("example/page", 7, ".org");
        CHECK_EQ(t.text, "example.org/page");
        CHECK_EQ(t.cursor, size_t(11));
        // Ctrl + E goes through them all, round to the first
        CHECK_EQ(next_ending("google", 6), ".com");
        CHECK_EQ(next_ending("google.com", 10), ".org");
        CHECK_EQ(next_ending("google.org", 10), ".net");
        CHECK_EQ(next_ending("google.net", 10), ".co.uk");
        CHECK_EQ(next_ending("google.co.uk", 12), ".io");
        std::string last = std::string("x") + kEndings[kEndingCount - 1];
        CHECK_EQ(next_ending(last, last.size()), ".com");
        // a name that is only an ending is no ending ("com" alone)
        CHECK_EQ(type_ending(".com", 4, ".org").text, ".com.org");
    }

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("browser_address_test: all passed\n");
    return 0;
}
