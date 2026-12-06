#include "apps/browser/address.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>

namespace zs::web {

const char* const kEndings[] = {".com", ".org", ".net", ".co.uk", ".io", ".gov", ".edu", ".uk",
                                ".de", ".ca", ".com.au", ".info", ".tv", ".me"};
const size_t kEndingCount = sizeof kEndings / sizeof kEndings[0];

namespace {

// Well-known sites, most visited first (roughly: the big ones, then news,
// shopping, reference, and sites that suit a small screen and its owner:
// text-only news, makers' sites). Space separated, no www.
const char kSites[] =
    "google.com youtube.com wikipedia.org reddit.com amazon.com facebook.com instagram.com x.com twitter.com "
    "github.com duckduckgo.com bing.com yahoo.com whatsapp.com tiktok.com linkedin.com netflix.com twitch.tv "
    "ebay.com microsoft.com apple.com live.com outlook.com office.com mail.google.com maps.google.com "
    "drive.google.com docs.google.com news.google.com gmail.com icloud.com proton.me spotify.com discord.com "
    "pinterest.com imdb.com stackoverflow.com news.ycombinator.com bbc.co.uk bbc.com cnn.com nytimes.com "
    "theguardian.com reuters.com apnews.com npr.org text.npr.org lite.cnn.com washingtonpost.com wsj.com "
    "bloomberg.com forbes.com cnbc.com foxnews.com nbcnews.com abcnews.go.com usatoday.com news.sky.com "
    "independent.co.uk dailymail.co.uk aljazeera.com economist.com arstechnica.com theverge.com wired.com "
    "techcrunch.com engadget.com slashdot.org lobste.rs hackaday.com weather.com weather.gov metoffice.gov.uk "
    "accuweather.com wttr.in espn.com skysports.com paypal.com amazon.co.uk ebay.co.uk "
    "etsy.com walmart.com target.com bestbuy.com aliexpress.com temu.com ikea.com booking.com airbnb.com "
    "tripadvisor.com expedia.com yelp.com craigslist.org zillow.com indeed.com quora.com medium.com "
    "substack.com wordpress.com tumblr.com bsky.app mastodon.social archive.org web.archive.org "
    "gutenberg.org wiktionary.org wikimedia.org wikihow.com britannica.com dictionary.com merriam-webster.com "
    "translate.google.com openstreetmap.org dropbox.com zoom.us slack.com notion.so trello.com "
    "mozilla.org python.org docs.python.org developer.mozilla.org gitlab.com codeberg.org "
    "npmjs.com pypi.org crates.io kernel.org debian.org ubuntu.com archlinux.org raspberrypi.com "
    "forums.raspberrypi.com m5stack.com docs.m5stack.com arduino.cc adafruit.com learn.adafruit.com "
    "sparkfun.com thingiverse.com printables.com instructables.com hackster.io xkcd.com "
    "store.steampowered.com steamcommunity.com epicgames.com roblox.com minecraft.net chess.com lichess.org "
    "gov.uk nhs.uk usa.gov irs.gov usps.com ups.com fedex.com royalmail.com nasa.gov "
    "khanacademy.org coursera.org duolingo.com w3schools.com";

std::string lower(std::string s) {
    for (auto& ch : s) ch = char(std::tolower((unsigned char)ch));
    return s;
}

bool starts_with_ci(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && lower(s.substr(0, p.size())) == p;
}

bool ends_with_ci(const std::string& s, const std::string& e) {
    return s.size() >= e.size() && lower(s.substr(s.size() - e.size())) == e;
}

// An address as it is offered: no scheme, no www., no fragment, no lone "/" at the end.
std::string canonical(const std::string& url) {
    std::string s = url;
    size_t h = s.find('#');
    if (h != std::string::npos) s.erase(h);
    size_t c = s.find("://");
    if (c != std::string::npos) s.erase(0, c + 3);
    if (starts_with_ci(s, "www.")) s.erase(0, 4);
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

std::string host_of(const std::string& canon) { return canon.substr(0, canon.find('/')); }

// Does `cand` finish `q` (both lower case)? 0: from its start, 1: from the
// start of a later part of its name ("wiki" in en.wikipedia.org), -1: no.
int match(const std::string& cand, const std::string& q) {
    if (cand.size() <= q.size()) return -1;   // nothing left to type
    if (cand.compare(0, q.size(), q) == 0) return 0;
    if (q.find('.') != std::string::npos || q.find('/') != std::string::npos) return -1;
    size_t end = cand.find('/');
    if (end == std::string::npos) end = cand.size();
    for (size_t i = cand.find('.'); i != std::string::npos && i < end; i = cand.find('.', i + 1))
        if (cand.compare(i + 1, q.size(), q) == 0 && i + 1 + q.size() < end) return 1;
    return -1;
}

// The ending just before the cursor, longest first ("" if none).
std::string ending_before(const std::string& text, size_t cursor) {
    std::string before = text.substr(0, std::min(cursor, text.size())), best;
    for (size_t i = 0; i < kEndingCount; ++i) {
        std::string e = kEndings[i];
        if (e.size() > best.size() && before.size() > e.size() && ends_with_ci(before, e)) best = e;
    }
    return best;
}

size_t scheme_end(const std::string& text) {
    size_t c = text.find("://");
    return c == std::string::npos ? 0 : c + 3;
}

}  // namespace

std::vector<std::string> site_suggestions(const std::string& typed, const std::vector<std::string>& bookmarks,
                                          const std::vector<std::string>& history, size_t max) {
    std::vector<std::string> out;
    std::string t = typed;
    t.erase(0, t.find_first_not_of(' '));
    if (t.empty() || t.find(' ') != std::string::npos || t[0] == '/' || t[0] == '~' || max == 0) return out;

    // What stays in front: "https://", "www.", both or neither.
    std::string front;
    size_t se = scheme_end(t);
    if (se) {
        std::string scheme = lower(t.substr(0, se));
        if (scheme != "http://" && scheme != "https://") return out;   // file://, about: ...
        front = t.substr(0, se);
        t.erase(0, se);
    }
    if (starts_with_ci(t, "www.")) {
        front += t.substr(0, 4);
        t.erase(0, 4);
    }
    if (t.empty()) return out;
    std::string q = lower(t);
    bool pages = q.find('/') != std::string::npos;

    struct Cand {
        int kind, group;
        size_t order;
        std::string text;
    };
    std::vector<Cand> cands;
    std::map<std::string, size_t> seen;   // lower-case address -> its place in cands
    auto offer = [&](const std::string& text, int group, size_t order) {
        std::string l = lower(text);
        int kind = pages ? (l.size() > q.size() && l.compare(0, q.size(), q) == 0 ? 0 : -1) : match(l, q);
        if (kind < 0) return;
        auto it = seen.find(l);
        if (it != seen.end()) {   // offered already: keep its better place
            Cand& c = cands[it->second];
            if (std::make_pair(kind, group) < std::make_pair(c.kind, c.group)) c = {kind, group, order, text};
            return;
        }
        seen[l] = cands.size();
        cands.push_back({kind, group, order, text});
    };

    if (pages) {
        // Whole pages: bookmarks, then the pages visited, newest first.
        for (size_t i = 0; i < bookmarks.size(); ++i) offer(canonical(bookmarks[i]), 0, i);
        for (size_t i = history.size(); i-- > 0;) offer(canonical(history[i]), 1, history.size() - 1 - i);
    } else {
        for (size_t i = 0; i < bookmarks.size(); ++i) offer(host_of(canonical(bookmarks[i])), 0, i);
        // Sites visited: the one with the most pages visited first, then the newest.
        std::map<std::string, std::pair<size_t, size_t>> visits;   // host -> (pages, newest)
        for (size_t i = 0; i < history.size(); ++i) {
            std::string h = host_of(canonical(history[i]));
            if (h.empty() || h.find('.') == std::string::npos) continue;   // localhost, about:home
            auto& v = visits[h];
            ++v.first;
            v.second = i;
        }
        std::vector<std::pair<std::string, std::pair<size_t, size_t>>> sites(visits.begin(), visits.end());
        std::sort(sites.begin(), sites.end(), [](auto& a, auto& b) {
            return a.second.first != b.second.first ? a.second.first > b.second.first : a.second.second > b.second.second;
        });
        for (size_t i = 0; i < sites.size(); ++i) offer(sites[i].first, 1, i);
        size_t n = 0;
        for (const char* p = kSites; *p;) {
            const char* e = std::strchr(p, ' ');
            if (!e) e = p + std::strlen(p);
            offer(std::string(p, e), 2, n++);
            p = *e ? e + 1 : e;
        }
    }
    std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        if (a.kind != b.kind) return a.kind < b.kind;
        if (a.group != b.group) return a.group < b.group;
        return a.order < b.order;
    });
    for (auto& c : cands) {
        if (out.size() >= max) break;
        out.push_back(front + c.text);
    }
    return out;
}

