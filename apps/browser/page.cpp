// The Browser's page engine: Markdown, HTML and plain text into one block
// model, and that model into lines that fit the screen. See page.h.
#include "apps/browser/page.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace zs::web {

namespace {

// ---- small string helpers --------------------------------------------------

std::string lower(std::string s) {
    for (auto& ch : s) ch = char(std::tolower((unsigned char)ch));
    return s;
}

bool starts_with(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool blank(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

int indent_of(const std::string& s) {
    int n = 0;
    for (char ch : s) {
        if (ch == ' ') ++n;
        else if (ch == '\t') n += 4;
        else break;
    }
    return n;
}

std::string expand_tabs(const std::string& s) {
    std::string out;
    for (char ch : s) {
        if (ch == '\t') out.append(4 - out.size() % 4, ' ');
        else if (ch != '\r') out += ch;
    }
    return out;
}

void put_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x110000) {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

// Next code point at s[i]; advances i. Bad bytes come back as U+FFFD.
uint32_t next_cp(const std::string& s, size_t& i) {
    uint8_t c0 = uint8_t(s[i++]);
    if (c0 < 0x80) return c0;
    int n = (c0 >> 5) == 0x6 ? 1 : (c0 >> 4) == 0xE ? 2 : (c0 >> 3) == 0x1E ? 3 : -1;
    if (n < 0) return 0xFFFD;
    uint32_t cp = c0 & (0x3F >> n);
    for (int k = 0; k < n; ++k) {
        if (i >= s.size() || (uint8_t(s[i]) & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (uint8_t(s[i++]) & 0x3F);
    }
    return cp;
}

// Latin Extended-A (U+0100..U+017F) as the plain letter under the accent.
const char kLatinA[] = "AaAaAaCcCcCcCcDd" "DdEeEeEeEeEeGgGg" "GgGgHhHhIiIiIiIi" "IiIiJjKkkLlLlLlL"
                       "lLlNnNnNnnNnOoOo" "OoOoRrRrRrSsSsSs" "SsTtTtTtUuUuUuUu" "UuUuWwYyYZzZzZzs";

// Cyrillic U+0410..U+042F (the small letters are the same, in small).
const char* const kCyrillic[32] = {"A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
                                   "R", "S", "T", "U", "F", "Kh", "Ts", "Ch", "Sh", "Shch", "", "Y", "", "E", "Yu", "Ya"};
// Greek U+0391..U+03A9.
const char* const kGreek[25] = {"A", "B", "G", "D", "E", "Z", "I", "Th", "I", "K", "L", "M", "N",
                                "X", "O", "P", "R", "", "S", "T", "Y", "F", "Ch", "Ps", "O"};

std::string small(const char* s) {
    std::string out = s;
    for (auto& ch : out) ch = char(std::tolower((unsigned char)ch));
    return out;
}

// A character the font lacks, in ones it has. False: there is nothing close.
bool translit(uint32_t cp, std::string& out) {
    if (cp >= 0x100 && cp <= 0x17F) {
        if (cp == 0x132) out += "IJ";
        else if (cp == 0x133) out += "ij";
        else if (cp == 0x152) out += "OE";
        else if (cp == 0x153) out += "oe";
        else out += kLatinA[cp - 0x100];
        return true;
    }
    if (cp >= 0x410 && cp <= 0x42F) { out += kCyrillic[cp - 0x410]; return true; }
    if (cp >= 0x430 && cp <= 0x44F) { out += small(kCyrillic[cp - 0x430]); return true; }
    if (cp >= 0x391 && cp <= 0x3A9) { out += kGreek[cp - 0x391]; return true; }
    if (cp >= 0x3B1 && cp <= 0x3C9) { out += cp == 0x3C2 ? "s" : small(kGreek[cp - 0x3B1]); return true; }
    if (cp >= 0xFF01 && cp <= 0xFF5E) { out += char(cp - 0xFEE0); return true; }   // full-width forms
    if (cp >= 0x2074 && cp <= 0x2079) { out += char('0' + (cp - 0x2070)); return true; }   // superscripts
    if (cp >= 0x2080 && cp <= 0x2089) { out += char('0' + (cp - 0x2080)); return true; }   // subscripts
    const char* r = nullptr;
    switch (cp) {
        // more Latin: letters with marks the font doesn't have
        case 0x18F: r = "A"; break; case 0x259: r = "a"; break;
        case 0x1A0: r = "O"; break; case 0x1A1: r = "o"; break; case 0x1AF: r = "U"; break; case 0x1B0: r = "u"; break;
        case 0x1CD: r = "A"; break; case 0x1CE: r = "a"; break; case 0x1CF: r = "I"; break; case 0x1D0: r = "i"; break;
        case 0x1D1: r = "O"; break; case 0x1D2: r = "o"; break; case 0x1D3: r = "U"; break; case 0x1D4: r = "u"; break;
        case 0x218: r = "S"; break; case 0x219: r = "s"; break; case 0x21A: r = "T"; break; case 0x21B: r = "t"; break;
        case 0x1E9E: r = "SS"; break; case 0x192: r = "f"; break;
        case 0x2C6: r = "^"; break; case 0x2DC: r = "~"; break; case 0x2BC: case 0x2B9: r = "'"; break;
        // Cyrillic outside the main block
        case 0x401: r = "Yo"; break; case 0x451: r = "yo"; break;
        case 0x404: r = "Ye"; break; case 0x454: r = "ye"; break;
        case 0x406: r = "I"; break; case 0x456: r = "i"; break;
        case 0x407: r = "Yi"; break; case 0x457: r = "yi"; break;
        case 0x490: r = "G"; break; case 0x491: r = "g"; break;
        case 0x408: r = "J"; break; case 0x458: r = "j"; break;
        case 0x402: r = "Dj"; break; case 0x452: r = "dj"; break;
        case 0x409: r = "Lj"; break; case 0x459: r = "lj"; break;
        case 0x40A: r = "Nj"; break; case 0x45A: r = "nj"; break;
        case 0x40B: r = "C"; break; case 0x45B: r = "c"; break;
        case 0x40F: r = "Dz"; break; case 0x45F: r = "dz"; break;
        case 0x40E: r = "U"; break; case 0x45E: r = "u"; break;
        // Greek with its accent
        case 0x386: r = "A"; break; case 0x388: r = "E"; break; case 0x389: case 0x38A: case 0x3AA: r = "I"; break;
        case 0x38C: case 0x38F: r = "O"; break; case 0x38E: case 0x3AB: r = "Y"; break;
        case 0x3AC: r = "a"; break; case 0x3AD: r = "e"; break;
        case 0x3AE: case 0x3AF: case 0x3CA: case 0x390: r = "i"; break;
        case 0x3CC: case 0x3CE: r = "o"; break; case 0x3CD: case 0x3CB: case 0x3B0: r = "y"; break;
        // arrows
        case 0x2190: case 0x21A9: case 0x21D0: case 0x27F5: r = "<-"; break;
        case 0x2192: case 0x21AA: case 0x279C: case 0x279D: case 0x279E: case 0x27A1: case 0x27F6: case 0x2794: r = "->"; break;
        case 0x2191: case 0x21D1: r = "^"; break;
        case 0x2193: case 0x21D3: r = "v"; break;
        case 0x2194: case 0x21D4: r = "<->"; break;
        case 0x21D2: r = "=>"; break;
        case 0x2197: case 0x2196: r = "^"; break; case 0x2198: case 0x2199: r = "v"; break;
        case 0x23CE: case 0x21B5: r = "Enter"; break;
        case 0x21E5: r = "Tab"; break;
        case 0x232B: r = "Bksp"; break;
        // maths
        case 0x2264: r = "<="; break; case 0x2265: r = ">="; break; case 0x2260: r = "!="; break;
        case 0x2248: case 0x223C: r = "~"; break; case 0x2212: r = "-"; break; case 0x221E: r = "inf"; break;
        case 0x221A: r = "sqrt"; break; case 0x2215: case 0x2044: r = "/"; break; case 0x2217: r = "*"; break;
        case 0x22C5: case 0x2219: case 0x2027: case 0x30FB: r = "\xC2\xB7"; break;
        case 0x2153: r = "1/3"; break; case 0x2154: r = "2/3"; break; case 0x215B: r = "1/8"; break;
        case 0x2030: r = "o/oo"; break; case 0x2070: r = "0"; break;
        // punctuation
        case 0x2010: case 0x2011: case 0x2012: case 0x2015: case 0x2043: r = "-"; break;
        case 0x201A: case 0x201B: case 0x2032: case 0x2035: r = "'"; break;
        case 0x201E: case 0x201F: case 0x2033: case 0x2036: case 0x300C: case 0x300D: r = "\""; break;
        case 0x2039: case 0x276E: case 0x3008: r = "<"; break;
        case 0x203A: case 0x276F: case 0x3009: r = ">"; break;
        case 0x2020: r = "+"; break; case 0x2021: r = "++"; break;
        case 0x203C: r = "!!"; break; case 0x2047: r = "??"; break;
        case 0x3001: r = ", "; break; case 0x3002: r = ". "; break;
        // money and marks
        case 0x20AC: r = "EUR"; break; case 0x20B9: r = "Rs"; break; case 0x20BD: r = "RUB"; break;
        case 0x20A9: r = "W"; break; case 0x20BF: r = "BTC"; break; case 0x20AA: r = "ILS"; break;
        case 0x20BA: r = "TL"; break; case 0x20B4: r = "UAH"; break; case 0x20AB: r = "d"; break;
        case 0x2122: r = "(TM)"; break; case 0x2117: r = "(P)"; break; case 0x2116: r = "No."; break;
        case 0x2103: r = "\xC2\xB0" "C"; break; case 0x2109: r = "\xC2\xB0" "F"; break;
        // ticks, stars and shapes
        case 0x2713: case 0x2714: case 0x2705: case 0x2611: r = "[x]"; break;
        case 0x2717: case 0x2718: case 0x274C: case 0x2612: r = "[ ]"; break;
        case 0x2610: r = "[ ]"; break;
        case 0x2605: case 0x2606: case 0x2731: case 0x2734: case 0x2736: case 0x25CF: case 0x25A0: case 0x25AA:
        case 0x25C6: case 0x2B50: r = "*"; break;
        case 0x25CB: case 0x25E6: case 0x25A1: case 0x25AB: case 0x25C7: r = "o"; break;
        case 0x25B6: case 0x25B8: case 0x25BA: case 0x2023: case 0x25B7: case 0x25B9: r = ">"; break;
        case 0x25C0: case 0x25C2: case 0x25C4: r = "<"; break;
        case 0x25B2: case 0x25B4: case 0x25B3: r = "^"; break;
        case 0x25BC: case 0x25BE: case 0x25BD: r = "v"; break;
        case 0x2423: r = "Space"; break;
        case 0x2009: case 0x200A: case 0x2002: case 0x2003: case 0x2004: case 0x2005: case 0x2006: case 0x2007:
        case 0x2008: case 0x202F: case 0x205F: case 0x3000: r = " "; break;
        default: return false;
    }
    out += r;
    return true;
}

// Latin letters with marks outside Latin-1 and Latin Extended-A (Vietnamese is
// in the second table: "Tiếng Việt" -> "Tieng Viet"). Made from Unicode's
// decompositions.
// U+0180..U+024F: the base letter, "." where there is none
const char kLatinB[] =
    "................................Oo.............Uu..............."
    ".............AaIiOoUuUuUuUuUu.AaAa....GgKkOoOo..j...Gg..NnAa...."
    "AaAaEeEeIiIiOoOoRrRrUuUuSsTt..Hh......AaEeOoOoOoOoYy............"
    "................"
    ;
// U+1E00..U+1EFF: the base letter, "." where there is none
const char kLatinExtra[] =
    "AaBbBbBbCcDdDdDdDdDdEeEeEeEeEeFfGgHhHhHhHhHhIiIiKkKkKkLlLlLlLlMm"
    "MmMmNnNnNnNnOoOoOoOoPpPpRrRrRrRrSsSsSsSsSsTtTtTtTtUuUuUuUuUuVvVv"
    "WwWwWwWwWwXxXxYyZzZzZzhtwy......AaAaAaAaAaAaAaAaAaAaAaAaEeEeEeEe"
    "EeEeEeEeIiIiOoOoOoOoOoOoOoOoOoOoOoOoUuUuUuUuUuUuUuYyYyYyYy......"
    ;

// The name of the writing system a letter the font can't draw belongs to, or
// nullptr. A run of them is written as "[Arabic]", so a list of languages or a
// name in another script says what it is instead of "?".
const char* script_name(uint32_t cp) {
    struct R { uint32_t lo, hi; const char* name; };
    static const R kScripts[] = {
        {0x0530, 0x058F, "Armenian"}, {0x0590, 0x05FF, "Hebrew"}, {0x0600, 0x06FF, "Arabic"},
        {0x0750, 0x077F, "Arabic"}, {0x08A0, 0x08FF, "Arabic"}, {0x0900, 0x097F, "Devanagari"},
        {0x0980, 0x09FF, "Bengali"}, {0x0A00, 0x0A7F, "Gurmukhi"}, {0x0A80, 0x0AFF, "Gujarati"},
        {0x0B00, 0x0B7F, "Odia"}, {0x0B80, 0x0BFF, "Tamil"}, {0x0C00, 0x0C7F, "Telugu"},
        {0x0C80, 0x0CFF, "Kannada"}, {0x0D00, 0x0D7F, "Malayalam"}, {0x0D80, 0x0DFF, "Sinhala"},
        {0x0E00, 0x0E7F, "Thai"}, {0x0E80, 0x0EFF, "Lao"}, {0x0F00, 0x0FFF, "Tibetan"},
        {0x1000, 0x109F, "Burmese"}, {0x10A0, 0x10FF, "Georgian"}, {0x1100, 0x11FF, "Korean"},
        {0x1200, 0x137F, "Ethiopic"}, {0x1780, 0x17FF, "Khmer"}, {0x3040, 0x30FF, "Japanese"},
        {0x3130, 0x318F, "Korean"}, {0x31F0, 0x31FF, "Japanese"}, {0x3400, 0x4DBF, "Chinese characters"},
        {0x4E00, 0x9FFF, "Chinese characters"}, {0xAC00, 0xD7AF, "Korean"}, {0xF900, 0xFAFF, "Chinese characters"},
        {0xFB1D, 0xFB4F, "Hebrew"}, {0xFB50, 0xFDFF, "Arabic"}, {0xFE70, 0xFEFF, "Arabic"},
        {0x20000, 0x2FFFF, "Chinese characters"},
    };
    for (const R& r : kScripts)
        if (cp >= r.lo && cp <= r.hi) return r.name;
    return nullptr;
}

}  // namespace

// The UI font has ASCII, Latin-1 and a little punctuation (shell's
// tools/fonts.sh). Anything else would draw as nothing, so it is written with
// what the font has: plain letters for accented ones, Latin for Cyrillic and
// Greek, ASCII for arrows and box drawing. Emoji go, and a run of anything
// else is named once: "[Arabic]", "[Chinese characters]" ("[Japanese]" once there is kana
// in it), or "?" for a script without a name here.
std::string fold(const std::string& s) {
    bool plain = true;
    for (char ch : s)
        if (uint8_t(ch) >= 0x80) plain = false;
    if (plain) return s;
    std::string out;
    bool unknown = false;   // the last thing written was the name ("?") of an unknown run...
    size_t name_at = 0;     // ...which starts here in out
    std::string name;
    std::string held;       // ...and these spaces came after it (dropped if more of the run follows)
    auto known = [&] {
        out += held;
        held.clear();
        unknown = false;
    };
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = next_cp(s, i);
        if (cp == 0xAD) continue;   // soft hyphen: only a place a word may break
        if (cp < 0x100 || cp == 0x2013 || cp == 0x2014 || cp == 0x2018 || cp == 0x2019 || cp == 0x201C ||
            cp == 0x201D || cp == 0x2022 || cp == 0x2026) {
            if (unknown && (cp == ' ' || cp == 0xA0)) {   // a space between two unknown words: not a second "?"
                put_utf8(held, cp);
                continue;
            }
            known();
            put_utf8(out, cp);
            continue;
        }
        std::string t;
        if (translit(cp, t)) {
            known();
            out += t;
        } else if (cp >= 0x180 && cp <= 0x24F && kLatinB[cp - 0x180] != '.') {
            known();
            out += kLatinB[cp - 0x180];
        } else if (cp >= 0x1E00 && cp <= 0x1EFF && kLatinExtra[cp - 0x1E00] != '.') {
            known();
            out += kLatinExtra[cp - 0x1E00];
        } else if (cp >= 0x2500 && cp <= 0x257F) {   // box drawing
            static const uint32_t horiz[] = {0x2500, 0x2501, 0x2504, 0x2505, 0x2508, 0x2509, 0x254C, 0x254D, 0x2550};
            static const uint32_t vert[] = {0x2502, 0x2503, 0x2506, 0x2507, 0x250A, 0x250B, 0x254E, 0x254F, 0x2551};
            if (std::find(std::begin(horiz), std::end(horiz), cp) != std::end(horiz)) t = "-";
            else if (std::find(std::begin(vert), std::end(vert), cp) != std::end(vert)) t = "|";
            else t = "+";
            known();
            out += t;
        } else if (cp >= 0x2580 && cp <= 0x259F) {   // blocks
            known();
            out += '#';
        } else if (cp >= 0x1F000 || (cp >= 0x2600 && cp <= 0x27BF) || (cp >= 0x2B00 && cp <= 0x2BFF) ||
                   (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0x300 && cp <= 0x36F) || (cp >= 0xE000 && cp <= 0xF8FF) ||
                   cp == 0x200B || cp == 0x200C || cp == 0x200D || cp == 0x200E || cp == 0x200F || cp == 0x2060 ||
                   cp == 0xFEFF || cp == 0x20E3) {
            // emoji, symbols, icon fonts, combining marks, variation selectors, zero-width: drop
        } else if (!unknown) {
            const char* s = script_name(cp);
            name = s ? s : "";
            name_at = out.size();
            out += s ? "[" + name + "]" : "?";
            unknown = true;
        } else {
            held.clear();
            // Chinese characters with kana among them are Japanese
            const char* s = script_name(cp);
            if (s && name == "Chinese characters" && std::string(s) == "Japanese") {
                out.replace(name_at, name.size() + 2, "[Japanese]");
                name = s;
            }
        }
    }
    out += held;
    return out;
}

namespace {

void trim_runs(std::vector<Run>& runs);

void fold_doc(Doc& d) {
    d.title = fold(d.title);
    for (auto& b : d.blocks) {
        for (auto& r : b.runs) r.text = fold(r.text);
        if (b.kind != Block::Pre) trim_runs(b.runs);   // a dropped emoji can leave a space
    }
}

// ---- building runs -----------------------------------------------------------

void emit(std::vector<Run>& out, const std::string& text, Style style, int link, int image = -1) {
    if (text.empty() && image < 0) return;
    if (image < 0 && !out.empty() && out.back().image < 0 && out.back().style == style && out.back().link == link) {
        out.back().text += text;
        return;
    }
    out.push_back({text, style, link, image});
}

// A picture counts as content even without alt text.
bool run_blank(const Run& r) { return r.image < 0 && blank(r.text); }

bool has_text(const std::vector<Run>& runs) {
    for (auto& r : runs)
        if (!run_blank(r)) return true;
    return false;
}

void trim_runs(std::vector<Run>& runs) {
    while (!runs.empty() && run_blank(runs.front())) runs.erase(runs.begin());
    while (!runs.empty() && run_blank(runs.back())) runs.pop_back();
    if (runs.empty()) return;
    if (runs.front().image < 0) {
        auto& f = runs.front().text;
        f.erase(0, f.find_first_not_of(" \t\n"));
    }
    if (runs.back().image < 0) {
        auto& b = runs.back().text;
        b.erase(b.find_last_not_of(" \t\n") + 1);
    }
}

// A picture worth showing as one: not SVG (no decoder), not a badge, not an
// icon that says its size is tiny. Others stay their alt text.
bool picture_worthy(const std::string& src, int w, int h) {
    std::string l = lower(src);
    if (l.empty() || starts_with(l, "data:image/svg") || l.find(".svg") != std::string::npos ||
        l.find("img.shields.io") != std::string::npos || l.find("badgen.net") != std::string::npos ||
        l.find("/badge") != std::string::npos)
        return false;
    if ((w > 0 && w <= 32 && h > 0 && h <= 32) || w == 1 || h == 1) return false;
    return true;
}

// A picture in the text: an image run, or (not worth showing) its alt text.
void emit_image(Doc& doc, std::vector<Run>& out, const std::string& src, const std::string& alt, int w, int h,
                int link, bool alt_always) {
    if (!picture_worthy(src, w, h)) {
        if (!alt.empty() || alt_always)
            emit(out, alt.empty() ? "[image]" : "[image: " + alt + "]", Style::Muted, link);
        return;
    }
    int idx = int(doc.images.size());
    doc.images.push_back({src, alt, w, h, link});
    emit(out, alt, Style::Muted, link, idx);
}

// Pictures become blocks of their own: the block they were in is split
// around them (an item's text after a picture continues, indented).
void split_images(Doc& d) {
    std::vector<Block> out;
    for (auto& b : d.blocks) {
        bool has = false;
        for (auto& r : b.runs)
            if (r.image >= 0) has = true;
        if (!has || b.kind == Block::Pre) {
            out.push_back(std::move(b));
            continue;
        }
        Block cur = b;
        cur.runs.clear();
        auto push_cur = [&] {
            trim_runs(cur.runs);
            if (has_text(cur.runs)) out.push_back(cur);
            cur.runs.clear();
            if (cur.kind == Block::Item) {   // the rest of an item: no second bullet
                cur.kind = Block::Para;
                cur.level = b.level + 1;
            }
        };
        for (auto& r : b.runs) {
            if (r.image < 0) {
                cur.runs.push_back(r);
                continue;
            }
            push_cur();
            Block ib;
            ib.kind = Block::Image;
            ib.image = r.image;
            ib.level = b.kind == Block::Item ? b.level + 1 : 0;
            ib.runs.push_back({r.text, Style::Muted, r.link, -1});
            d.images[size_t(r.image)].link = r.link;
            out.push_back(std::move(ib));
        }
        push_cur();
    }
    d.blocks = std::move(out);
}

std::string runs_text(const std::vector<Run>& runs) {
    std::string s;
    for (auto& r : runs) s += r.text;
    return s;
}

// After parsing: title, and an anchor for each heading (GitHub's ids,
// with -1, -2 ... for repeats).
void finish(Doc& d) {
    split_images(d);
    std::map<std::string, int> seen;
    for (size_t i = 0; i < d.blocks.size(); ++i) {
        auto& b = d.blocks[i];
        if (b.kind != Block::Heading) continue;
        std::string text = trim(runs_text(b.runs));
        if (d.title.empty() && b.level == 1) d.title = text;
        std::string id = slug(text);
        int n = seen[id]++;
        if (n) id += "-" + std::to_string(n);
        d.anchors.emplace(id, i);
    }
    if (d.title.empty())
        for (auto& b : d.blocks)
            if (b.kind == Block::Heading) {
                d.title = trim(runs_text(b.runs));
                break;
            }
    fold_doc(d);
}

// ---- Markdown ------------------------------------------------------------------

using Refs = std::map<std::string, std::string>;

bool is_punct(char ch) { return std::ispunct((unsigned char)ch) != 0; }
bool is_word(char ch) { return std::isalnum((unsigned char)ch) || uint8_t(ch) >= 0x80; }

// The link destination in "(url "title")", from just after '('. Returns
// the position after ')' or npos.
size_t link_dest(const std::string& s, size_t i, std::string& url) {
    while (i < s.size() && s[i] == ' ') ++i;
    if (i < s.size() && s[i] == '<') {
        size_t e = s.find('>', i);
        if (e == std::string::npos) return std::string::npos;
        url = s.substr(i + 1, e - i - 1);
        i = e + 1;
    } else {
        int depth = 0;
        size_t st = i;
        for (; i < s.size(); ++i) {
            char ch = s[i];
            if (ch == '\\' && i + 1 < s.size()) { ++i; continue; }
            if (ch == '(') ++depth;
            else if (ch == ')') {
                if (depth == 0) break;
                --depth;
            } else if (ch == ' ') break;
        }
        url = s.substr(st, i - st);
    }
    // optional title
    while (i < s.size() && s[i] == ' ') ++i;
    if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
        size_t e = s.find(s[i], i + 1);
        if (e == std::string::npos) return std::string::npos;
        i = e + 1;
        while (i < s.size() && s[i] == ' ') ++i;
    }
    if (i >= s.size() || s[i] != ')') return std::string::npos;
    return i + 1;
}

// Index of the ']' closing the '[' at s[i], or npos.
size_t close_bracket(const std::string& s, size_t i) {
    int depth = 0;
    for (; i < s.size(); ++i) {
        char ch = s[i];
        if (ch == '\\') { ++i; continue; }
        if (ch == '`') {   // brackets inside code don't count
            size_t e = s.find('`', i + 1);
            if (e != std::string::npos) i = e;
            continue;
        }
        if (ch == '[') ++depth;
        else if (ch == ']' && --depth == 0) return i;
    }
    return std::string::npos;
}

std::string attr(const std::string& tag, const char* name);

void inline_md(const std::string& s, Style base, int link, Doc& doc, const Refs& refs, std::vector<Run>& out) {
    bool strong = false;
    std::string buf;
    auto style = [&] { return strong && (base == Style::Body || base == Style::Quote) ? Style::Strong : base; };
    auto flush = [&] {
        emit(out, buf, style(), link);
        buf.clear();
    };
    auto add_link = [&](const std::string& text_md, const std::string& url) {
        flush();
        int idx = int(doc.links.size());
        doc.links.push_back(url);
        std::vector<Run> inner;
        inline_md(text_md, base, idx, doc, refs, inner);
        if (!has_text(inner)) emit(inner, url, base, idx);
        for (auto& r : inner) emit(out, r.text, r.style, r.link, r.image);
    };

    for (size_t i = 0; i < s.size();) {
        char ch = s[i];
        if (ch == '\\' && i + 1 < s.size() && is_punct(s[i + 1])) {
            buf += s[i + 1];
            i += 2;
            continue;
        }
        if (ch == '`') {
            size_t n = 0;
            while (i + n < s.size() && s[i + n] == '`') ++n;
            std::string fence(n, '`');
            size_t e = s.find(fence, i + n);
            while (e != std::string::npos && e + n < s.size() && s[e + n] == '`') e = s.find(fence, e + n + 1);
            if (e == std::string::npos) {
                buf += fence;
                i += n;
                continue;
            }
            std::string code = s.substr(i + n, e - i - n);
            if (code.size() >= 2 && code.front() == ' ' && code.back() == ' ') code = code.substr(1, code.size() - 2);
            flush();
            emit(out, code, Style::Code, link);
            i = e + n;
            continue;
        }
        if (ch == '!' && i + 1 < s.size() && s[i + 1] == '[') {
            size_t cb = close_bracket(s, i + 1);
            std::string url;
            size_t end = cb != std::string::npos && cb + 1 < s.size() && s[cb + 1] == '(' ? link_dest(s, cb + 2, url)
                                                                                         : std::string::npos;
            if (end != std::string::npos) {
                std::string alt = trim(s.substr(i + 2, cb - i - 2));
                flush();
                emit_image(doc, out, url, alt, 0, 0, link, true);
                i = end;
                continue;
            }
        }
        if (ch == '[' && link < 0) {
            size_t cb = close_bracket(s, i);
            if (cb != std::string::npos) {
                std::string text = s.substr(i + 1, cb - i - 1);
                std::string url;
                if (cb + 1 < s.size() && s[cb + 1] == '(') {
                    size_t end = link_dest(s, cb + 2, url);
                    if (end != std::string::npos) {
                        add_link(text, url);
                        i = end;
                        continue;
                    }
                }
                std::string label = text;
                size_t end = cb + 1;
                if (cb + 1 < s.size() && s[cb + 1] == '[') {
                    size_t cb2 = s.find(']', cb + 2);
                    if (cb2 != std::string::npos) {
                        if (cb2 > cb + 2) label = s.substr(cb + 2, cb2 - cb - 2);
                        end = cb2 + 1;
                    }
                }
                auto r = refs.find(lower(trim(label)));
                if (r != refs.end()) {
                    add_link(text, r->second);
                    i = end;
                    continue;
                }
            }
        }
        if (ch == '<') {
            size_t e = s.find('>', i);
            if (e != std::string::npos) {
                std::string in = s.substr(i + 1, e - i - 1);
                if ((starts_with(in, "http://") || starts_with(in, "https://") || starts_with(in, "mailto:")) &&
                    in.find(' ') == std::string::npos) {
                    if (link < 0) add_link(in, in);
                    else buf += in;
                    i = e + 1;
                    continue;
                }
                if (!in.empty() && (std::isalpha((unsigned char)in[0]) || in[0] == '/' || in[0] == '!')) {
                    std::string name = lower(in.substr(in[0] == '/' ? 1 : 0, in.find_first_of(" /\t\n", 1)));
                    if (name == "br") buf += ' ';
                    else if (name == "img") {
                        std::string alt = trim(attr(in, "alt"));
                        flush();
                        emit_image(doc, out, attr(in, "src"), alt, std::atoi(attr(in, "width").c_str()),
                                   std::atoi(attr(in, "height").c_str()), link, true);
                    } else if (name == "a" && in[0] != '/' && link < 0) {
                        // <a href="x">text</a> inside Markdown
                        std::string href = attr(in, "href");
                        size_t close = lower(s).find("</a>", e);
                        if (!href.empty() && close != std::string::npos) {
                            add_link(s.substr(e + 1, close - e - 1), href);
                            i = close + 4;
                            continue;
                        }
                    }
                    i = e + 1;
                    continue;
                }
            }
        }
        if (ch == '*' || ch == '_') {
            size_t n = 0;
            while (i + n < s.size() && s[i + n] == ch) ++n;
            char prev = i ? s[i - 1] : ' ';
            char next = i + n < s.size() ? s[i + n] : ' ';
            bool word_inside = ch == '_' && is_word(prev) && is_word(next);   // snake_case
            if (!word_inside) {
                if (n >= 2) {
                    std::string mark(2, ch);
                    if (strong || s.find(mark, i + n) != std::string::npos) {
                        flush();
                        strong = !strong;
                        i += n;
                        continue;
                    }
                } else {
                    bool opens = next != ' ' && s.find(ch, i + 1) != std::string::npos;
                    bool closes = prev != ' ';
                    if (opens || closes) {   // *emphasis*: no italic font, so just the text
                        i += 1;
                        continue;
                    }
                }
            }
            buf.append(n, ch);
            i += n;
            continue;
        }
        if (ch == '~' && i + 1 < s.size() && s[i + 1] == '~') {
            i += 2;
            continue;
        }
        if (ch == '&') {
            size_t e = s.find(';', i);
            if (e != std::string::npos && e - i <= 10) {
                std::string d = decode_entities(s.substr(i, e - i + 1));
                if (d != s.substr(i, e - i + 1)) {
                    buf += d;
                    i = e + 1;
                    continue;
                }
            }
        }
        if (link < 0 && (ch == 'h') && (starts_with(s.substr(i, 8), "https://") || starts_with(s.substr(i, 7), "http://")) &&
            (i == 0 || !is_word(s[i - 1]))) {
            size_t e = i;
            while (e < s.size() && !std::isspace((unsigned char)s[e]) && s[e] != '<') ++e;
            while (e > i && std::strchr(".,:;!?)'\"*_", s[e - 1])) --e;
            std::string url = s.substr(i, e - i);
            add_link(url, url);
            i = e;
            continue;
        }
        buf += ch;
        ++i;
    }
    flush();
}

bool is_rule(const std::string& t) {
    if (t.empty() || !std::strchr("-*_", t[0])) return false;
    int n = 0;
    for (char ch : t) {
        if (ch == t[0]) ++n;
        else if (ch != ' ') return false;
    }
    return n >= 3;
}

bool is_table_sep(const std::string& line) {
    std::string t = trim(line);
    if (t.find('-') == std::string::npos) return false;
    for (char ch : t)
        if (!std::strchr("|:- ", ch)) return false;
    return t.find('|') != std::string::npos || t.find(':') != std::string::npos;
}

std::vector<std::string> table_cells(const std::string& line) {
    std::string t = trim(line);
    if (!t.empty() && t.front() == '|') t.erase(0, 1);
    if (!t.empty() && t.back() == '|' && (t.size() < 2 || t[t.size() - 2] != '\\')) t.pop_back();
    std::vector<std::string> cells;
    std::string cur;
    bool code = false;
    for (size_t i = 0; i < t.size(); ++i) {
        char ch = t[i];
        if (ch == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
            cur += '|';
            ++i;
        } else if (ch == '`') {
            code = !code;
            cur += ch;
        } else if (ch == '|' && !code) {
            cells.push_back(trim(cur));
            cur.clear();
        } else {
            cur += ch;
        }
    }
    cells.push_back(trim(cur));
    return cells;
}

// A list marker at the start of a line: "- ", "* ", "+ ", "1. ", "2) ".
bool list_marker(const std::string& line, int& indent, std::string& bullet, std::string& rest) {
    indent = indent_of(line);
    size_t i = line.find_first_not_of(" \t");
    if (i == std::string::npos) return false;
    if (std::strchr("-*+", line[i])) {
        if (i + 1 >= line.size() || line[i + 1] != ' ') return false;
        bullet.clear();
        rest = line.substr(i + 2);
    } else {
        size_t j = i;
        while (j < line.size() && std::isdigit((unsigned char)line[j]) && j - i < 9) ++j;
        if (j == i || j + 1 >= line.size() || (line[j] != '.' && line[j] != ')') || line[j + 1] != ' ') return false;
        bullet = line.substr(i, j - i + 1);
        rest = line.substr(j + 2);
    }
    rest = trim(rest);
    if (starts_with(rest, "[ ] ")) {
        bullet = "[ ]";
        rest = rest.substr(4);
    } else if (starts_with(rest, "[x] ") || starts_with(rest, "[X] ")) {
        bullet = "[x]";
        rest = rest.substr(4);
    }
    return true;
}

}  // namespace

Doc parse_markdown(const std::string& input) {
    Doc doc;
    // HTML comments go first: they can hide whole sections.
    std::string text;
    for (size_t i = 0; i < input.size();) {
        if (input.compare(i, 4, "<!--") == 0) {
            size_t e = input.find("-->", i + 4);
            i = e == std::string::npos ? input.size() : e + 3;
            continue;
        }
        text += input[i++];
    }

    std::vector<std::string> lines;
    for (size_t i = 0; i <= text.size();) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        lines.push_back(expand_tabs(text.substr(i, e - i)));
        i = e + 1;
    }

    // Reference definitions: [name]: url
    Refs refs;
    bool in_fence = false;
    for (auto& l : lines) {
        std::string t = trim(l);
        if (starts_with(t, "```") || starts_with(t, "~~~")) in_fence = !in_fence;
        if (in_fence || indent_of(l) > 3 || t.empty() || t[0] != '[') continue;
        size_t cb = t.find("]:");
        if (cb == std::string::npos || cb < 2) continue;
        std::string url = trim(t.substr(cb + 2));
        url = url.substr(0, url.find(' '));
        if (url.size() > 1 && url.front() == '<' && url.back() == '>') url = url.substr(1, url.size() - 2);
        if (url.empty()) continue;
        refs[lower(t.substr(1, cb - 1))] = url;
        l = "\x01";   // a line that is skipped below
    }

    // The block being gathered from consecutive lines.
    std::string pending;
    Block::Kind kind = Block::Para;
    int level = 0;
    std::string bullet;
    std::vector<int> list_indents;   // indent of each open list level
    bool in_list = false;

    auto flush = [&] {
        if (pending.empty()) return;
        Block b;
        b.kind = kind;
        b.level = level;
        Style st = kind == Block::Quote ? Style::Quote : Style::Body;
        if (kind == Block::Heading) st = level == 1 ? Style::H1 : level == 2 ? Style::H2 : Style::H3;
        if (kind == Block::Item) {
            static const char* const dots[] = {"\xE2\x80\xA2", "\xE2\x80\x93", "\xC2\xB7"};   // • – ·
            b.runs.push_back({bullet.empty() ? dots[level % 3] : bullet, Style::Muted, -1});
            b.runs.back().text += ' ';
        }
        inline_md(pending, st, -1, doc, refs, b.runs);
        trim_runs(b.runs);
        if (b.runs.size() > (kind == Block::Item ? 1u : 0u)) doc.blocks.push_back(std::move(b));
        pending.clear();
        kind = Block::Para;
        level = 0;
    };
    auto push_text = [&](Block::Kind k, int lv, const std::string& t) {
        if (!pending.empty() && (k != kind || lv != level)) flush();
        kind = k;
        level = lv;
        if (!pending.empty()) pending += ' ';
        pending += trim(t);
    };

    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& line = lines[li];
        if (line == "\x01") continue;
        std::string t = trim(line);

        // fenced code
        if (starts_with(t, "```") || starts_with(t, "~~~")) {
            flush();
            char fc = t[0];
            size_t flen = t.find_first_not_of(fc);
            if (flen == std::string::npos) flen = t.size();
            int ind = indent_of(line);
            std::string code;
            size_t j = li + 1;
            for (; j < lines.size(); ++j) {
                std::string tj = trim(lines[j]);
                if (tj.size() >= flen && tj.find_first_not_of(fc) >= flen && std::string(flen, fc) == tj.substr(0, flen) &&
                    trim(tj.substr(flen)).empty())
                    break;
                std::string l = lines[j];
                int k = 0;
                while (k < ind && !l.empty() && l[0] == ' ') {
                    l.erase(0, 1);
                    ++k;
                }
                if (!code.empty() || j > li + 1) code += '\n';
                code += l;
            }
            Block b;
            b.kind = Block::Pre;
            b.code = true;
            b.level = in_list && ind >= 2 ? int(list_indents.size()) : 0;
            b.runs.push_back({code, Style::Pre, -1});
            doc.blocks.push_back(std::move(b));
            li = j;   // past the closing fence
            continue;
        }

        if (t.empty()) {
            flush();
            continue;
        }

        // setext heading: text, then === or ---
        if (!pending.empty() && kind == Block::Para && level == 0 && indent_of(line) < 4 &&
            (t.find_first_not_of('=') == std::string::npos || t.find_first_not_of('-') == std::string::npos)) {
            kind = Block::Heading;
            level = t[0] == '=' ? 1 : 2;
            flush();
            continue;
        }

        // ATX heading
        if (indent_of(line) < 4 && t[0] == '#') {
            size_t n = t.find_first_not_of('#');
            if (n <= 6 && (n == std::string::npos || t[n] == ' ')) {
                flush();
                std::string h = n == std::string::npos ? "" : trim(t.substr(n));
                size_t e = h.find_last_not_of('#');
                if (e != std::string::npos && e + 1 < h.size() && h[e] == ' ') h = trim(h.substr(0, e));
                push_text(Block::Heading, int(n == std::string::npos ? t.size() : n), h);
                flush();
                in_list = false;
                continue;
            }
        }

        if (indent_of(line) < 4 && is_rule(t)) {
            flush();
            Block b;
            b.kind = Block::Rule;
            doc.blocks.push_back(b);
            in_list = false;
            continue;
        }

        // table: a row of cells followed by |---|---|
        if (t.find('|') != std::string::npos && li + 1 < lines.size() && is_table_sep(lines[li + 1])) {
            flush();
            in_list = false;
            bool header = true;
            size_t j = li;
            for (; j < lines.size(); ++j) {
                if (j == li + 1) continue;   // the separator
                std::string tj = trim(lines[j]);
                if (tj.empty() || tj.find('|') == std::string::npos) break;
                Block b;
                b.kind = Block::Row;
                b.level = header ? 1 : 0;
                auto cells = table_cells(tj);
                for (size_t c = 0; c < cells.size(); ++c) {
                    if (cells[c].empty()) continue;
                    if (has_text(b.runs)) emit(b.runs, "  \xC2\xB7  ", Style::Muted, -1);   // " · "
                    Style st = header ? Style::Muted : c == 0 && cells.size() > 1 ? Style::Strong : Style::Body;
                    std::vector<Run> rs;
                    inline_md(cells[c], st, -1, doc, refs, rs);
                    for (auto& r : rs) emit(b.runs, r.text, r.style, r.link);
                }
                trim_runs(b.runs);
                if (has_text(b.runs)) doc.blocks.push_back(std::move(b));
                header = false;
            }
            li = j - 1;
            continue;
        }

        // blockquote
        if (indent_of(line) < 4 && t[0] == '>') {
            std::string q = t.substr(1);
            while (!q.empty() && q[0] == '>') q.erase(0, 1);   // nested: flattened
            q = trim(q);
            if (q.empty()) {
                flush();
                continue;
            }
            if (kind != Block::Quote) flush();
            push_text(Block::Quote, 0, q);
            continue;
        }

        // list item
        int ind;
        std::string bul, rest;
        if (list_marker(line, ind, bul, rest) && !(kind == Block::Para && !pending.empty() && !in_list && !bul.empty() && bul != "1." && bul != "1)")) {
            flush();
            if (!in_list) list_indents.clear();
            while (!list_indents.empty() && ind < list_indents.back()) list_indents.pop_back();
            if (list_indents.empty() || ind > list_indents.back()) list_indents.push_back(ind);
            in_list = true;
            bullet = bul;
            push_text(Block::Item, int(list_indents.size()) - 1, rest);
            continue;
        }

        // indented code (not inside a list or paragraph)
        if (indent_of(line) >= 4 && pending.empty() && !in_list) {
            std::string code;
            size_t j = li;
            for (; j < lines.size(); ++j) {
                if (!blank(lines[j]) && indent_of(lines[j]) < 4) break;
                if (j > li) code += '\n';
                code += lines[j].size() > 4 ? lines[j].substr(4) : "";
            }
            while (!code.empty() && code.back() == '\n') code.pop_back();
            Block b;
            b.kind = Block::Pre;
            b.code = true;
            b.runs.push_back({code, Style::Pre, -1});
            doc.blocks.push_back(std::move(b));
            li = j - 1;
            continue;
        }

        // text: continues the open paragraph, item or quote
        if (!pending.empty()) {
            pending += ' ';
            pending += t;
            continue;
        }
        if (in_list && indent_of(line) >= 2) {
            push_text(Block::Para, int(list_indents.size()), t);   // a paragraph inside an item
            continue;
        }
        in_list = false;
        push_text(Block::Para, 0, t);
    }
    flush();
    finish(doc);
    return doc;
}

