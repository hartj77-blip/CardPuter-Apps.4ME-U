// A small JSON reader and writer for the messages the full view exchanges
// with Chromium (full.cpp). Header only; no LVGL.
#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace zs::web {

struct Json {
    enum Type : uint8_t { Null, Bool, Num, Str, Arr, Obj };
    Type type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::vector<std::pair<std::string, Json>> o;

    // A member of an object, or a null value if there is none (so lookups chain).
    const Json& operator[](const char* key) const {
        static const Json none;
        for (auto& m : o)
            if (m.first == key) return m.second;
        return none;
    }
    const Json& at(size_t i) const {
        static const Json none;
        return i < a.size() ? a[i] : none;
    }
    bool has(const char* key) const {
        for (auto& m : o)
            if (m.first == key) return true;
        return false;
    }
    std::string str(const std::string& def = "") const { return type == Str ? s : def; }
    double num(double def = 0) const { return type == Num ? n : def; }
    int integer(int def = 0) const { return type == Num ? int(n) : def; }
    bool boolean(bool def = false) const { return type == Bool ? b : def; }

    // False if the text isn't JSON.
    static bool parse(const std::string& text, Json& out) {
        size_t i = 0;
        if (!value(text, i, out, 0)) return false;
        space(text, i);
        return i == text.size();
    }

private:
    static void space(const std::string& t, size_t& i) {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) ++i;
    }
    static void utf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) {
            out += char(cp);
        } else if (cp < 0x800) {
            out += char(0xC0 | (cp >> 6));
            out += char(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += char(0xE0 | (cp >> 12));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        } else {
            out += char(0xF0 | (cp >> 18));
            out += char(0x80 | ((cp >> 12) & 0x3F));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        }
    }
    static bool hex4(const std::string& t, size_t i, uint32_t& v) {
        if (i + 4 > t.size()) return false;
        v = 0;
        for (size_t k = 0; k < 4; ++k) {
            char ch = t[i + k];
            v <<= 4;
            if (ch >= '0' && ch <= '9') v |= uint32_t(ch - '0');
            else if (ch >= 'a' && ch <= 'f') v |= uint32_t(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') v |= uint32_t(ch - 'A' + 10);
            else return false;
        }
        return true;
    }
    static bool string(const std::string& t, size_t& i, std::string& out) {
        if (i >= t.size() || t[i] != '"') return false;
        ++i;
        for (;;) {
            // the plain stretch in one go: a screen frame is 100 KB of base64
            size_t e = i;
            while (e < t.size() && t[e] != '"' && t[e] != '\\') ++e;
            out.append(t, i, e - i);
            i = e;
            if (i >= t.size()) return false;
            if (t[i] == '"') {
                ++i;
                return true;
            }
            if (++i >= t.size()) return false;
            char ch = t[i++];
            switch (ch) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    uint32_t cp;
                    if (!hex4(t, i, cp)) return false;
                    i += 4;
                    uint32_t lo;
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u' &&
                        hex4(t, i + 2, lo) && lo >= 0xDC00 && lo < 0xE000) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 6;
                    }
                    utf8(out, cp);
                    break;
                }
                default: out += ch;   // \" \\ \/
            }
        }
    }
    static bool value(const std::string& t, size_t& i, Json& out, int depth) {
        if (depth > 64) return false;
        space(t, i);
        if (i >= t.size()) return false;
        char ch = t[i];
        if (ch == '{') {
            out.type = Obj;
            ++i;
            space(t, i);
            if (i < t.size() && t[i] == '}') {
                ++i;
                return true;
            }
            for (;;) {
                space(t, i);
                std::string key;
                if (!string(t, i, key)) return false;
                space(t, i);
                if (i >= t.size() || t[i] != ':') return false;
                ++i;
                out.o.emplace_back(std::move(key), Json{});
                if (!value(t, i, out.o.back().second, depth + 1)) return false;
                space(t, i);
                if (i < t.size() && t[i] == ',') {
                    ++i;
                    continue;
                }
                if (i < t.size() && t[i] == '}') {
                    ++i;
                    return true;
                }
                return false;
            }
        }
        if (ch == '[') {
            out.type = Arr;
            ++i;
            space(t, i);
            if (i < t.size() && t[i] == ']') {
                ++i;
                return true;
            }
            for (;;) {
                out.a.emplace_back();
                if (!value(t, i, out.a.back(), depth + 1)) return false;
                space(t, i);
                if (i < t.size() && t[i] == ',') {
                    ++i;
                    continue;
                }
                if (i < t.size() && t[i] == ']') {
                    ++i;
                    return true;
                }
                return false;
            }
        }
        if (ch == '"') {
            out.type = Str;
            return string(t, i, out.s);
        }
        if (t.compare(i, 4, "true") == 0) {
            out.type = Bool;
            out.b = true;
            i += 4;
            return true;
        }
        if (t.compare(i, 5, "false") == 0) {
            out.type = Bool;
            i += 5;
            return true;
        }
        if (t.compare(i, 4, "null") == 0) {
            i += 4;
            return true;
        }
        const char* start = t.c_str() + i;
        char* end = nullptr;
        double v = std::strtod(start, &end);
        if (end == start) return false;
        out.type = Num;
        out.n = v;
        i += size_t(end - start);
        return true;
    }
};

// "say \"hi\"" with the quotes: a string as JSON (and as JavaScript).
inline std::string json_quote(const std::string& s) {
    std::string out = "\"";
    for (unsigned char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    static const char* hex = "0123456789abcdef";
                    out += "\\u00";
                    out += hex[ch >> 4];
                    out += hex[ch & 15];
                } else {
                    out += char(ch);
                }
        }
    }
    return out + "\"";
}

}  // namespace zs::web