Typed cycle_scheme(const std::string& text, size_t cursor) {
    cursor = std::min(cursor, text.size());
    if (starts_with_ci(text, "https://"))
        return {"http://" + text.substr(8), cursor >= 8 ? cursor - 1 : std::min<size_t>(cursor, 7)};
    if (starts_with_ci(text, "http://")) return {text.substr(7), cursor >= 7 ? cursor - 7 : 0};
    if (scheme_end(text)) return {text, cursor};   // file:// and the like stay as they are
    return {"https://" + text, cursor + 8};
}

Typed toggle_www(const std::string& text, size_t cursor) {
    cursor = std::min(cursor, text.size());
    size_t s = scheme_end(text);
    if (starts_with_ci(text.substr(s), "www."))
        return {text.substr(0, s) + text.substr(s + 4), cursor <= s ? cursor : cursor - std::min<size_t>(4, cursor - s)};
    return {text.substr(0, s) + "www." + text.substr(s), cursor < s ? cursor : cursor + 4};
}

Typed type_ending(const std::string& text, size_t cursor, const std::string& ending) {
    cursor = std::min(cursor, text.size());
    std::string before = text.substr(0, cursor), after = text.substr(cursor);
    std::string had = ending_before(text, cursor);
    if (!had.empty()) before.erase(before.size() - had.size());
    else
        while (!before.empty() && before.back() == '.') before.pop_back();   // "google." + ".com"
    before += ending;
    return {before + after, before.size()};
}

std::string next_ending(const std::string& text, size_t cursor) {
    std::string had = lower(ending_before(text, cursor));
    for (size_t i = 0; i < kEndingCount; ++i)
        if (had == kEndings[i]) return kEndings[(i + 1) % kEndingCount];
    return kEndings[0];
}

}  // namespace zs::web