// ---- HTML ------------------------------------------------------------------------

namespace {

std::string attr(const std::string& tag, const char* name) {
    std::string lt = lower(tag);
    size_t n = std::strlen(name);
    for (size_t i = lt.find(name); i != std::string::npos; i = lt.find(name, i + 1)) {
        if (i > 0 && !std::isspace((unsigned char)lt[i - 1])) continue;
        size_t j = i + n;
        while (j < lt.size() && lt[j] == ' ') ++j;
        if (j >= lt.size() || lt[j] != '=') continue;
        ++j;
        while (j < lt.size() && lt[j] == ' ') ++j;
        if (j >= lt.size()) return "";
        if (tag[j] == '"' || tag[j] == '\'') {
            size_t e = tag.find(tag[j], j + 1);
            return decode_entities(tag.substr(j + 1, (e == std::string::npos ? tag.size() : e) - j - 1));
        }
        size_t e = tag.find_first_of(" \t\n>", j);
        return decode_entities(tag.substr(j, (e == std::string::npos ? tag.size() : e) - j));
    }
    return "";
}

// A tag's attributes ("a href=x class='y z' hidden"), names in lower case.
struct Attrs {
    std::vector<std::pair<std::string, std::string>> list;

    explicit Attrs(const std::string& tag) {
        size_t i = 0, n = tag.size();
        auto sp = [&](size_t k) { return std::isspace((unsigned char)tag[k]) != 0; };
        while (i < n && !sp(i) && tag[i] != '/') ++i;   // the tag's name
        while (i < n) {
            while (i < n && (sp(i) || tag[i] == '/')) ++i;
            size_t s = i;
            while (i < n && !sp(i) && tag[i] != '=' && tag[i] != '/') ++i;
            if (i == s) {
                ++i;
                continue;
            }
            std::string name = lower(tag.substr(s, i - s));
            while (i < n && sp(i)) ++i;
            std::string value;
            if (i < n && tag[i] == '=') {
                ++i;
                while (i < n && sp(i)) ++i;
                if (i < n && (tag[i] == '"' || tag[i] == '\'')) {
                    size_t e = tag.find(tag[i], i + 1);
                    if (e == std::string::npos) e = n;
                    value = tag.substr(i + 1, e - i - 1);
                    i = std::min(n, e + 1);
                } else {
                    size_t e = i;
                    while (e < n && !sp(e)) ++e;
                    value = tag.substr(i, e - i);
                    i = e;
                }
            }
            list.push_back({name, decode_entities(value)});
        }
    }
    bool has(const char* name) const {
        for (auto& a : list)
            if (a.first == name) return true;
        return false;
    }
    std::string get(const char* name) const {
        for (auto& a : list)
            if (a.first == name) return a.second;
        return "";
    }
    int num(const char* name) const { return std::atoi(get(name).c_str()); }
};

// What a page's own style sheet says about showing things, for the selectors
// simple enough to check without a CSS engine: tag, .class, #id, tag.class.
struct Shown {
    int display = -1;      // 1: display:none, 0: something else, -1: not said
    int visibility = -1;   // 1: hidden, 0: visible
};
using Css = std::map<std::string, Shown>;

constexpr int kCssWidth = 320;   // the screen, for @media

std::string squeeze(const std::string& s) {   // lower case, no spaces
    std::string out;
    for (char ch : s)
        if (!std::isspace((unsigned char)ch)) out += char(std::tolower((unsigned char)ch));
    return out;
}

// Does "@media <query>" apply to a 320 px screen? Queries too clever to
// read (lists, "not") don't: their rules are left out.
bool media_applies(const std::string& query) {
    std::string q = squeeze(query);
    if (q.find(',') != std::string::npos || q.find("not") != std::string::npos) return false;
    if (q.find("print") != std::string::npos || q.find("speech") != std::string::npos) return false;
    for (const char* key : {"max-width:", "min-width:"}) {
        for (size_t at = q.find(key); at != std::string::npos; at = q.find(key, at + 1)) {
            const char* v = q.c_str() + at + std::strlen(key);
            char* end = nullptr;
            double n = std::strtod(v, &end);
            if (end == v) return false;
            if (std::strncmp(end, "em", 2) == 0 || std::strncmp(end, "rem", 3) == 0) n *= 16;
            if (key[1] == 'a' ? kCssWidth > n : kCssWidth < n) return false;
        }
    }
    return true;
}

bool simple_selector(const std::string& s) {
    if (s.empty()) return false;
    int marks = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        char ch = s[i];
        if (ch == '.' || ch == '#') {
            if (++marks > 1 || i + 1 == s.size()) return false;
        } else if (!(std::isalnum((unsigned char)ch) || ch == '-' || ch == '_')) {
            return false;
        }
    }
    return true;
}

