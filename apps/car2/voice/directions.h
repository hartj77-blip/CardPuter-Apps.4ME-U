// Spoken directions (Car v2's README.md, "Directions as text"): what the
// speech recognizer heard, judged and tidied. No recognizer is needed here,
// so tests/car2_directions_test.cpp checks it all.
//
//   is_direction("in five hundred feet turn left onto main street")   true
//   is_direction("take me home country roads")                        false
//   tidy(...)   "In 500 feet, turn left onto Main Street"
//   brief(...)  "500ft: turn left onto Main St" (for a car stereo's screen)
//
// The recognizer writes numbers as words, all in lower case, with no
// punctuation. A navigation app's voice says few things, in a few set
// ways: a manoeuvre (turn, keep, exit, merge...) and where (left, onto,
// 300 feet), or one of Waze's warnings ("police reported ahead"). Lyrics
// and talk rarely hold both halves; what the recognizer makes of music
// even less.
#pragma once

#include <cctype>
#include <cmath>
#include <initializer_list>
#include <cstdlib>
#include <string>
#include <vector>

namespace car2_directions {

inline std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> w;
    std::string cur;
    for (char ch : s) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            if (!cur.empty()) w.push_back(cur);
            cur.clear();
        } else {
            cur += char(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    if (!cur.empty()) w.push_back(cur);
    return w;
}

inline bool among(const std::string& w, std::initializer_list<const char*> set) {
    for (const char* s : set)
        if (w == s) return true;
    return false;
}

// The manoeuvres.
inline bool is_action(const std::string& w) {
    return among(w, {"turn", "keep", "exit", "merge", "continue", "head", "roundabout", "destination", "arrive",
                     "arrived", "stay", "bear", "u", "uturn", "make", "take", "proceed", "slight", "sharp"});
}
// Where: a side, a heading, a distance, a road.
inline bool is_place(const std::string& w) {
    return among(w, {"left", "right", "straight", "north", "south", "east", "west", "northeast", "northwest",
                     "southeast", "southwest", "onto", "feet", "foot", "meters", "metres", "meter", "metre", "miles",
                     "mile", "kilometers", "kilometres", "kilometer", "kilometre", "yards", "ramp", "highway",
                     "freeway", "motorway", "interstate", "exit", "lane", "lanes", "route", "toward", "towards"});
}
// Waze's (and Google Maps') warnings.
inline bool is_alert(const std::string& w) {
    return among(w, {"police", "hazard", "accident", "camera", "construction", "crash", "pothole", "shoulder",
                     "object", "traffic", "reported", "ahead", "jam", "closure", "closed"});
}

// Short enough to be one instruction, and both halves of one (or a warning).
inline bool is_direction(const std::string& heard) {
    std::vector<std::string> w = split(heard);
    if (w.size() < 2 || w.size() > 20) return false;
    bool action = false, place = false;
    int alerts = 0;
    bool reported_ahead = false;
    for (size_t i = 0; i < w.size(); ++i) {
        // "take" and "make" are common words: only "take the exit / ramp",
        // "make a u turn" count, which the place words below catch anyway.
        if (is_action(w[i]) && w[i] != "take" && w[i] != "make") action = true;
        if (is_place(w[i])) place = true;
        if (is_alert(w[i])) ++alerts;
        if (w[i] == "reported" || (w[i] == "ahead" && i > 0)) reported_ahead = true;
    }
    // "take the second exit", "make a u turn": action words after all.
    for (size_t i = 0; i + 1 < w.size(); ++i)
        if ((w[i] == "take" || w[i] == "make") && (w[i + 1] == "the" || w[i + 1] == "a" || w[i + 1] == "exit"))
            for (size_t j = i + 1; j < w.size() && j < i + 4; ++j)
                if (w[j] == "exit" || w[j] == "ramp" || w[j] == "u" || w[j] == "turn" || w[j] == "left" ||
                    w[j] == "right")
                    action = true;
    return (action && place) || (alerts >= 2 && reported_ahead);
}

// --- Numbers said as words, to digits: "three hundred" 300, "ninety five"
// 95, "one point five" 1.5, "a quarter" stays words.
inline int small_number(const std::string& w) {
    static const char* units[] = {"zero",    "one",     "two",       "three",    "four",     "five",    "six",
                                  "seven",   "eight",   "nine",      "ten",      "eleven",   "twelve",  "thirteen",
                                  "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    for (int i = 0; i < 20; ++i)
        if (w == units[i]) return i;
    static const char* tens[] = {"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
    for (int i = 0; i < 8; ++i)
        if (w == tens[i]) return 20 + 10 * i;
    return -1;
}

// Joins the number words starting at w[i]; returns how many it took (0: none).
inline size_t read_number(const std::vector<std::string>& w, size_t i, std::string& out) {
    long total = 0, part = 0;
    size_t j = i;
    bool any = false;
    while (j < w.size()) {
        int n = small_number(w[j]);
        if (n >= 0) {
            // "ninety five": tens then units; "three hundred fifty": hundreds
            // then the rest; "five five" isn't one number.
            if (any && part >= 100 && part % 100 == 0 && n < 100) part += n;
            else if (any && part % 10 == 0 && part >= 20 && part < 100 && n < 10) part += n;
            else if (any && part % 100 >= 20 && part % 10 == 0 && n < 10) part += n;
            else if (any && part != 0) break;
            else part += n;
            any = true;
        } else if (any && w[j] == "hundred") {
            part = (part == 0 ? 1 : part) * 100;
        } else if (any && w[j] == "thousand") {
            total += (part == 0 ? 1 : part) * 1000;
            part = 0;
        } else if (any && w[j] == "and" && j + 1 < w.size() && small_number(w[j + 1]) >= 0 && part >= 100) {
            // "three hundred and fifty"
        } else {
            break;
        }
        ++j;
    }
    if (!any) return 0;
    std::string s = std::to_string(total + part);
    // "one point five"
    if (j + 1 < w.size() && w[j] == "point" && small_number(w[j + 1]) >= 0 && small_number(w[j + 1]) < 10) {
        s += "." + std::to_string(small_number(w[j + 1]));
        j += 2;
    }
    out = s;
    return j - i;
}

// Road words that start a name ("onto main street"): capitalised from the
// word after them to the end, or to the next small word.
inline bool name_starts_after(const std::string& w) {
    return among(w, {"onto", "on", "toward", "towards", "to", "into", "for", "via"});
}
inline bool is_small_word(const std::string& w) {
    return among(w, {"in", "then", "and", "the", "a", "an", "at", "after", "your", "is", "on", "onto", "to", "for",
                     "toward", "towards", "keep", "turn", "continue", "use", "take", "make", "stay", "of", "will",
                     "be", "destination", "left", "right", "lane", "lanes", "exit", "straight", "ahead", "it", "you",
                     "miles", "mile", "feet", "meters", "metres", "kilometers", "kilometres", "yards"});
}

inline std::string capital(std::string w) {
    if (!w.empty()) w[0] = char(std::toupper(static_cast<unsigned char>(w[0])));
    return w;
}

// The words with numbers as digits and road names capitalised, without
// the sentence's capital and comma.
inline std::vector<std::string> words_of(const std::string& heard) {
    std::vector<std::string> w = split(heard), out;
    bool in_name = false;
    for (size_t i = 0; i < w.size();) {
        std::string num;
        size_t n = read_number(w, i, num);
        if (n > 0) {
            out.push_back(num);
            i += n;
            continue;
        }
        const std::string& x = w[i];
        if (x == "u" && i + 1 < w.size() && w[i + 1] == "turn") {
            out.push_back("U-turn");
            i += 2;
            in_name = false;
            continue;
        }
        if (x == "i" && i + 1 < w.size() && small_number(w[i + 1]) >= 0) {   // "i ninety five"
            std::string road;
            size_t m = read_number(w, i + 1, road);
            out.push_back("I-" + road);
            i += 1 + m;
            continue;
        }
        if (name_starts_after(x)) {
            out.push_back(x);
            in_name = true;
            ++i;
            continue;
        }
        if (in_name && is_small_word(x)) in_name = false;
        out.push_back(in_name ? capital(x) : x);
        ++i;
    }
    return out;
}

inline std::string join(const std::vector<std::string>& w) {
    std::string s;
    for (auto& x : w) s += (s.empty() ? "" : " ") + x;
    return s;
}

// For the Cardputer: "In 500 feet, turn left onto Main Street".
inline std::string tidy(const std::string& heard) {
    std::vector<std::string> w = words_of(heard);
    if (w.empty()) return "";
    // "in 500 feet turn ...": a comma after the distance.
    if (w.size() > 3 && w[0] == "in") {
        for (size_t i = 1; i < 4 && i + 1 < w.size(); ++i)
            if (among(w[i], {"feet", "foot", "meters", "metres", "meter", "metre", "miles", "mile", "kilometers",
                             "kilometres", "kilometer", "kilometre", "yards"})) {
                w[i] += ",";
                break;
            }
    }
    w[0] = capital(w[0]);
    return join(w);
}

// For a car stereo's screen, which shows 16 to 32 letters: the same, short.
inline std::string brief(const std::string& heard) {
    std::vector<std::string> w = words_of(heard), out;
    for (size_t i = 0; i < w.size(); ++i) {
        std::string x = w[i];
        // "in 500 feet" -> "500ft:"
        if (x == "in" && i + 2 < w.size() && std::isdigit(static_cast<unsigned char>(w[i + 1][0]))) {
            const std::string& u = w[i + 2];
            const char* unit = among(u, {"feet", "foot"})                                      ? "ft"
                               : among(u, {"meters", "metres", "meter", "metre"})              ? "m"
                               : among(u, {"miles", "mile"})                                   ? "mi"
                               : among(u, {"kilometers", "kilometres", "kilometer", "kilometre"}) ? "km"
                               : among(u, {"yards"})                                           ? "yd"
                                                                                               : nullptr;
            if (unit) {
                out.push_back(w[i + 1] + unit + ":");
                i += 2;
                continue;
            }
        }
        if (x == "Street") x = "St";
        else if (x == "Avenue") x = "Ave";
        else if (x == "Road") x = "Rd";
        else if (x == "Boulevard") x = "Blvd";
        else if (x == "Drive") x = "Dr";
        else if (x == "Highway") x = "Hwy";
        else if (x == "Lane") x = "Ln";
        else if (x == "Parkway") x = "Pkwy";
        else if (x == "North") x = "N";
        else if (x == "South") x = "S";
        else if (x == "East") x = "E";
        else if (x == "West") x = "W";
        out.push_back(x);
    }
    if (out.empty()) return "";
    out[0] = capital(out[0]);
    return join(out);
}

// --- The sound: is it loud enough to be worth listening to? 16-bit
// samples; the root mean square, 0 to 32767.
inline int loudness(const short* s, size_t n) {
    if (n == 0) return 0;
    double sum = 0;
    for (size_t i = 0; i < n; ++i) sum += double(s[i]) * s[i];
    return int(std::sqrt(sum / double(n)));
}

// --- When to load the recognizer (about 130 MB). Not at the first loud
// piece: a click, a key's beep or the bump as the sound starts is one piece.
// Only after `need` loud pieces in a row (speech and music keep on), and with
// the pieces that woke it kept, so the start of a direction is still heard.
// Fed the recognizer's pieces (0.1 s each) while it is not loaded.
class Wake {
public:
    explicit Wake(int need, int loud_above) : need_(need < 1 ? 1 : need), loud_(loud_above) {}

    // True once there has been enough sound: then kept() is what to hear first.
    bool feed(const short* s, size_t n) {
        if (loudness(s, n) > loud_) {
            ++run_;
            kept_.insert(kept_.end(), s, s + n);
        } else {
            run_ = 0;
            kept_.clear();
        }
        return run_ >= need_;
    }
    const std::vector<short>& kept() const { return kept_; }
    void reset() {
        run_ = 0;
        kept_.clear();
    }

private:
    int need_, loud_;
    int run_ = 0;
    std::vector<short> kept_;
};

// 44.1 kHz stereo (what iPod mode sends the car) to 16 kHz mono (what the
// recognizer hears): the two sides averaged, a low-pass filter so nothing
// above 7.5 kHz folds back as noise, then every 2.75625th sample, read
// between samples where it falls. Fed in pieces of any size.
class Resampler {
public:
    Resampler(int in_rate, int channels) : step_(double(in_rate) / 16000.0), channels_(channels < 1 ? 1 : channels) {
        // A windowed-sinc low-pass, cut at 7.5 kHz.
        const double fc = 7500.0 / in_rate, pi = 3.14159265358979323846;
        double sum = 0;
        for (int i = 0; i < kTaps; ++i) {
            double m = i - (kTaps - 1) / 2.0;
            double sinc = m == 0 ? 2 * fc : std::sin(2 * pi * fc * m) / (pi * m);
            double window = 0.54 - 0.46 * std::cos(2 * pi * i / (kTaps - 1));
            taps_[i] = sinc * window;
            sum += taps_[i];
        }
        for (double& t : taps_) t /= sum;
    }

    // Interleaved samples in, 16 kHz mono out (appended).
    void feed(const short* in, size_t frames, std::vector<short>& out) {
        for (size_t f = 0; f < frames; ++f) {
            int mono = 0;
            for (int c = 0; c < channels_; ++c) mono += in[f * size_t(channels_) + size_t(c)];
            hist_[pos_] = double(mono) / channels_;
            pos_ = (pos_ + 1) % kTaps;
            double y = 0;
            for (int i = 0; i < kTaps; ++i) y += taps_[i] * hist_[(pos_ + size_t(i)) % kTaps];
            // An output sample falls between the last filtered one and this.
            while (next_ <= double(count_)) {
                double frac = double(count_) - next_;
                double v = y - frac * (y - prev_);
                out.push_back(short(v > 32767 ? 32767 : v < -32768 ? -32768 : v));
                next_ += step_;
            }
            prev_ = y;
            ++count_;
        }
        // Keep the counters small.
        if (count_ > 1000000) {
            next_ -= double(count_);
            count_ = 0;
        }
    }

private:
    static constexpr int kTaps = 33;
    double taps_[kTaps] = {};
    double hist_[kTaps] = {};
    size_t pos_ = 0;
    double step_;
    int channels_;
    double prev_ = 0, next_ = 0;
    long count_ = 0;
};

}  // namespace car2_directions
