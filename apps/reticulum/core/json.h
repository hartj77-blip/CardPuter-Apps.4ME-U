// Reticulum: a small JSON reader and writer for the daemon's socket (one
// object per line, as Python's json module writes it: \u escapes for
// anything outside ASCII, surrogate pairs included). No library needed.
#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace zs::rns {

class Json {
public:
    enum Type { Null, Bool, Number, String, Array, Object };

    Type type() const { return t_; }
    bool is_null() const { return t_ == Null; }
    // A member (Object) or an item (Array); a null value if there's none.
    const Json& operator[](const char* key) const;
    const Json& operator[](size_t i) const;
    size_t size() const { return t_ == Array ? items_.size() : t_ == Object ? members_.size() : 0; }
    // The value, or `def` when it's another type.
    std::string str(const std::string& def = "") const { return t_ == String ? s_ : def; }
    double num(double def = 0) const { return t_ == Number ? n_ : def; }
    long integer(long def = 0) const { return t_ == Number ? long(n_) : def; }
    bool boolean(bool def = false) const { return t_ == Bool ? b_ : def; }
    const std::vector<Json>& items() const { return items_; }
    const std::vector<std::pair<std::string, Json>>& members() const { return members_; }

    // Parse one value; false (and `out` null) if the text isn't JSON.
    static bool parse(const std::string& text, Json& out);

private:
    friend class JsonParser;
    Type t_ = Null;
    bool b_ = false;
    double n_ = 0;
    std::string s_;
    std::vector<Json> items_;
    std::vector<std::pair<std::string, Json>> members_;
};

// "text" with quotes, escaped for JSON (UTF-8 passes through).
std::string json_quote(const std::string& s);

}  // namespace zs::rns