void css_rules(const std::string& css, Css& out, int depth) {
    size_t i = 0, n = css.size();
    while (i < n) {
        size_t ob = css.find_first_of("{;}", i);
        if (ob == std::string::npos) break;
        if (css[ob] != '{') {   // "@import ...;", or a stray brace
            i = ob + 1;
            continue;
        }
        std::string prelude = trim(css.substr(i, ob - i));
        int d = 1;
        size_t e = ob + 1;
        for (; e < n && d; ++e) {
            if (css[e] == '{') ++d;
            else if (css[e] == '}') --d;
        }
        std::string body = css.substr(ob + 1, (d ? e : e - 1) - ob - 1);
        i = e;
        if (!prelude.empty() && prelude[0] == '@') {
            std::string lp = lower(prelude);
            if (depth < 4 && ((starts_with(lp, "@media") && media_applies(lp.substr(6))) ||
                              starts_with(lp, "@supports") || starts_with(lp, "@layer")))
                css_rules(body, out, depth + 1);
            continue;
        }
        Shown sh;
        std::string b = squeeze(body);
        for (size_t p = 0; p < b.size();) {
            size_t semi = b.find(';', p);
            if (semi == std::string::npos) semi = b.size();
            std::string decl = b.substr(p, semi - p);
            if (starts_with(decl, "display:")) sh.display = starts_with(decl.substr(8), "none") ? 1 : 0;
            else if (starts_with(decl, "visibility:"))
                sh.visibility = starts_with(decl.substr(11), "hidden") || starts_with(decl.substr(11), "collapse") ? 1 : 0;
            p = semi + 1;
        }
        if (sh.display < 0 && sh.visibility < 0) continue;
        for (size_t p = 0; p <= prelude.size();) {
            size_t comma = prelude.find(',', p);
            if (comma == std::string::npos) comma = prelude.size();
            std::string sel = lower(trim(prelude.substr(p, comma - p)));
            if (simple_selector(sel)) {
                Shown& o = out[sel];
                if (sh.display >= 0) o.display = sh.display;
                if (sh.visibility >= 0) o.visibility = sh.visibility;
            }
            p = comma + 1;
        }
    }
}

