// Text for the screen's font: see text.h.
#include "apps/kit/text.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>

namespace zs::kit {

namespace {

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

}  // namespace zs::kit