// Every <style> on the page, read for what it hides.
Css page_css(const std::string& h) {
    Css css;
    std::string all;
    for (size_t i = 0; i + 6 < h.size();) {
        size_t o = h.find('<', i);
        if (o == std::string::npos) break;
        if (lower(h.substr(o + 1, 5)) != "style") {
            i = o + 1;
            continue;
        }
        size_t s = h.find('>', o);
        if (s == std::string::npos) break;
        size_t e = s;
        for (e = h.find("</", s); e != std::string::npos; e = h.find("</", e + 2))
            if (lower(h.substr(e + 2, 5)) == "style") break;
        if (e == std::string::npos) e = h.size();
        if (all.size() < 512 * 1024) all += h.substr(s + 1, e - s - 1) + "\n";
        i = e;
    }
    if (all.empty()) return css;
    std::string clean;   // without comments
    for (size_t i = 0; i < all.size();) {
        if (all.compare(i, 2, "/*") == 0) {
            size_t e = all.find("*/", i + 2);
            i = e == std::string::npos ? all.size() : e + 2;
        } else {
            clean += all[i++];
        }
    }
    css_rules(clean, css, 0);
    return css;
}

bool void_element(const std::string& name) {
    static const char* const v[] = {"area", "base", "br", "col", "embed", "hr", "img", "input",
                                    "link", "meta", "param", "source", "track", "wbr"};
    for (auto x : v)
        if (name == x) return true;
    return false;
}

// From just after <name ...>: the position after its matching </name>
// (same-named elements inside it are counted), or npos if it never closes.
size_t element_end(const std::string& h, size_t i, const std::string& name) {
    int depth = 1;
    for (size_t p = h.find('<', i); p != std::string::npos; p = h.find('<', p + 1)) {
        bool closing = p + 1 < h.size() && h[p + 1] == '/';
        size_t s = p + (closing ? 2 : 1);
        if (s + name.size() > h.size()) break;
        bool same = true;
        for (size_t k = 0; k < name.size() && same; ++k)
            same = char(std::tolower((unsigned char)h[s + k])) == name[k];
        if (!same) continue;
        char after = s + name.size() < h.size() ? h[s + name.size()] : '>';
        if (!(after == '>' || after == '/' || std::isspace((unsigned char)after))) continue;
        size_t gt = h.find('>', s);
        if (gt == std::string::npos) return std::string::npos;
        if (!closing) {
            if (h[gt - 1] != '/') ++depth;
        } else if (--depth == 0) {
            return gt + 1;
        }
    }
    return std::string::npos;
}

// "5; url=/next" from <meta http-equiv="refresh">.
void parse_refresh(const std::string& content, Doc& doc) {
    if (!doc.refresh.empty()) return;
    std::string l = lower(content);
    size_t u = l.find("url");
    if (u == std::string::npos) return;
    size_t eq = content.find('=', u);
    if (eq == std::string::npos) return;
    std::string url = trim(content.substr(eq + 1));
    if (url.size() >= 2 && (url.front() == '"' || url.front() == '\'')) url = url.substr(1, url.find(url.front(), 1) - 1);
    if (url.empty()) return;
    doc.refresh = url;
    doc.refresh_delay = std::max(0, std::atoi(content.c_str()));
}

// The best picture address an <img> or <source> names: src, or what a
// lazy-loading script would have put there, or the first of a srcset.
std::string image_src(const Attrs& a) {
    std::string src = a.get("src");
    if (!src.empty() && !starts_with(src, "data:image/gif") && !starts_with(src, "data:image/svg") &&
        !starts_with(src, "about:"))
        return src;
    for (const char* lazy : {"data-src", "data-lazy-src", "data-original", "data-lazy", "data-url"}) {
        std::string v = a.get(lazy);
        if (!v.empty()) return v;
    }
    for (const char* set : {"srcset", "data-srcset"}) {
        std::string v = trim(a.get(set));
        if (!v.empty()) return v.substr(0, v.find_first_of(" ,"));
    }
    return src;
}

Doc parse_html_as(const std::string& h, bool use_css) {
    Doc doc;
    std::vector<Run> runs;
    Block::Kind kind = Block::Para;
    int level = 0;
    int link = -1, strong = 0, code = 0, pre = 0, quote = 0;
    int form = -1;           // the <form> we are in
    int button_link = -2;    // inside a <button>: the link it was before (-2: not in one)
    int noscript = 0;
    bool first_cell = true, row_header = false;
    std::vector<int> lists;   // 0: <ul>, else the next number of an <ol>
    std::string title, pre_text;
    bool space = true;   // the last thing written was a space (or nothing)
    size_t chars = 0;    // text on the page, to tell a page that is all script
    int scripts = 0;
    bool wants_js = false;   // a <noscript> that asks for JavaScript
    bool main_seen = false;
    size_t main_at = 0;      // doc.blocks before the page's <main>
    Css css;
    if (use_css) css = page_css(h);

    auto flush = [&] {
        trim_runs(runs);
        if (has_text(runs)) {
            Block b;
            b.kind = quote && kind == Block::Para ? Block::Quote : kind;
            b.level = kind == Block::Row ? (row_header ? 1 : 0) : level;
            b.runs = std::move(runs);
            if (b.kind == Block::Quote)
                for (auto& r : b.runs)
                    if (r.style == Style::Body) r.style = Style::Quote;
            doc.blocks.push_back(std::move(b));
        }
        runs.clear();
        space = true;
        if (kind != Block::Row) {
            kind = Block::Para;
            level = 0;
        }
    };
    auto style = [&] {
        if (code) return Style::Code;
        if (kind == Block::Heading) return level == 1 ? Style::H1 : level == 2 ? Style::H2 : Style::H3;
        if (strong) return Style::Strong;
        return Style::Body;
    };
    auto text = [&](const std::string& raw) {
        if (pre) {
            pre_text += decode_entities(raw);
            return;
        }
        std::string t;
        for (char ch : raw) {
            if (std::isspace((unsigned char)ch)) {
                if (!space) t += ' ';
                space = true;
            } else {
                t += ch;
                space = false;
            }
        }
        if (t.empty()) return;
        chars += t.size();
        if (noscript && lower(t).find("javascript") != std::string::npos) wants_js = true;
        emit(runs, decode_entities(t), style(), link);
    };
    // A form control: in doc.fields, a link to it, and its look as a run.
    auto add_field = [&](Field f, bool show) {
        int idx = int(doc.fields.size());
        f.form = form;
        if (f.type != Field::Hidden) {
            f.link = int(doc.links.size());
            doc.links.push_back(field_href(idx));
        }
        f.shown = show && f.type != Field::Hidden;
        doc.fields.push_back(f);
        if (f.shown) {
            if (!space) emit(runs, " ", style(), link);
            emit(runs, field_text(f), f.type == Field::Submit || f.type == Field::File ? Style::Strong : Style::Code,
                 f.link);
            emit(runs, " ", Style::Body, -1);
            space = true;
        }
        return idx;
    };
    // A control that is there but can't be changed (disabled, read-only): its value, greyed.
    auto fixed = [&](const std::string& value) {
        if (value.empty()) return;
        if (!space) emit(runs, " ", style(), link);
        emit(runs, "[" + value + "]", Style::Muted, link);
        emit(runs, " ", Style::Body, -1);
        space = true;
    };
    // The raw text up to </name> (for <textarea> and <select>); i moves past it.
    auto raw_until = [&](const std::string& name, size_t& i) {
        std::string end = "</" + name;
        size_t c;
        for (c = h.find("</", i); c != std::string::npos; c = h.find("</", c + 2))
            if (lower(h.substr(c, end.size())) == end) break;
        std::string inner = h.substr(i, (c == std::string::npos ? h.size() : c) - i);
        i = c == std::string::npos ? h.size() : h.find('>', c) + 1;
        if (i == 0) i = h.size();
        return inner;
    };
    // Is this element hidden: the hidden attribute, its own style, or the page's style sheet?
    auto hidden = [&](const std::string& name, const Attrs& a) {
        if (name == "html" || name == "body" || name == "head") return false;
        if (a.has("hidden") && lower(a.get("hidden")) != "until-found") return true;
        if (lower(a.get("aria-hidden")) == "true" && name != "input") return true;
        if (name == "dialog" && !a.has("open")) return true;
        std::string st = squeeze(a.get("style"));
        if (st.find("display:none") != std::string::npos || st.find("visibility:hidden") != std::string::npos) return true;
        if (css.empty()) return false;
        Shown sh;
        auto apply = [&](const std::string& sel) {
            auto it = css.find(sel);
            if (it == css.end()) return;
            if (it->second.display >= 0) sh.display = it->second.display;
            if (it->second.visibility >= 0) sh.visibility = it->second.visibility;
        };
        apply(name);
        std::string cls = lower(a.get("class"));
        for (size_t p = 0; p < cls.size();) {
            size_t e = cls.find_first_of(" \t\n", p);
            if (e == std::string::npos) e = cls.size();
            if (e > p) {
                apply("." + cls.substr(p, e - p));
                apply(name + "." + cls.substr(p, e - p));
            }
            p = e + 1;
        }
        std::string id = lower(a.get("id"));
        if (!id.empty()) {
            apply("#" + id);
            apply(name + "#" + id);
        }
        // the style attribute wins over the sheet
        if (st.find("display:") != std::string::npos) sh.display = 0;
        if (st.find("visibility:visible") != std::string::npos) sh.visibility = 0;
        return sh.display == 1 || sh.visibility == 1;
    };
    // Hidden parts of a form still send their hidden fields (sign-in tokens live there).
    auto keep_hidden_fields = [&](const std::string& inner) {
        if (form < 0) return;
        std::string li = lower(inner);
        for (size_t p = li.find("<input"); p != std::string::npos; p = li.find("<input", p + 6)) {
            size_t e = inner.find('>', p);
            if (e == std::string::npos) break;
            Attrs a(inner.substr(p + 1, e - p - 1));
            if (lower(a.get("type")) != "hidden" || a.has("disabled")) continue;
            Field f;
            f.type = Field::Hidden;
            f.name = a.get("name");
            f.value = a.get("value");
            add_field(f, false);
        }
    };
    // A line of its own that is one link: a frame, a video, a sound.
    auto link_line = [&](const std::string& label, const std::string& href) {
        flush();
        int idx = int(doc.links.size());
        doc.links.push_back(href);
        Block b;
        b.runs.push_back({label, Style::Body, idx, -1});
        doc.blocks.push_back(std::move(b));
    };

    for (size_t i = 0; i < h.size();) {
        if (h[i] != '<') {
            size_t e = h.find('<', i);
            if (e == std::string::npos) e = h.size();
            text(h.substr(i, e - i));
            i = e;
            continue;
        }
        if (h.compare(i, 4, "<!--") == 0) {
            size_t e = h.find("-->", i + 4);
            i = e == std::string::npos ? h.size() : e + 3;
            continue;
        }
        // the tag, honouring quotes so a '>' inside an attribute doesn't end it
        size_t e = i + 1;
        char q = 0;
        for (; e < h.size(); ++e) {
            if (q) {
                if (h[e] == q) q = 0;
            } else if (h[e] == '"' || h[e] == '\'') {
                q = h[e];
            } else if (h[e] == '>') {
                break;
            }
        }
        std::string tag = h.substr(i + 1, e - i - 1);
        i = std::min(h.size(), e + 1);
        if (tag.empty() || tag[0] == '!' || tag[0] == '?') continue;
        bool closing = tag[0] == '/';
        size_t ns = closing ? 1 : 0;
        size_t ne = tag.find_first_of(" \t\r\n/", ns);
        std::string name = lower(tag.substr(ns, ne == std::string::npos ? std::string::npos : ne - ns));
        if (name.empty() || !std::isalpha((unsigned char)name[0])) {
            text("<" + tag + ">");
            continue;
        }
        const Attrs at(closing ? std::string() : tag);

        // elements whose content isn't text to read
        if (!closing && (name == "script" || name == "style" || name == "template" || name == "svg" ||
                         name == "title" || name == "math" || name == "canvas")) {
            if (name == "script") ++scripts;
            std::string inner = raw_until(name, i);
            if (name == "title" && title.empty()) title = trim(decode_entities(inner));
            continue;
        }
        // hidden: skipped whole
        if (!closing && hidden(name, at)) {
            if (void_element(name) || (!tag.empty() && tag.back() == '/')) continue;
            size_t end = element_end(h, i, name);
            if (end != std::string::npos) {
                keep_hidden_fields(h.substr(i, end - i));
                i = end;
                continue;
            }
        }
        if (!closing && name == "textarea") {
            Field f;
            f.type = Field::TextArea;
            f.name = at.get("name");
            f.label = at.get("placeholder");
            std::string v = decode_entities(raw_until(name, i));
            if (!v.empty() && v[0] == '\n') v.erase(0, 1);
            f.value = v;
            if (at.has("disabled")) {
                fixed(v);
            } else if (at.has("readonly")) {
                f.type = Field::Hidden;
                add_field(f, false);
                fixed(v);
            } else {
                add_field(f, true);
            }
            continue;
        }
        if (!closing && name == "select") {
            Field f;
            f.type = Field::Select;
            f.name = at.get("name");
            std::string inner = raw_until(name, i);
            std::string li = lower(inner);
            // <option value="v" selected>Label</option>, closing tags optional
            for (size_t o = li.find("<option"); o != std::string::npos;) {
                size_t te = inner.find('>', o);
                if (te == std::string::npos) break;
                Attrs oa(inner.substr(o + 1, te - o - 1));
                size_t next = li.find("<option", te);
                std::string label = inner.substr(te + 1, (next == std::string::npos ? inner.size() : next) - te - 1);
                size_t lt = label.find('<');
                if (lt != std::string::npos) label.erase(lt);
                label = trim(decode_entities(label));
                if (label.empty()) label = oa.get("label");
                std::string v = oa.has("value") ? oa.get("value") : label;
                if (oa.has("selected")) f.selected = int(f.options.size());
                f.options.push_back({label, v});
                o = next;
            }
            if (at.has("disabled")) {
                if (!f.options.empty()) fixed(f.options[size_t(f.selected)].first);
            } else if (!f.options.empty()) {
                add_field(f, true);
            }
            continue;
        }
        if (!closing && (name == "iframe" || name == "frame")) {
            std::string src = at.get("src");
            if (name == "iframe") raw_until(name, i);
            std::string ls = lower(src);
            bool tiny = (at.has("width") && at.num("width") <= 1) || (at.has("height") && at.num("height") <= 1);
            if (!src.empty() && !tiny && !starts_with(ls, "about:") && !starts_with(ls, "javascript:")) {
                std::string label = trim(at.get("title"));
                if (label.empty()) label = trim(at.get("name"));
                if (label.empty()) label = short_url(resolve_url("https://", src));
                link_line("[Frame: " + label + "]", src);
            }
            continue;
        }
        if (!closing && (name == "video" || name == "audio")) {
            std::string src = at.get("src");
            bool whole = !(tag.back() == '/');
            std::string inner = whole ? raw_until(name, i) : "";
            if (src.empty()) {
                std::string li = lower(inner);
                size_t p = li.find("<source");
                size_t pe = p == std::string::npos ? p : inner.find('>', p);
                if (pe != std::string::npos) src = Attrs(inner.substr(p + 1, pe - p - 1)).get("src");
            }
            std::string label = trim(at.get("title"));
            if (label.empty()) label = trim(at.get("aria-label"));
            if (!src.empty() && !starts_with(src, "blob:"))
                link_line(std::string(name == "video" ? "[Video" : "[Sound") + (label.empty() ? "" : ": " + label) + "]", src);
            continue;
        }
        if (!closing && (name == "embed" || name == "object")) {
            std::string src = at.get(name == "embed" ? "src" : "data");
            if (!src.empty() && !starts_with(src, "data:")) link_line("[Embedded: " + short_url(resolve_url("https://", src)) + "]", src);
            continue;
        }
        if (name == "noscript") {
            noscript = std::max(0, noscript + (closing ? -1 : 1));
            continue;
        }
        if (!closing && name == "base") {
            if (doc.base.empty()) doc.base = at.get("href");
            continue;
        }
        if (!closing && name == "meta") {
            if (lower(at.get("http-equiv")) == "refresh") parse_refresh(at.get("content"), doc);
            continue;
        }
        if (!closing && name == "link") {
            std::string type = lower(at.get("type"));
            if (doc.feed.empty() && lower(at.get("rel")) == "alternate" &&
                (type.find("rss") != std::string::npos || type.find("atom") != std::string::npos))
                doc.feed = at.get("href");
            continue;
        }

        if (!closing && !main_seen && (name == "main" || name == "article" || lower(at.get("role")) == "main")) {
            main_seen = true;
            flush();
            main_at = doc.blocks.size();
        }
        if (!closing) {
            std::string id = at.get("id");
            if (id.empty() && name == "a") id = at.get("name");
            if (!id.empty()) doc.anchors.emplace(id, doc.blocks.size() + (has_text(runs) ? 1 : 0));
        }

        static const char* const blocks[] = {"p", "div", "section", "article", "main", "header", "footer", "nav",
                                             "aside", "fieldset", "figure", "figcaption", "details",
                                             "dl", "address", "center", "body", "html", "head",
                                             "caption", "legend", "label", "hgroup", "search", "dialog"};
        bool is_block = std::find_if(std::begin(blocks), std::end(blocks),
                                     [&](const char* b) { return name == b; }) != std::end(blocks);

        if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
            flush();
            if (!closing) {
                kind = Block::Heading;
                level = name[1] - '0';
            }
        } else if (is_block) {
            if (kind != Block::Item || closing) flush();
            else if (has_text(runs)) flush();
        } else if (name == "dt" || name == "summary") {
            flush();
            strong += closing ? -1 : 1;
        } else if (name == "dd") {
            flush();
            if (!closing) level = 1;
        } else if (name == "br") {
            if (pre) pre_text += '\n';
            else {
                Block::Kind k = kind;
                int lv = level;
                flush();
                kind = k;
                level = lv;
            }
        } else if (name == "hr") {
            flush();
            Block b;
            b.kind = Block::Rule;
            doc.blocks.push_back(b);
        } else if (name == "ul" || name == "ol" || name == "menu") {
            flush();
            if (closing) {
                if (!lists.empty()) lists.pop_back();
            } else {
                lists.push_back(name == "ol" ? std::max(1, at.has("start") ? at.num("start") : 1) : 0);
            }
        } else if (name == "li") {
            flush();
            if (!closing) {
                kind = Block::Item;
                level = lists.empty() ? 0 : int(lists.size()) - 1;
                static const char* const dots[] = {"\xE2\x80\xA2 ", "\xE2\x80\x93 ", "\xC2\xB7 "};
                std::string b = !lists.empty() && lists.back() ? std::to_string(lists.back()++) + ". " : dots[level % 3];
                emit(runs, b, Style::Muted, -1);
                space = true;
            }
        } else if (name == "blockquote") {
            flush();
            quote += closing ? -1 : 1;
            if (quote < 0) quote = 0;
        } else if (name == "pre" || name == "listing" || name == "xmp") {
            flush();
            if (!closing) {
                pre = 1;
                pre_text.clear();
            } else if (pre) {
                pre = 0;
                if (!pre_text.empty() && pre_text[0] == '\n') pre_text.erase(0, 1);
                while (!pre_text.empty() && (pre_text.back() == '\n' || pre_text.back() == ' ')) pre_text.pop_back();
                Block b;
                b.kind = Block::Pre;
                b.code = true;
                b.runs.push_back({expand_tabs(pre_text), Style::Pre, -1});
                chars += pre_text.size();
                if (!pre_text.empty()) doc.blocks.push_back(std::move(b));
                pre_text.clear();
            }
        } else if (name == "tr") {
            flush();
            if (!closing) {
                kind = Block::Row;
                first_cell = true;
                row_header = false;
            } else {
                kind = Block::Para;
            }
        } else if (name == "td" || name == "th") {
            if (!closing) {
                if (kind != Block::Row) {
                    flush();
                    kind = Block::Row;
                    first_cell = true;
                }
                if (!first_cell) emit(runs, "  \xC2\xB7  ", Style::Muted, -1);
                first_cell = false;
                if (name == "th") row_header = true;
                space = true;
            }
            strong += name == "th" ? (closing ? -1 : 1) : 0;
        } else if (name == "table" || name == "thead" || name == "tbody" || name == "tfoot") {
            flush();
            kind = Block::Para;
        } else if (name == "a") {
            if (closing) link = -1;
            else {
                std::string href = at.get("href");
                // links side by side with nothing between them (CSS spaces them): a space
                if (!space && !runs.empty() && runs.back().link >= 0) {
                    emit(runs, " ", Style::Body, -1);
                    space = true;
                }
                if (!href.empty() && !starts_with(lower(href), "javascript:")) {
                    link = int(doc.links.size());
                    doc.links.push_back(href);
                }
            }
        } else if (name == "area" && !closing) {   // a picture map: its places as links
            std::string href = at.get("href"), alt = trim(at.get("alt"));
            if (!href.empty() && !alt.empty()) {
                int idx = int(doc.links.size());
                doc.links.push_back(href);
                if (!space) emit(runs, " ", style(), -1);
                emit(runs, alt, style(), idx);
                emit(runs, " ", Style::Body, -1);
                space = true;
            }
        } else if (name == "b" || name == "strong" || name == "mark") {
            strong += closing ? -1 : 1;
        } else if (name == "code" || name == "kbd" || name == "tt" || name == "samp") {
            if (!pre) code += closing ? -1 : 1;
        } else if (name == "q") {
            text("\"");
        } else if (name == "img" && !closing) {
            std::string alt = trim(at.get("alt"));
            std::string src = image_src(at);
            // the same picture twice (a lazy one and its <noscript> copy): once
            bool again = false;
            for (size_t k = doc.images.size(); k > 0 && k + 3 > doc.images.size(); --k)
                if (doc.images[k - 1].src == src) again = true;
            if (again) continue;
            if (!space) emit(runs, " ", style(), link);
            emit_image(doc, runs, src, alt, at.num("width"), at.num("height"), link, false);
            if (!alt.empty()) emit(runs, " ", style(), link);
            space = true;
        } else if (name == "form") {
            flush();
            if (closing) {
                form = -1;
            } else {
                Form f;
                f.action = at.get("action");
                f.post = lower(at.get("method")) == "post";
                f.multipart = lower(at.get("enctype")).find("multipart") != std::string::npos;
                form = int(doc.forms.size());
                doc.forms.push_back(f);
            }
        } else if (name == "input" && !closing) {
            std::string type = lower(at.get("type"));
            Field f;
            f.name = at.get("name");
            f.value = at.get("value");
            bool disabled = at.has("disabled");
            if (type == "hidden") {
                if (disabled) continue;
                f.type = Field::Hidden;
            } else if (type == "submit" || type == "image") {
                f.type = Field::Submit;
                f.label = !f.value.empty() ? f.value : type == "image" ? trim(at.get("alt")) : "";
                if (f.label.empty()) f.label = "Submit";
                if (disabled) {
                    fixed(f.label);
                    continue;
                }
            } else if (type == "checkbox" || type == "radio") {
                f.type = type == "checkbox" ? Field::Checkbox : Field::Radio;
                if (f.value.empty() && !at.has("value")) f.value = "on";
                f.checked = at.has("checked");
                if (disabled) {
                    if (!space) emit(runs, " ", style(), link);
                    emit(runs, field_text(f), Style::Muted, link);
                    emit(runs, " ", Style::Body, -1);
                    space = true;
                    continue;
                }
            } else if (type == "password") {
                f.type = Field::Password;
                if (disabled) continue;
            } else if (type == "file") {
                if (disabled) continue;
                f.type = Field::File;
                f.value.clear();
            } else if (type == "button" || type == "reset") {
                if (!f.value.empty()) emit(runs, "[" + f.value + "] ", Style::Muted, link);
                continue;
            } else {   // text, search, email, url, number, tel, date...
                f.type = Field::Text;
                f.label = at.get("placeholder");
                if (f.label.empty()) f.label = at.get("aria-label");
                if (f.label.empty()) f.label = at.get("title");
                if (disabled) {
                    fixed(f.value);
                    continue;
                }
                if (at.has("readonly")) {   // sent as it is, but not yours to change
                    f.type = Field::Hidden;
                    add_field(f, false);
                    fixed(f.value);
                    continue;
                }
            }
            add_field(f, true);
        } else if (name == "button") {
            std::string type = lower(at.get("type"));
            if (closing) {
                if (button_link != -2) {
                    emit(runs, " ]", Style::Strong, link);
                    emit(runs, " ", Style::Body, -1);
                    link = button_link;
                    button_link = -2;
                }
            } else if ((type.empty() || type == "submit") && !at.has("disabled") && button_link == -2) {
                Field f;
                f.type = Field::Submit;
                f.name = at.get("name");
                f.value = at.get("value");
                f.label = f.value.empty() ? "Submit" : f.value;
                int idx = add_field(f, false);
                button_link = link;
                link = doc.fields[size_t(idx)].link;
                if (!space) emit(runs, " ", style(), -1);
                emit(runs, "[ ", Style::Strong, link);
                space = true;
            }
        }
        if (strong < 0) strong = 0;
        if (code < 0) code = 0;
    }
    flush();
    doc.title = title;
    std::string t = doc.title;
    // Pictures become blocks of their own in finish(): find the main block again by counting text blocks.
    Block marker;
    marker.kind = Block::Rule;
    marker.level = -77;
    if (main_seen && main_at > 0 && main_at < doc.blocks.size()) doc.blocks.insert(doc.blocks.begin() + long(main_at), marker);
    finish(doc);
    for (size_t bi = 0; bi < doc.blocks.size(); ++bi)
        if (doc.blocks[bi].kind == Block::Rule && doc.blocks[bi].level == -77) {
            doc.blocks.erase(doc.blocks.begin() + long(bi));
            for (auto& a : doc.anchors)
                if (a.second > bi) --a.second;
            doc.main_block = bi;
            break;
        }
    if (!t.empty()) doc.title = fold(t);
    // Nearly nothing to read on a page with scripts: JavaScript draws it. (A
    // page with a form or a few links is a page, however short. So is one with a
    // sentence to read: example.com is 170 characters and an analytics script.)
    bool thin = chars < 120 && doc.fields.empty() && doc.images.empty() && doc.links.size() < 4;
    doc.needs_js = scripts > 0 && doc.refresh.empty() && (thin || (wants_js && chars < 1200 && doc.links.size() < 8));
    return doc;
}

size_t text_size(const Doc& d) {
    size_t n = 0;
    for (auto& b : d.blocks)
        for (auto& r : b.runs) n += r.text.size();
    return n;
}

}  // namespace

Doc parse_html(const std::string& h) {
    Doc doc = parse_html_as(h, true);
    // A style sheet read too simply can hide the page itself (a menu the
    // page opens in a way this can't see). Then show everything.
    if (text_size(doc) < 200 && doc.fields.empty()) {
        Doc all = parse_html_as(h, false);
        if (text_size(all) > text_size(doc) + 100) return all;
    }
    return doc;
}

// ---- feeds -----------------------------------------------------------------------

namespace {

// The inside of the first <name ...>...</name> in s from `from` (not past
// `to`), with CDATA unwrapped and entities decoded. open: the tag itself.
bool xml_element(const std::string& s, const std::string& name, size_t from, size_t to, std::string& inner,
                 std::string* open = nullptr) {
    for (size_t p = s.find("<" + name, from); p != std::string::npos && p < to; p = s.find("<" + name, p + 1)) {
        char after = p + 1 + name.size() < s.size() ? s[p + 1 + name.size()] : '>';
        if (!(after == '>' || after == '/' || std::isspace((unsigned char)after))) continue;
        size_t gt = s.find('>', p);
        if (gt == std::string::npos || gt > to) return false;
        if (open) *open = s.substr(p + 1, gt - p - 1);
        if (s[gt - 1] == '/') {
            inner.clear();
            return true;
        }
        size_t e = s.find("</" + name, gt);
        if (e == std::string::npos || e > to) e = to;
        std::string v = trim(s.substr(gt + 1, e - gt - 1));
        if (starts_with(v, "<![CDATA[")) {
            size_t c = v.rfind("]]>");
            inner = v.substr(9, (c == std::string::npos ? v.size() : c) - 9);
        } else {
            inner = decode_entities(v);
        }
        return true;
    }
    return false;
}

// A story's HTML as a few plain lines.
std::string plain_summary(const std::string& html, size_t max) {
    Doc d = parse_html_as(html, false);
    std::string out;
    for (auto& b : d.blocks) {
        if (b.kind == Block::Image) continue;
        std::string t = trim(runs_text(b.runs));
        if (t.empty()) continue;
        if (!out.empty()) out += ' ';
        out += t;
        if (out.size() > max) break;
    }
    if (out.size() > max) {
        size_t cut = max;
        while (cut > 0 && (uint8_t(out[cut]) & 0xC0) == 0x80) --cut;   // not inside a character
        size_t sp = out.rfind(' ', cut);
        out.erase(sp == std::string::npos || sp < max / 2 ? cut : sp);
        out += "\xE2\x80\xA6";
    }
    return out;
}

}  // namespace

Doc parse_feed(const std::string& xml) {
    Doc doc;
    bool atom = xml.find("<entry") != std::string::npos && xml.find("<item") == std::string::npos;
    const std::string item = atom ? "entry" : "item";
    size_t first = xml.find("<" + item);
    size_t head_end = first == std::string::npos ? xml.size() : first;
    std::string v;
    if (xml_element(xml, "title", 0, head_end, v)) doc.title = trim(plain_summary(v, 200));
    {
        Block b;
        b.kind = Block::Heading;
        b.level = 1;
        b.runs.push_back({doc.title.empty() ? "Feed" : doc.title, Style::H1, -1, -1});
        doc.blocks.push_back(std::move(b));
    }
    if (xml_element(xml, atom ? "subtitle" : "description", 0, head_end, v) && !trim(v).empty()) {
        Block b;
        b.runs.push_back({plain_summary(v, 300), Style::Muted, -1, -1});
        if (!b.runs[0].text.empty()) doc.blocks.push_back(std::move(b));
    }
    int n = 0;
    for (size_t p = first; p != std::string::npos && n < 200; ++n) {
        size_t end = xml.find("</" + item, p);
        if (end == std::string::npos) end = xml.size();
        std::string title, url, date, body;
        xml_element(xml, "title", p, end, title);
        if (atom) {
            // <link rel="alternate" href="..."/>: the story (other rels are the feed itself, comments...)
            for (size_t l = xml.find("<link", p); l != std::string::npos && l < end; l = xml.find("<link", l + 1)) {
                size_t gt = xml.find('>', l);
                if (gt == std::string::npos) break;
                Attrs a(xml.substr(l + 1, gt - l - 1));
                std::string rel = lower(a.get("rel"));
                if (rel.empty() || rel == "alternate") {
                    url = a.get("href");
                    break;
                }
                if (url.empty()) url = a.get("href");
            }
        } else if (!xml_element(xml, "link", p, end, url) || trim(url).empty()) {
            xml_element(xml, "guid", p, end, url);
            if (url.find("://") == std::string::npos) url.clear();
        }
        for (const char* d : {"pubDate", "updated", "published", "dc:date"})
            if (date.empty()) xml_element(xml, d, p, end, date);
        for (const char* d : {"description", "summary", "content:encoded", "content"})
            if (trim(body).empty()) xml_element(xml, d, p, end, body);
        title = trim(plain_summary(title, 200));
        url = trim(url);
        if (title.empty()) title = url.empty() ? "(untitled)" : short_url(url);
        Block hb;
        hb.kind = Block::Heading;
        hb.level = 3;
        int link = -1;
        if (!url.empty()) {
            link = int(doc.links.size());
            doc.links.push_back(url);
        }
        hb.runs.push_back({title, Style::H3, link, -1});
        doc.blocks.push_back(std::move(hb));
        date = trim(date);
        // "Tue, 03 Jun 2025 09:00:00 +0000" -> "Tue, 03 Jun 2025"; "2025-06-03T09:00:00Z" -> "2025-06-03"
        size_t tcut = date.find('T');
        if (tcut == 10) date.erase(tcut);
        else if (date.size() > 16 && date[3] == ',') date.erase(16);
        std::string sum = plain_summary(body, 280);
        if (!date.empty()) {
            Block b;
            b.runs.push_back({trim(date), Style::Muted, -1, -1});
            doc.blocks.push_back(std::move(b));
        }
        if (!sum.empty()) {
            Block b;
            b.runs.push_back({sum, Style::Body, -1, -1});
            doc.blocks.push_back(std::move(b));
        }
        p = xml.find("<" + item, end);
    }
    if (n == 0) {
        Block b;
        b.runs.push_back({"This feed has no stories.", Style::Muted, -1, -1});
        doc.blocks.push_back(std::move(b));
    }
    std::string t = doc.title;
    finish(doc);
    if (!t.empty()) doc.title = fold(t);
    return doc;
}

Doc parse_text(const std::string& text) {
    Doc doc;
    Block b;
    b.kind = Block::Pre;
    std::string t = expand_tabs(text);
    while (!t.empty() && t.back() == '\n') t.pop_back();
    b.runs.push_back({t, Style::Body, -1});
    doc.blocks.push_back(std::move(b));
    fold_doc(doc);
    return doc;
}

std::string slug(const std::string& heading) {
    std::string out;
    for (char ch : lower(trim(heading))) {
        if (std::isalnum((unsigned char)ch) || ch == '-' || ch == '_' || uint8_t(ch) >= 0x80) out += ch;
        else if (ch == ' ') out += '-';
    }
    return out;
}

std::string decode_entities(const std::string& s) {
    if (s.find('&') == std::string::npos) return s;
    static const std::map<std::string, uint32_t> named = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0},
        {"copy", 0xA9}, {"reg", 0xAE}, {"middot", 0xB7}, {"mdash", 0x2014}, {"ndash", 0x2013},
        {"hellip", 0x2026}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D},
        {"bull", 0x2022}, {"times", 0xD7}, {"rarr", 0x2192}, {"larr", 0x2190}, {"deg", 0xB0},
        {"trade", 0x2122}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"euro", 0x20AC}, {"sbquo", 0x201A},
        {"bdquo", 0x201E}, {"dagger", 0x2020}, {"permil", 0x2030}, {"lsaquo", 0x2039}, {"rsaquo", 0x203A},
        {"ensp", 0x2002}, {"emsp", 0x2003}, {"thinsp", 0x2009}, {"zwnj", 0x200C}, {"zwj", 0x200D},
        {"uarr", 0x2191}, {"darr", 0x2193}, {"harr", 0x2194}, {"minus", 0x2212}, {"check", 0x2713},
        {"rArr", 0x21D2}, {"lArr", 0x21D0}, {"hArr", 0x21D4}, {"le", 0x2264}, {"ge", 0x2265}, {"ne", 0x2260},
        {"asymp", 0x2248}, {"infin", 0x221E}, {"radic", 0x221A}, {"prime", 0x2032}, {"Prime", 0x2033},
        {"frasl", 0x2044}, {"sdot", 0x22C5}, {"lowast", 0x2217}, {"Dagger", 0x2021}, {"circ", 0x2C6},
        {"tilde", 0x2DC}, {"OElig", 0x152}, {"oelig", 0x153}, {"Scaron", 0x160}, {"scaron", 0x161},
        {"Yuml", 0x178}, {"fnof", 0x192}, {"lrm", 0x200E}, {"rlm", 0x200F}, {"star", 0x2606}, {"starf", 0x2605},
        {"hyphen", 0x2010}, {"dash", 0x2010}, {"nbsp", 0xA0}, {"NewLine", '\n'}, {"Tab", ' '}, {"colon", ':'},
        {"comma", ','}, {"period", '.'}, {"excl", '!'}, {"quest", '?'}, {"num", '#'}, {"percnt", '%'},
        {"lpar", '('}, {"rpar", ')'}, {"lsqb", '['}, {"rsqb", ']'}, {"lbrace", '{'}, {"rbrace", '}'},
        {"sol", '/'}, {"bsol", '\\'}, {"vert", '|'}, {"equals", '='}, {"plus", '+'}, {"ast", '*'},
        {"commat", '@'}, {"dollar", '$'}, {"semi", ';'}, {"lowbar", '_'}, {"grave", '`'}, {"Hat", '^'},
        {"alpha", 0x3B1}, {"beta", 0x3B2}, {"gamma", 0x3B3}, {"delta", 0x3B4}, {"epsilon", 0x3B5},
        {"lambda", 0x3BB}, {"mu", 0x3BC}, {"pi", 0x3C0}, {"sigma", 0x3C3}, {"tau", 0x3C4}, {"phi", 0x3C6},
        {"omega", 0x3C9}, {"theta", 0x3B8}, {"Delta", 0x394}, {"Omega", 0x3A9}, {"Sigma", 0x3A3}, {"Pi", 0x3A0},
        // the rest of Latin-1, which the font has
        {"iexcl", 0xA1}, {"cent", 0xA2}, {"pound", 0xA3}, {"curren", 0xA4}, {"yen", 0xA5}, {"brvbar", 0xA6},
        {"sect", 0xA7}, {"uml", 0xA8}, {"ordf", 0xAA}, {"not", 0xAC}, {"shy", 0xAD}, {"macr", 0xAF}, {"plusmn", 0xB1},
        {"sup2", 0xB2}, {"sup3", 0xB3}, {"acute", 0xB4}, {"micro", 0xB5}, {"para", 0xB6}, {"cedil", 0xB8},
        {"sup1", 0xB9}, {"ordm", 0xBA}, {"frac14", 0xBC}, {"frac12", 0xBD}, {"frac34", 0xBE}, {"iquest", 0xBF},
        {"Agrave", 0xC0}, {"Aacute", 0xC1}, {"Acirc", 0xC2}, {"Atilde", 0xC3}, {"Auml", 0xC4}, {"Aring", 0xC5},
        {"AElig", 0xC6}, {"Ccedil", 0xC7}, {"Egrave", 0xC8}, {"Eacute", 0xC9}, {"Ecirc", 0xCA}, {"Euml", 0xCB},
        {"Igrave", 0xCC}, {"Iacute", 0xCD}, {"Icirc", 0xCE}, {"Iuml", 0xCF}, {"ETH", 0xD0}, {"Ntilde", 0xD1},
        {"Ograve", 0xD2}, {"Oacute", 0xD3}, {"Ocirc", 0xD4}, {"Otilde", 0xD5}, {"Ouml", 0xD6}, {"Oslash", 0xD8},
        {"Ugrave", 0xD9}, {"Uacute", 0xDA}, {"Ucirc", 0xDB}, {"Uuml", 0xDC}, {"Yacute", 0xDD}, {"THORN", 0xDE},
        {"szlig", 0xDF}, {"agrave", 0xE0}, {"aacute", 0xE1}, {"acirc", 0xE2}, {"atilde", 0xE3}, {"auml", 0xE4},
        {"aring", 0xE5}, {"aelig", 0xE6}, {"ccedil", 0xE7}, {"egrave", 0xE8}, {"eacute", 0xE9}, {"ecirc", 0xEA},
        {"euml", 0xEB}, {"igrave", 0xEC}, {"iacute", 0xED}, {"icirc", 0xEE}, {"iuml", 0xEF}, {"eth", 0xF0},
        {"ntilde", 0xF1}, {"ograve", 0xF2}, {"oacute", 0xF3}, {"ocirc", 0xF4}, {"otilde", 0xF5}, {"ouml", 0xF6},
        {"divide", 0xF7}, {"oslash", 0xF8}, {"ugrave", 0xF9}, {"uacute", 0xFA}, {"ucirc", 0xFB}, {"uuml", 0xFC},
        {"yacute", 0xFD}, {"thorn", 0xFE}, {"yuml", 0xFF}};
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            size_t e = s.find(';', i);
            if (e != std::string::npos && e - i <= 10) {
                std::string n = s.substr(i + 1, e - i - 1);
                uint32_t cp = 0;
                if (n.size() > 1 && n[0] == '#') {
                    bool hex = n[1] == 'x' || n[1] == 'X';
                    std::string digits = n.substr(hex ? 2 : 1);
                    bool ok = !digits.empty();
                    for (char ch : digits)
                        if (!(hex ? std::isxdigit((unsigned char)ch) : std::isdigit((unsigned char)ch))) ok = false;
                    if (ok) cp = uint32_t(std::stoul(digits, nullptr, hex ? 16 : 10));
                } else {
                    auto it = named.find(n);
                    if (it != named.end()) cp = it->second;
                }
                if (cp && cp < 0x110000) {
                    put_utf8(out, cp);
                    i = e;
                    continue;
                }
            }
        }
        out += s[i];
    }
    return out;
}


// ---- forms ---------------------------------------------------------------------------

std::string field_href(int field) { return "zs-field:" + std::to_string(field); }

int href_field(const std::string& href) {
    if (!starts_with(href, "zs-field:")) return -1;
    return std::atoi(href.c_str() + 9);
}

std::string field_text(const Field& f) {
    const std::string nb = "\xC2\xA0";   // no-break space: a control never wraps in the middle
    auto box = [&](std::string v, size_t min) {
        size_t n = 0;
        for (size_t i = 0; i < v.size();) {
            next_cp(v, i);
            if (++n == 24 && i < v.size()) {
                v.erase(i);
                v += "\xE2\x80\xA6";
                break;
            }
        }
        std::string out = "[";
        for (char ch : v) {
            if (ch == ' ') out += nb;
            else if (ch == '\n' || ch == '\r' || ch == '\t') out += nb;
            else out += ch;
        }
        for (; n < min; ++n) out += nb;
        return fold(out + "]");
    };
    switch (f.type) {
        case Field::Text:
        case Field::TextArea: return box(f.value, 14);
        case Field::Password: return box(std::string(std::min<size_t>(f.value.size(), 24), '*'), 14);
        case Field::Checkbox: return f.checked ? "[x]" : "[" + nb + "]";
        case Field::Radio: return f.checked ? "(*)" : "(" + nb + ")";
        case Field::Submit: {
            std::string l;
            for (char ch : f.label) l += ch == ' ' ? nb : std::string(1, ch);
            return fold("[" + nb + l + nb + "]");
        }
        case Field::Select: {
            std::string l = f.options.empty() ? "" : f.options[size_t(f.selected)].first;
            std::string o;
            for (char ch : l) o += ch == ' ' ? nb : std::string(1, ch);
            return fold("[" + o + nb + "v]");
        }
        case Field::File: {
            std::string l = f.value.empty() ? "Choose a file" : f.value.substr(f.value.rfind('/') + 1);
            std::string o;
            for (char ch : l) o += ch == ' ' ? nb : std::string(1, ch);
            return fold("[" + nb + o + nb + "]");
        }
        case Field::Hidden: break;
    }
    return "";
}

void update_field(Doc& doc, int field) {
    const Field& f = doc.fields[size_t(field)];
    if (!f.shown) return;
    std::string t = field_text(f);
    for (auto& b : doc.blocks)
        for (auto& r : b.runs)
            if (r.link == f.link && r.link >= 0) r.text = t;
}

void toggle_field(Doc& doc, int field) {
    Field& f = doc.fields[size_t(field)];
    if (f.type == Field::Checkbox) {
        f.checked = !f.checked;
    } else if (f.type == Field::Radio) {
        for (size_t i = 0; i < doc.fields.size(); ++i) {
            Field& o = doc.fields[i];
            if (o.type == Field::Radio && o.form == f.form && o.name == f.name && o.checked && int(i) != field) {
                o.checked = false;
                update_field(doc, int(i));
            }
        }
        f.checked = true;
    }
    update_field(doc, field);
}

int text_fields(const Doc& doc, int form) {
    int n = 0;
    for (auto& f : doc.fields)
        if (f.form == form && (f.type == Field::Text || f.type == Field::Password || f.type == Field::TextArea)) ++n;
    return n;
}

std::string form_encode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char ch : s) {
        if (std::isalnum(ch) || ch == '*' || ch == '-' || ch == '.' || ch == '_') {
            out += char(ch);
        } else if (ch == ' ') {
            out += '+';
        } else if (ch == '\n') {
            out += "%0D%0A";
        } else if (ch != '\r') {
            out += '%';
            out += hex[ch >> 4];
            out += hex[ch & 15];
        }
    }
    return out;
}

Submission submit_form(const Doc& doc, int form, int submitter, const std::string& page_url) {
    Submission s;
    if (form < 0 || size_t(form) >= doc.forms.size()) return s;
    const Form& fm = doc.forms[size_t(form)];
    if (submitter < 0)   // Enter in a text box: as if its first button was pressed
        for (size_t i = 0; i < doc.fields.size(); ++i)
            if (doc.fields[i].form == form && doc.fields[i].type == Field::Submit) {
                submitter = int(i);
                break;
            }
    std::string q;
    auto add = [&](const std::string& n, const std::string& v, bool file = false) {
        if (n.empty()) return;
        if (file && fm.post && fm.multipart) {
            if (!v.empty()) s.parts.push_back({n, v, true});
            return;
        }
        std::string value = file ? v.substr(v.rfind('/') + 1) : v;   // not multipart: only the file's name goes
        s.parts.push_back({n, value, false});
        if (!q.empty()) q += '&';
        q += form_encode(n) + "=" + form_encode(value);
    };
    for (size_t i = 0; i < doc.fields.size(); ++i) {
        const Field& f = doc.fields[i];
        if (f.form != form) continue;
        switch (f.type) {
            case Field::Submit:
                if (int(i) == submitter) add(f.name, f.value);
                break;
            case Field::Checkbox:
            case Field::Radio:
                if (f.checked) add(f.name, f.value);
                break;
            case Field::Select:
                if (!f.options.empty()) add(f.name, f.options[size_t(f.selected)].second);
                break;
            case Field::File: add(f.name, f.value, true); break;
            default: add(f.name, f.value); break;
        }
    }
    std::string base = page_url;
    split_fragment(base);
    std::string url = resolve_url(base, fm.action.empty() ? base : fm.action);
    split_fragment(url);
    if (fm.post) {
        s.is_post = true;
        s.multipart = fm.multipart;
        s.post = q;
        s.url = url;
    } else {
        size_t qm = url.find('?');
        if (qm != std::string::npos) url.erase(qm);
        s.url = url + "?" + q;
    }
    return s;
}

// ---- text encoding ----------------------------------------------------------------

namespace {

bool valid_utf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        uint8_t c = uint8_t(s[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        int n = (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xE ? 2 : (c >> 3) == 0x1E ? 3 : -1;
        if (n < 0 || i + size_t(n) >= s.size()) return false;
        for (int k = 1; k <= n; ++k)
            if ((uint8_t(s[i + size_t(k)]) & 0xC0) != 0x80) return false;
        i += size_t(n) + 1;
    }
    return true;
}

std::string charset_in(const std::string& text) {
    std::string l = lower(text);
    size_t c = l.find("charset");
    if (c == std::string::npos) return "";
    c += 7;
    while (c < l.size() && (l[c] == ' ' || l[c] == '=' || l[c] == '"' || l[c] == '\'')) ++c;
    size_t e = c;
    while (e < l.size() && (std::isalnum((unsigned char)l[e]) || l[e] == '-' || l[e] == '_')) ++e;
    return l.substr(c, e - c);
}

}  // namespace

std::string to_utf8(const std::string& body, const std::string& content_type) {
    std::string cs = charset_in(content_type);
    if (cs.empty()) cs = charset_in(body.substr(0, std::min<size_t>(body.size(), 2048)));
    bool latin = cs == "iso-8859-1" || cs == "latin1" || cs == "iso-8859-15" || cs == "windows-1252" ||
                 cs == "cp1252" || cs == "iso8859-1" || cs == "l1";
    if (!latin && (cs == "utf-8" || cs == "utf8" || valid_utf8(body))) return body;
    // Windows-1252: Latin-1 with punctuation in 0x80..0x9F
    static const uint16_t w[32] = {0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                   0x2039, 0x0152, 0, 0x017D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                   0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};
    std::string out;
    out.reserve(body.size() + body.size() / 8);
    for (unsigned char ch : body) {
        if (ch < 0x80) out += char(ch);
        else if (ch < 0xA0) put_utf8(out, w[ch - 0x80] ? w[ch - 0x80] : '?');
        else put_utf8(out, ch);
    }
    return out;
}

// ---- layout ------------------------------------------------------------------------

namespace {

struct Wrapper {
    const Metrics& m;
    int width;
    std::vector<Line>& out;
    size_t block;

    Line line;
    int x = 0, x_next = 0;
    bool has_word = false;

    void start(int first_x, int next_x) {
        line = Line{};
        line.block = block;
        x = first_x;
        x_next = next_x;
        has_word = false;
    }

    void put(const std::string& t, Style st, int link, int w) {
        if (!line.pieces.empty() && line.pieces.back().style == st && line.pieces.back().link == link)
            line.pieces.back().text += t;
        else
            line.pieces.push_back({t, st, link, x});
        x += w;
        line.h = std::max(line.h, m.height(st));
    }

    void end_line() {
        // trailing spaces would only make a focused link's box wider
        while (!line.pieces.empty()) {
            auto& t = line.pieces.back().text;
            t.erase(t.find_last_not_of(' ') + 1);
            if (!t.empty()) break;
            line.pieces.pop_back();
        }
        if (line.h == 0) line.h = m.height(Style::Body);
        line.th = line.h;
        out.push_back(line);
        size_t b = line.block;
        bool shade = line.shade, bar = line.bar;
        line = Line{};
        line.block = b;
        line.shade = shade;
        line.bar = bar;
        x = x_next;
        has_word = false;
    }

    void word(const std::string& w, Style st, int link) {
        int ww = m.width(w, st);
        if (has_word && x + ww > width) end_line();
        if (x + ww <= width) {
            put(w, st, link, ww);
            has_word = true;
            return;
        }
        // longer than a whole line (a long URL): break between characters
        std::string part;
        int pw = 0;
        for (size_t i = 0; i < w.size();) {
            size_t s = i;
            next_cp(w, i);
            std::string ch = w.substr(s, i - s);
            int cw = m.width(ch, st);
            if (x + pw + cw > width && !part.empty()) {
                put(part, st, link, pw);
                end_line();
                part.clear();
                pw = 0;
            }
            part += ch;
            pw += cw;
        }
        if (!part.empty()) {
            put(part, st, link, pw);
            has_word = true;
        }
    }

    void space(Style st, int link) {
        if (!has_word) return;
        int sw = m.width(" ", st);
        if (x + sw <= width) put(" ", st, link, sw);
    }

    void runs(const std::vector<Run>& rs) {
        for (auto& r : rs) {
            const std::string& t = r.text;
            for (size_t i = 0; i < t.size();) {
                if (t[i] == ' ' || t[i] == '\n') {
                    space(r.style, r.link);
                    ++i;
                    continue;
                }
                size_t e = t.find_first_of(" \n", i);
                if (e == std::string::npos) e = t.size();
                word(t.substr(i, e - i), r.style, r.link);
                i = e;
            }
        }
    }
};

}  // namespace

std::vector<Line> layout(const Doc& doc, int width, const Metrics& m) {
    std::vector<Line> out;
    const int kIndent = 14, kGap = 6, kTight = 2;
    auto gap_after = [&](int g) {
        if (!out.empty()) out.back().h += g;
    };

    for (size_t bi = 0; bi < doc.blocks.size(); ++bi) {
        const Block& b = doc.blocks[bi];
        const Block* next = bi + 1 < doc.blocks.size() ? &doc.blocks[bi + 1] : nullptr;
        Wrapper w{m, width, out, bi, Line{}, 0, 0, false};

        switch (b.kind) {
            case Block::Rule: {
                Line l;
                l.block = bi;
                l.h = l.th = 9;
                l.rule = true;
                out.push_back(l);
                break;
            }
            case Block::Image: {
                const Image& img = doc.images[size_t(b.image)];
                int iw = 0, ih = 0;
                int ind = b.level * kIndent;
                if (m.image_size && m.image_size(b.image, iw, ih) && iw > 0 && ih > 0) {
                    iw = std::min(iw, width - ind);
                    // centred in the space it has; drawn as strips, one per line
                    int ix = ind + std::max(0, (width - ind - iw) / 2);
                    for (int y = 0; y < ih; y += kImageStrip) {
                        Line l;
                        l.block = bi;
                        l.h = l.th = std::min(kImageStrip, ih - y);
                        l.image = b.image;
                        l.image_y = y;
                        l.image_x = ix;
                        l.image_w = iw;
                        l.image_h = ih;
                        l.link = img.link;
                        out.push_back(l);
                    }
                    gap_after(kGap);
                } else if (!b.runs.empty() && !blank(b.runs[0].text)) {
                    w.start(ind, ind);
                    w.runs({{"[image: " + b.runs[0].text + "]", Style::Muted, img.link, -1}});
                    w.end_line();
                    gap_after(kGap);
                }
                break;
            }
            case Block::Heading: {
                if (bi > 0) gap_after(4);
                Style hs = b.level == 1 ? Style::H1 : b.level == 2 ? Style::H2 : Style::H3;
                std::vector<Run> rs = b.runs;
                for (auto& r : rs)
                    if (r.style != Style::Code && r.style != Style::Muted) r.style = hs;
                w.start(0, 0);
                w.runs(rs);
                w.end_line();
                if (b.level <= 2) {
                    out.back().rule = true;
                    out.back().h += 3;
                }
                gap_after(4);
                break;
            }
            case Block::Para:
            case Block::Quote: {
                int ind = b.kind == Block::Quote ? 10 : b.level * kIndent;
                w.start(ind, ind);
                w.line.bar = b.kind == Block::Quote;
                w.runs(b.runs);
                w.end_line();
                gap_after(kGap);
                break;
            }
            case Block::Item: {
                int ind = b.level * kIndent;
                int bw = b.runs.empty() ? 0 : m.width(b.runs[0].text, b.runs[0].style);
                w.start(ind, ind + bw);
                if (!b.runs.empty()) w.put(b.runs[0].text, b.runs[0].style, -1, bw);
                std::vector<Run> rest(b.runs.begin() + (b.runs.empty() ? 0 : 1), b.runs.end());
                w.has_word = false;
                w.runs(rest);
                w.end_line();
                bool more = next && (next->kind == Block::Item || (next->kind == Block::Para && next->level > 0) ||
                                     (next->kind == Block::Pre && next->level > 0));
                gap_after(more ? kTight : kGap);
                break;
            }
            case Block::Row: {
                w.start(0, 12);
                w.runs(b.runs);
                w.end_line();
                gap_after(next && next->kind == Block::Row ? kTight + 1 : kGap);
                break;
            }
            case Block::Pre: {
                // Line by line, keeping indentation; long lines wrap at the
                // character that doesn't fit (code has no word boundaries
                // worth keeping on a 320 px screen).
                const Run& r = b.runs.empty() ? Run{} : b.runs[0];
                int ind = b.level * kIndent + (b.code ? 4 : 0);
                int right = width - (b.code ? 4 : 0);
                const std::string& t = r.text;
                for (size_t i = 0; i <= t.size();) {
                    size_t e = t.find('\n', i);
                    if (e == std::string::npos) e = t.size();
                    std::string src = t.substr(i, e - i);
                    Line l;
                    l.block = bi;
                    l.shade = b.code;
                    l.h = l.th = m.height(r.style);
                    std::string cur;
                    int x = ind, cw_sum = 0;
                    for (size_t k = 0; k < src.size();) {
                        size_t s = k;
                        next_cp(src, k);
                        std::string ch = src.substr(s, k - s);
                        int cw = m.width(ch, r.style);
                        if (x + cw_sum + cw > right && !cur.empty()) {
                            l.pieces.push_back({cur, r.style, -1, x});
                            out.push_back(l);
                            l.pieces.clear();
                            cur.clear();
                            cw_sum = 0;
                            x = ind + 8;   // continuation, a little further in
                        }
                        cur += ch;
                        cw_sum += cw;
                    }
                    if (!cur.empty()) l.pieces.push_back({cur, r.style, -1, x});
                    out.push_back(l);
                    i = e + 1;
                }
                gap_after(kGap);
                break;
            }
        }
    }
    return out;
}

// ---- addresses ------------------------------------------------------------------------

namespace {

struct Url {
    std::string scheme, host, path, query, frag;
};

bool has_scheme(const std::string& s) {
    size_t i = 0;
    if (s.empty() || !std::isalpha((unsigned char)s[0])) return false;
    while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '+' || s[i] == '.' || s[i] == '-')) ++i;
    return i < s.size() && s[i] == ':';
}

Url parse_url(const std::string& u) {
    Url r;
    std::string s = u;
    size_t h = s.find('#');
    if (h != std::string::npos) {
        r.frag = s.substr(h + 1);
        s.erase(h);
    }
    size_t q = s.find('?');
    if (q != std::string::npos) {
        r.query = s.substr(q + 1);
        s.erase(q);
    }
    size_t c = s.find("://");
    if (c != std::string::npos && has_scheme(s)) {
        r.scheme = lower(s.substr(0, c));
        size_t p = s.find('/', c + 3);
        r.host = s.substr(c + 3, p == std::string::npos ? std::string::npos : p - c - 3);
        r.path = p == std::string::npos ? "/" : s.substr(p);
    } else {
        r.path = s;
    }
    return r;
}

std::string normalize_path(const std::string& p) {
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= p.size()) {
        size_t e = p.find('/', i);
        if (e == std::string::npos) e = p.size();
        std::string seg = p.substr(i, e - i);
        if (seg == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (seg != "." && !seg.empty()) {
            parts.push_back(seg);
        }
        i = e + 1;
    }
    std::string out;
    for (auto& s : parts) out += "/" + s;
    bool dir = !p.empty() && (p.back() == '/' || (p.size() >= 2 && p.compare(p.size() - 2, 2, "/.") == 0) ||
                              (p.size() >= 3 && p.compare(p.size() - 3, 3, "/..") == 0));
    if (out.empty() || dir) out += "/";
    return out;
}

std::string join(const Url& u) {
    std::string s = u.scheme + "://" + u.host + u.path;
    if (!u.query.empty()) s += "?" + u.query;
    if (!u.frag.empty()) s += "#" + u.frag;
    return s;
}

std::string extension(const std::string& url) {
    Url u = parse_url(url);
    size_t slash = u.path.rfind('/');
    std::string name = u.path.substr(slash == std::string::npos ? 0 : slash + 1);
    size_t dot = name.rfind('.');
    return dot == std::string::npos ? "" : lower(name.substr(dot + 1));
}

}  // namespace

std::string resolve_url(const std::string& base, const std::string& ref_in) {
    std::string ref = trim(ref_in);
    if (ref.empty()) return base;
    if (has_scheme(ref)) return ref;
    Url b = parse_url(base);
    if (starts_with(ref, "//")) return b.scheme + ":" + ref;
    if (ref[0] == '#') {
        b.frag = ref.substr(1);
        return join(b);
    }
    Url r = parse_url(ref);
    b.frag = r.frag;
    b.query = r.query;
    if (ref[0] == '?') {
        return join(b);
    }
    if (r.path.empty()) return join(b);
    if (r.path[0] == '/') {
        b.path = normalize_path(r.path);
    } else {
        size_t slash = b.path.rfind('/');
        std::string dir = slash == std::string::npos ? "/" : b.path.substr(0, slash + 1);
        b.path = normalize_path(dir + r.path);
    }
    return join(b);
}

std::string rewrite_url(const std::string& url) {
    Url u = parse_url(url);
    // Wikipedia: its mobile layout. The desktop page puts about 100 language
    // links (a drop-down its style sheet hides) between the title and the
    // article; with useformat=mobile the article and its first picture come
    // straight after the title. en.m.wikipedia.org now redirects to the desktop
    // page, so the parameter goes on the main address.
    const std::string wp = ".wikipedia.org";
    if ((u.scheme == "https" || u.scheme == "http") && u.host.size() > wp.size() &&
        u.host.compare(u.host.size() - wp.size(), wp.size(), wp) == 0 && u.path.compare(0, 6, "/wiki/") == 0 &&
        u.query.find("useformat=") == std::string::npos) {
        std::string host = u.host;
        size_t m = host.find(".m.wikipedia.org");
        if (m != std::string::npos) host.erase(m, 2);
        return "https://" + host + u.path + "?" + (u.query.empty() ? "" : u.query + "&") + "useformat=mobile" +
               (u.frag.empty() ? "" : "#" + u.frag);
    }
    if ((u.scheme != "https" && u.scheme != "http") || (u.host != "github.com" && u.host != "www.github.com"))
        return url;
    std::vector<std::string> seg;
    for (size_t i = 1; i <= u.path.size();) {
        size_t e = u.path.find('/', i);
        if (e == std::string::npos) e = u.path.size();
        if (e > i) seg.push_back(u.path.substr(i, e - i));
        i = e + 1;
    }
    std::string raw = "https://raw.githubusercontent.com/";
    std::string frag = u.frag.empty() ? "" : "#" + u.frag;
    if (seg.size() == 2) return raw + seg[0] + "/" + seg[1] + "/HEAD/README.md" + frag;
    if (seg.size() >= 4 && (seg[2] == "blob" || seg[2] == "raw" || seg[2] == "tree")) {
        std::string path;
        for (size_t i = 4; i < seg.size(); ++i) path += "/" + seg[i];
        if (seg[2] == "tree") path += "/README.md";
        if (path.empty()) return url;
        return raw + seg[0] + "/" + seg[1] + "/" + seg[3] + path + frag;
    }
    return url;
}

std::string typed_url(const std::string& typed, const std::string& home) {
    std::string t = trim(typed);
    if (t.empty()) return "";
    if (looks_like_search(t)) return search_url(t);
    if (t.find("://") != std::string::npos) return t;
    if (t[0] == '/') return "file://" + t;
    if (t[0] == '~') return "file://" + home + t.substr(1);
    size_t slash = t.find('/');
    std::string first = t.substr(0, slash);
    bool simple = true;
    for (char ch : t)
        if (!(std::isalnum((unsigned char)ch) || ch == '-' || ch == '_' || ch == '.' || ch == '/')) simple = false;
    if (simple && slash != std::string::npos && slash + 1 < t.size() && first.find('.') == std::string::npos &&
        first != "localhost")
        return "https://github.com/" + t;   // owner/repo, owner/repo/blob/main/x.md
    return "https://" + t;
}

std::string split_fragment(std::string& url) {
    size_t h = url.find('#');
    if (h == std::string::npos) return "";
    std::string f = url.substr(h + 1);
    url.erase(h);
    return f;
}

std::string short_url(const std::string& url) {
    std::string s = url;
    split_fragment(s);
    if (starts_with(s, "https://raw.githubusercontent.com/")) {
        // owner/repo/ref/path -> github.com/owner/repo/path
        std::string rest = s.substr(34);
        size_t a = rest.find('/'), b = a == std::string::npos ? a : rest.find('/', a + 1);
        size_t c = b == std::string::npos ? b : rest.find('/', b + 1);
        if (c != std::string::npos) return "github.com/" + rest.substr(0, b) + rest.substr(c);
    }
    size_t c = s.find("://");
    if (c != std::string::npos) s = s.substr(c + 3);
    if (starts_with(s, "www.")) s = s.substr(4);
    return s;
}

bool media_by_name(const std::string& url) {
    static const char* const exts[] = {"mp3", "m4a", "aac", "ogg", "oga", "opus", "wav", "flac", "mp4", "m4v",
                                       "mkv", "webm", "mov", "avi", "ogv", "m3u8", "m3u", "pls"};
    std::string e = extension(url);
    for (auto x : exts)
        if (e == x) return true;
    return false;
}

std::string download_name(const std::string& url, const std::string& content_type) {
    Url u = parse_url(url);
    std::string raw = u.path.substr(u.path.rfind('/') == std::string::npos ? 0 : u.path.rfind('/') + 1), name;
    for (size_t i = 0; i < raw.size(); ++i) {   // %20 and friends
        if (raw[i] == '%' && i + 2 < raw.size() && std::isxdigit((unsigned char)raw[i + 1]) &&
            std::isxdigit((unsigned char)raw[i + 2])) {
            name += char(std::stoi(raw.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            name += raw[i];
        }
    }
    for (auto& ch : name)
        if (ch == '/' || ch == '\\' || uint8_t(ch) < 0x20 || ch == 0x7F) ch = '_';
    while (!name.empty() && (name[0] == '.' || name[0] == ' ' || name[0] == '-')) name.erase(0, 1);
    if (name.size() > 120) name.erase(0, name.size() - 120);
    if (name.empty()) name = "download";
    if (name.find('.') == std::string::npos) {
        std::string ct = lower(content_type);
        static const char* const types[][2] = {
            {"html", ".html"}, {"pdf", ".pdf"}, {"png", ".png"}, {"jpeg", ".jpg"}, {"gif", ".gif"},
            {"webp", ".webp"}, {"svg", ".svg"}, {"zip", ".zip"}, {"json", ".json"}, {"mpeg", ".mp3"},
            {"mp4", ".mp4"}, {"markdown", ".md"}, {"xml", ".xml"}, {"text/plain", ".txt"}};
        for (auto& t : types)
            if (ct.find(t[0]) != std::string::npos) {
                name += t[1];
                break;
            }
    }
    return name;
}

bool image_by_name(const std::string& url) {
    std::string e = extension(url);
    return e == "png" || e == "jpg" || e == "jpeg" || e == "gif" || e == "bmp";
}

size_t search_results_start(const Doc& doc, const std::string& url) {
    Url u = parse_url(url);
    bool lite = u.host == "lite.duckduckgo.com" || u.host == "html.duckduckgo.com" ||
                ((u.host == "duckduckgo.com" || u.host == "www.duckduckgo.com") &&
                 (u.path.compare(0, 5, "/lite") == 0 || u.path.compare(0, 5, "/html") == 0));
    if (!lite) return 0;
    for (size_t i = 0; i < doc.blocks.size(); ++i) {
        std::string t;
        for (const Run& r : doc.blocks[i].runs) t += r.text;
        t = trim(t);
        if (t.compare(0, 11, "Zero-click ") == 0 || (t.size() > 2 && t[0] == '1' && t[1] == '.' && t[2] == ' '))
            return i;
    }
    return 0;
}

std::string search_url(const std::string& query) {
    return "https://lite.duckduckgo.com/lite/?q=" + form_encode(trim(query));
}

bool looks_like_search(const std::string& typed) {
    std::string t = trim(typed);
    if (t.empty() || t.find("://") != std::string::npos || t[0] == '/' || t[0] == '~') return false;
    if (t.find(' ') != std::string::npos) return true;   // "cheap flights"
    // one word: an address if it has a dot ("example.com") or a slash (owner/repo), or is localhost
    return t.find('.') == std::string::npos && t.find('/') == std::string::npos && t.find(':') == std::string::npos &&
           lower(t) != "localhost";
}

bool unsupported_by_name(const std::string& url) {
    static const char* const exts[] = {"webp", "svg", "ico", "avif", "mp3", "m4a", "aac", "opus", "webm", "mov", "avi",
                                       "mp4", "mkv", "ogg", "wav", "flac", "zip", "gz", "tgz", "bz2", "xz", "zst", "tar",
                                       "rar", "deb", "rpm", "apk", "exe", "dmg", "img", "iso", "bin", "pdf", "epub",
                                       "docx", "xlsx", "pptx", "odt", "so", "7z", "woff", "woff2", "ttf", "wsz"};
    std::string e = extension(url);
    for (auto x : exts)
        if (e == x) return true;
    return false;
}

Kind content_kind(const std::string& url, const std::string& content_type, const std::string& body) {
    std::string ext = extension(url), ct = lower(content_type);
    if (ext == "md" || ext == "markdown" || ext == "mdown" || ext == "mkd" || ct.find("markdown") != std::string::npos)
        return Kind::Markdown;
    if (ct.find("html") != std::string::npos) return Kind::Html;
    if (ct.find("xml") != std::string::npos || ct.empty() || ext == "rss" || ext == "atom" || ext == "xml") {
        std::string start = lower(body.substr(0, 2048));
        if (start.find("<rss") != std::string::npos || start.find("<feed") != std::string::npos ||
            start.find("<rdf:rdf") != std::string::npos)
            return Kind::Feed;
    }
    if (ext == "html" || ext == "htm" || ext == "xhtml") return Kind::Html;
    if (starts_with(ct, "image/") || starts_with(ct, "audio/") || starts_with(ct, "video/") ||
        ct.find("zip") != std::string::npos || ct.find("octet-stream") != std::string::npos ||
        ct.find("pdf") != std::string::npos)
        return Kind::Unsupported;
    size_t n = std::min<size_t>(body.size(), 4096);
    if (std::memchr(body.data(), 0, n)) return Kind::Unsupported;
    std::string head = lower(trim(body.substr(0, 512)));
    if (starts_with(head, "<!doctype html") || starts_with(head, "<html")) return Kind::Html;
    return Kind::Text;
}

}  // namespace zs::web
