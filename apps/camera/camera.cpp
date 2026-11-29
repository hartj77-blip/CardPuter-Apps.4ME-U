// DigiCam: the Cardputer as a 2000s point-and-shoot (README.md).
//
// The screen is the back of a brushed-silver camera: the LCD on the left,
// with the on-screen icons of the time (mode, flash, self-timer, white
// balance, size and quality, shots left, battery, zoom bar), and on the
// right the brand, the mode keys and the zoom rocker. The mode keys are
//   1 AUTO  2 PORTRAIT  3 LANDSCAPE  4 NIGHT  5 SPORTS  6 MOVIE  7 QR  8 PLAYBACK
// and the MENU (M) holds the settings, in REC, MOVIE and SETUP tabs.
//
// Everything is ZeroShell's own: the live view is rpicam-vid's 640 x 480
// stream (hal().scan_frame); a photo is taken with rpicam-still at the size
// picked, then processed here (develop.h) and saved as a JPEG (jpeg.h) in
// ~/Pictures/DCIM/100DIGIC, named IMG_0001.JPG and on, as cameras do
// (the DCF layout). Movies are Motion JPEG AVI with sound (avi.h), the
// format those cameras recorded: MVI_0001.AVI.
//
// QR (mode 7) is the reader that was here before: a Wi-Fi code
// joins the network, a link opens on the monitor (Dock mode), a Syncthing
// ID is added to Sync, anything can be saved to ~/Notes/scans.txt. Tether's
// "scan its QR code" opens DigiCam on it.
//
// The viewfinder is a Game screen (docs/UX.md in the OS): its keys are the
// camera's own, H shows them, Esc leaves.
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

#include "apps/camera/avi.h"
#include "apps/camera/develop.h"
#include "apps/camera/jpeg.h"
#include "apps/common.h"
#include "hal/qr.h"
#include "platform/keys.h"
#include "ui/power.h"
#include "apps/kit/look.h"
#include "apps/kit/run.h"

namespace zs {

namespace {
using namespace theme;
using namespace digicam;

// ---- Layout --------------------------------------------------------------
// The LCD (4:3) in its bezel on the left, the camera's controls on the right.
constexpr int kLcdX = 7, kLcdY = 3, kLcdW = 192, kLcdH = 144;
constexpr int kPanelX = kLcdX + kLcdW + 8, kPanelW = kScreenW - kPanelX - 2;
constexpr int kCapY = 38, kCapW = 53, kCapH = 18;   // the mode keys: two columns of four

// The body and its print, the LCD's icons, the menu.
constexpr uint32_t kInk = 0x2a2e35, kInkSoft = 0x5b616a, kBezel = 0x121417;
constexpr uint32_t kOsd = 0xffffff, kOsdDim = 0xc8ccd2, kStampOrange = 0xff8a1c, kRec = 0xe5484d;
constexpr uint32_t kAfLock = 0x45e35f, kLedGreen = 0x37d65a, kLedOrange = 0xffa020;
constexpr uint32_t kMenuBg = 0x0d1a38, kMenuRow = 0x15274f, kMenuSel = 0x2c66d6, kMenuSelLow = 0x1a47a6,
                   kMenuGold = 0xf6c240;

enum Mode { kAuto, kPortrait, kLandscape, kNight, kSports, kMovie, kQr, kPlay, kModes };
struct ModeInfo {
    const char* cap;    // on its key
    const char* osd;    // in the LCD's corner
};
const ModeInfo kModeInfo[kModes] = {
    {"AUTO", ZS_ICON_CAMERA " AUTO"}, {"PORT", "PORTRAIT"},       {"LAND", "LANDSCAPE"}, {"NIGHT", "NIGHT"},
    {"SPORT", "SPORTS"},              {"MOVIE", LV_SYMBOL_VIDEO}, {"QR", "QR"},          {"PLAY", LV_SYMBOL_PLAY},
};
bool photo_mode(int m) { return m <= kSports; }

// ---- Settings ------------------------------------------------------------
enum Set {
    kSize, kQuality, kWb, kColour, kEv, kFlash, kTimer, kStamp, kReview,
    kMovieSize, kMovieSound,
    kBeeps, kGrid, kReset,
    kSets
};
struct SetDef {
    const char* key;    // in digicam.conf
    const char* label;  // in the menu
    int tab;            // 0 REC, 1 MOVIE, 2 SETUP
    std::vector<std::string> values;
    int dflt;
};
std::vector<std::string> ev_values() {
    std::vector<std::string> v;
    for (int t = -6; t <= 6; ++t) {
        if (t == 0) {
            v.push_back("0");
            continue;
        }
        int a = std::abs(t);
        std::string s = t < 0 ? "-" : "+";
        if (a / 3) s += std::to_string(a / 3);
        if (a % 3) s += std::string(a / 3 ? " " : "") + (a % 3 == 1 ? "1/3" : "2/3");
        v.push_back(s);
    }
    return v;
}
const std::vector<SetDef>& set_defs() {
    static const std::vector<SetDef> d = {
        {"size", "Image size", 0, {"8M 3264x2448", "5M 2560x1920", "3M 2048x1536", "1M 1280x960", "VGA 640x480"}, 1},
        {"quality", "Quality", 0, {"Fine", "Normal"}, 0},
        {"wb", "White balance", 0, {"Auto", "Daylight", "Cloudy", "Tungsten", "Fluorescent"}, 0},
        {"colour", "My colours", 0, {"Off", "Vivid", "Neutral", "Sepia", "B&W", "Retro"}, 0},
        {"ev", "Exposure", 0, ev_values(), 6},
        {"flash", "Flash", 0, {"Auto", "On", "Off"}, 0},
        {"timer", "Self-timer", 0, {"Off", "2 s", "10 s"}, 0},
        {"stamp", "Date stamp", 0, {"Off", "Date", "Date & time"}, 0},
        {"review", "Review", 0, {"Off", "2 s", "5 s"}, 1},
        {"msize", "Movie size", 1, {"320x240", "640x480"}, 0},
        {"msound", "Sound", 1, {"On", "Off"}, 0},
        {"beeps", "Beeps", 2, {"On", "Off"}, 0},
        {"grid", "Grid lines", 2, {"Off", "On"}, 0},
        {"reset", "Reset settings", 2, {""}, 0},
    };
    return d;
}

struct Size {
    const char* tag;
    int w, h;
};
const Size kSizes[] = {{"8M", 3264, 2448}, {"5M", 2560, 1920}, {"3M", 2048, 1536}, {"1M", 1280, 960}, {"VGA", 640, 480}};
const char* kWbTag[] = {"AWB", "DAY", "CLDY", "TUNG", "FLUO"};
const char* kColourTag[] = {"", "VIVID", "NEUTRL", "SEPIA", "B/W", "RETRO"};

std::string config_path() { return home_dir() + "/.config/zeroos/digicam.conf"; }

// ---- QR codes (the reader that was here before) ----------------------------
// "WIFI:T:WPA;S:name;P:password;;" with \ before ; , : " and \ in values.
struct WifiCode {
    std::string ssid, password, type;
};

bool parse_wifi(const std::string& text, WifiCode& out) {
    if (text.size() < 7 || (text.compare(0, 5, "WIFI:") != 0 && text.compare(0, 5, "wifi:") != 0)) return false;
    size_t i = 5;
    while (i < text.size()) {
        size_t colon = text.find(':', i);
        if (colon == std::string::npos) break;
        std::string key = text.substr(i, colon - i), value;
        for (i = colon + 1; i < text.size() && text[i] != ';'; ++i) {
            if (text[i] == '\\' && i + 1 < text.size()) ++i;
            value += text[i];
        }
        ++i;   // the ;
        if (key == "S") out.ssid = value;
        else if (key == "P") out.password = value;
        else if (key == "T") out.type = value;
    }
    return !out.ssid.empty();
}

bool is_link(const std::string& t) {
    return (t.rfind("http://", 0) == 0 || t.rfind("https://", 0) == 0) && t.find_first_of(" \n\t") == std::string::npos;
}

// Syncthing device ID: eight groups of seven letters and digits.
bool is_sync_id(const std::string& t) {
    if (t.size() != 63) return false;
    for (size_t i = 0; i < t.size(); ++i) {
        char ch = t[i];
        if (i % 8 == 7 ? ch != '-' : !((ch >= 'A' && ch <= 'Z') || (ch >= '2' && ch <= '7'))) return false;
    }
    return true;
}

// Text for the screen: no control characters, and not too long.
std::string printable(const std::string& t, size_t max) {
    std::string r;
    for (unsigned char ch : t) {
        if (r.size() >= max) return r + "...";
        r += ch < 32 ? ' ' : char(ch);
    }
    return r;
}

// ---- Files ---------------------------------------------------------------
std::string dcim_dir() { return home_dir() + "/Pictures/DCIM"; }

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}
bool ends_with(const std::string& s, const char* e) {
    size_t n = std::strlen(e);
    return s.size() >= n && lower(s.substr(s.size() - n)) == e;
}
bool is_picture(const std::string& n) { return ends_with(n, ".jpg") || ends_with(n, ".jpeg"); }
bool is_movie(const std::string& n) { return ends_with(n, ".avi"); }

std::vector<std::string> list_dir_sorted(const std::string& dir, bool dirs) {
    std::vector<std::string> out;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            struct stat st;
            std::string p = dir + "/" + e->d_name;
            if (stat(p.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode) == dirs) out.push_back(e->d_name);
        }
        closedir(d);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Every picture and movie under DCIM, oldest folder and number first.
std::vector<std::string> all_shots() {
    std::vector<std::string> out;
    for (auto& sub : list_dir_sorted(dcim_dir(), true))
        for (auto& f : list_dir_sorted(dcim_dir() + "/" + sub, false))
            if (is_picture(f) || is_movie(f)) out.push_back(dcim_dir() + "/" + sub + "/" + f);
    return out;
}

// "100-0007" for /…/100DIGIC/IMG_0007.JPG; the file name otherwise.
std::string shot_name(const std::string& path) {
    size_t s = path.rfind('/');
    std::string file = path.substr(s + 1);
    size_t s2 = path.rfind('/', s - 1);
    std::string folder = path.substr(s2 + 1, s - s2 - 1);
    if (folder.size() == 8 && std::isdigit((unsigned char)folder[0]) && file.size() >= 8 &&
        std::isdigit((unsigned char)file[4]))
        return folder.substr(0, 3) + "-" + file.substr(4, 4);
    return file;
}

bool read_file(const std::string& path, std::vector<uint8_t>& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? size_t(n) : 0);
    bool ok = n > 0 && std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

bool write_file(const std::string& path, const std::vector<uint8_t>& data) {
    std::string tmp = path + ".part";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = std::fclose(f) == 0 && ok;
    if (ok) ok = std::rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) std::remove(tmp.c_str());
    return ok;
}

void mkdirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

uint64_t free_bytes(const std::string& dir) {
    struct statvfs v;
    if (statvfs(dir.c_str(), &v) != 0) return 0;
    return uint64_t(v.f_bavail) * v.f_frsize;
}

// An RGB888 crop scaled into an RGB565 rectangle (each pixel the mean of
// four samples: smooth enough for a 192 x 144 screen).
void fit_rgb(const Rgb& src, double cx0, double cy0, double cw, double ch, uint16_t* dst, int dw, int dh, int stride) {
    for (int y = 0; y < dh; ++y) {
        for (int x = 0; x < dw; ++x) {
            int r = 0, g = 0, b = 0;
            for (int s = 0; s < 4; ++s) {
                int sx = int(cx0 + (x + 0.25 + 0.5 * (s & 1)) * cw / dw);
                int sy = int(cy0 + (y + 0.25 + 0.5 * (s >> 1)) * ch / dh);
                sx = sx < 0 ? 0 : sx >= src.w ? src.w - 1 : sx;
                sy = sy < 0 ? 0 : sy >= src.h ? src.h - 1 : sy;
                const uint8_t* p = &src.px[(size_t(sy) * src.w + sx) * 3];
                r += p[0];
                g += p[1];
                b += p[2];
            }
            r >>= 2;
            g >>= 2;
            b >>= 2;
            dst[size_t(y) * stride + x] = uint16_t(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
        }
    }
}

// The whole picture into dst, kept 4:3-ish: letterboxed in black.
void fit_whole(const Rgb& src, uint16_t* dst, int dw, int dh, int stride) {
    for (int y = 0; y < dh; ++y) std::fill(dst + size_t(y) * stride, dst + size_t(y) * stride + dw, 0);
    if (src.w <= 0 || src.h <= 0) return;
    double s = std::min(double(dw) / src.w, double(dh) / src.h);
    int w = std::max(1, int(src.w * s + 0.5)), h = std::max(1, int(src.h * s + 0.5));
    fit_rgb(src, 0, 0, src.w, src.h, dst + size_t((dh - h) / 2) * stride + (dw - w) / 2, w, h, stride);
}

std::string clock_text(int seconds) {
    if (seconds < 0) seconds = 0;
    if (seconds >= 3600) return fmt("%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    return fmt("%02d:%02d", seconds / 60, seconds % 60);
}

// The 640 x 480 stream's frame, copied (the HAL's buffer changes with the next call).
struct YuvCopy {
    int w = 0, h = 0;
    bool turned = false;
    std::vector<uint8_t> data;
    Yuv view() const {
        return {w, h, data.data(), data.data() + size_t(w) * h, data.data() + size_t(w) * h * 5 / 4, turned};
    }
};

// ---- The app ---------------------------------------------------------------
class DigiCamApp : public App {
public:
    void build(lv_obj_t* root) override {
        root_ = root;
        load_settings();
        if (shell_app_arg() == "scan") mode_ = kQr;   // Tether: "scan its QR code"
        lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
        build_body();
        build_lcd();
        build_panel();
        shell_set_actions({});   // a Game screen: the whole height, the camera's own keys
        light_mode_key(mode_);
        enter_mode();
        poll_ = lv_timer_create([](lv_timer_t* t) { static_cast<DigiCamApp*>(lv_timer_get_user_data(t))->poll(); },
                                30, this);
    }

    ~DigiCamApp() override {
        closing_ = true;   // the screen may be gone: no drawing from here
        if (poll_) lv_timer_delete(poll_);
        if (worker_.joinable()) worker_.join();
        if (recording()) stop_movie();
        stop_movie_playback();
        job_.reset();
        hal().scan_stop();
        hal().set_led(Hal::Led::Status1, false);
        save_settings();
    }

    void tick() override {
        uint32_t now = lv_tick_get();
        update_led(now);
        if (phase_ == Phase::Timer) timer_tick(now);
        if (phase_ == Phase::Focus) focus_tick(now);
        if (phase_ == Phase::Capture) capture_tick();
        if (phase_ == Phase::Process && done_.load()) process_done();
        if (phase_ == Phase::Review && now >= review_until_) back_to_live();
        if (blackout_ && !lv_obj_has_flag(blackout_, LV_OBJ_FLAG_HIDDEN) && now >= blackout_until_)
            lv_obj_add_flag(blackout_, LV_OBJ_FLAG_HIDDEN);
        if (pending_beep_at_ && now >= pending_beep_at_) {
            pending_beep_at_ = 0;
            beep(pending_beep_hz_, pending_beep_ms_);
        }
        if (zoom_shown_until_ && now >= zoom_shown_until_) {
            zoom_shown_until_ = 0;
            update_osd();
        }
        if (recording()) {
            power().stay_awake(now);
            int s = int((now - rec_t0_) / 1000);
            if (s != rec_shown_s_) {
                rec_shown_s_ = s;
                update_osd();
            }
            if (s >= 30 * 60 || avi_.bytes() > (uint64_t(1) << 30) - (8u << 20)) {
                stop_movie();
                shell_toast("Movie stopped: 30 minutes or 1 GB is the most");
            }
        }
        if (mplay_.playing) power().stay_awake(now);
        // Battery and shots left change slowly.
        if (now - slow_at_ >= 5000) {
            slow_at_ = now;
            update_osd();
        }
    }

    bool on_key(uint32_t key) override {
        if (key == LV_KEY_ESC) return false;   // on_back()
        if (key == kKeyNext || is_ctrl_key(key)) return false;
        if (help_) {
            if (key == 'h' || key == 'H' || key == LV_KEY_ENTER) close_help();
            return true;
        }
        if (menu_) return menu_key(key), true;
        if (key == 'h' || key == 'H') {
            open_help();
            return true;
        }
        if (phase_ == Phase::Capture || phase_ == Phase::Process) return true;   // busy: the card is being written
        if (mode_ == kPlay) return play_key(key), true;
        if (mode_ == kQr && !qr_text_.empty()) {
            if (key == 's' || key == 'S') save_text();
            else if (key == 'o' || key == 'O') open_link();
            else if (key == LV_KEY_ENTER) qr_act();
            else if (key == '0') return false;   // the key sheet: it has actions now
            return true;
        }
        shoot_key(key);
        return true;
    }

    bool on_back() override {
        if (help_) {
            close_help();
            return true;
        }
        if (menu_) {
            close_menu();
            return true;
        }
        if (phase_ == Phase::Capture || phase_ == Phase::Process) return true;
        if (recording()) {
            stop_movie();
            return true;
        }
        if (phase_ == Phase::Timer || phase_ == Phase::Focus) {
            cancel_shot();
            return true;
        }
        if (phase_ == Phase::Review) {
            back_to_live();
            return true;
        }
        if (mode_ == kPlay) {
            if (mplay_.playing || mplay_.open) {
                stop_movie_playback();
                show_shot();
                return true;
            }
            if (mag_ > 1) {
                mag_ = 1;
                show_shot();
                return true;
            }
            if (index_view_) {
                index_view_ = false;
                show_shot();
                return true;
            }
            pick_mode(last_shoot_mode_);
            return true;
        }
        if (mode_ == kQr && !qr_text_.empty()) {
            qr_rescan();
            return true;
        }
        return false;
    }

private:
    enum class Phase { Live, Timer, Focus, Capture, Process, Review };

    // ---- Settings ----
    int set(Set s) const { return sets_[s]; }
    void load_settings() {
        for (int i = 0; i < kSets; ++i) sets_[i] = set_defs()[size_t(i)].dflt;
        std::ifstream f(config_path());
        std::string line;
        while (std::getline(f, line)) {
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq);
            int v = std::atoi(line.c_str() + eq + 1);
            if (k == "mode" && v >= 0 && v < kModes && v != kQr && v != kPlay) mode_ = v;
            if (k == "disp" && v >= 0 && v <= 1) osd_off_ = v == 1;
            for (int i = 0; i < kSets; ++i)
                if (k == set_defs()[size_t(i)].key && v >= 0 && v < int(set_defs()[size_t(i)].values.size())) sets_[i] = v;
        }
        last_shoot_mode_ = mode_;
    }
    void save_settings() {
        mkdirs(home_dir() + "/.config/zeroos");
        std::ofstream f(config_path());
        f << "mode=" << last_shoot_mode_ << "\ndisp=" << (osd_off_ ? 1 : 0) << "\n";
        for (int i = 0; i < kSets; ++i)
            if (i != kReset) f << set_defs()[size_t(i)].key << "=" << sets_[i] << "\n";
    }

    Look look(bool flash) const {
        Look l;
        l.scene = mode_ == kPortrait ? Scene::Portrait
                  : mode_ == kLandscape ? Scene::Landscape
                  : mode_ == kNight ? Scene::Night
                  : mode_ == kSports ? Scene::Sports
                                     : Scene::Auto;
        if (mode_ == kQr) return Look{};
        l.wb = Wb(set(kWb));
        l.effect = Effect(set(kColour));
        l.ev = set(kEv) - 6;
        l.flash = flash;
        return l;
    }
    void relook() { dev_ = std::make_unique<Developer>(look(false)); }

    bool beeps() const { return set(kBeeps) == 0; }
    void beep(int hz, int ms) {
        if (beeps()) hal().beep(hz, ms);
    }
    void beep_later(uint32_t delay, int hz, int ms) {
        pending_beep_at_ = lv_tick_get() + delay;
        pending_beep_hz_ = hz;
        pending_beep_ms_ = ms;
    }

    // ---- The body ----
    void build_body() {
        // Brushed aluminium: a cool silver gradient, fine horizontal grain and
        // a soft diagonal sheen, drawn once.
        body_px_.assign(size_t(kScreenW) * kContentH, 0);
        for (int y = 0; y < kContentH; ++y) {
            uint32_t row = uint32_t(y) * 2654435761u;
            int row_n = int((row >> 27) & 7) - 3;
            for (int x = 0; x < kScreenW; ++x) {
                double t = double(y) / kContentH;
                double base = 232 - 62 * t;
                uint32_t h = (uint32_t(y) * 73856093u) ^ (uint32_t(x / 11 + y * 3) * 19349663u);
                int grain = row_n + int((h >> 28) & 3) - 1;
                double d = x - y * 1.1 - 120;
                double sheen = 16 * std::exp(-d * d / (2 * 45.0 * 45.0));
                int v = int(base + grain * 1.6 + sheen);
                int r = std::clamp(v - 2, 0, 255), g = std::clamp(v, 0, 255), b = std::clamp(v + 5, 0, 255);
                body_px_[size_t(y) * kScreenW + x] = uint16_t(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
            }
        }
        body_dsc_ = image_dsc(body_px_, kScreenW, kContentH);
        lv_obj_t* body = lv_image_create(root_);
        lv_image_set_src(body, &body_dsc_);
        lv_obj_set_pos(body, 0, 0);

        // The LCD's bezel: a dark rounded window with a bright lower lip.
        lv_obj_t* bezel = lv_obj_create(root_);
        style_plain(bezel);
        lv_obj_set_pos(bezel, kLcdX - 4, kLcdY - 3);
        lv_obj_set_size(bezel, kLcdW + 8, kLcdH + 6);
        lv_obj_set_style_radius(bezel, 6, 0);
        lv_obj_set_style_bg_color(bezel, c(kBezel), 0);
        lv_obj_set_style_bg_opa(bezel, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(bezel, c(0xf4f6f8), 0);
        lv_obj_set_style_border_width(bezel, 1, 0);
        lv_obj_set_style_border_side(bezel, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_remove_flag(bezel, LV_OBJ_FLAG_SCROLLABLE);
    }

    static lv_image_dsc_t image_dsc(std::vector<uint16_t>& px, int w, int h) {
        lv_image_dsc_t d{};
        d.header.magic = LV_IMAGE_HEADER_MAGIC;
        d.header.cf = LV_COLOR_FORMAT_RGB565;
        d.header.w = uint32_t(w);
        d.header.h = uint32_t(h);
        d.header.stride = uint32_t(w * 2);
        d.data = reinterpret_cast<const uint8_t*>(px.data());
        d.data_size = uint32_t(px.size() * 2);
        return d;
    }

    lv_obj_t* osd_label(lv_obj_t* parent, const lv_font_t* font = &zs_font_12, uint32_t color = kOsd) {
        lv_obj_t* l = label(parent, "", font, color);
        lv_obj_set_style_bg_color(l, c(0x000000), 0);
        lv_obj_set_style_bg_opa(l, LV_OPA_40, 0);
        lv_obj_set_style_pad_hor(l, 2, 0);
        lv_obj_set_style_radius(l, 2, 0);
        return l;
    }

    void build_lcd() {
        lcd_ = lv_obj_create(root_);
        style_plain(lcd_);
        lv_obj_set_pos(lcd_, kLcdX, kLcdY);
        lv_obj_set_size(lcd_, kLcdW, kLcdH);
        lv_obj_set_style_bg_color(lcd_, c(0x000000), 0);
        lv_obj_set_style_bg_opa(lcd_, LV_OPA_COVER, 0);
        lv_obj_set_style_clip_corner(lcd_, true, 0);
        lv_obj_set_style_radius(lcd_, 2, 0);
        lv_obj_remove_flag(lcd_, LV_OBJ_FLAG_SCROLLABLE);

        pix_.assign(size_t(kLcdW) * kLcdH, 0);
        pix_dsc_ = image_dsc(pix_, kLcdW, kLcdH);
        img_ = lv_image_create(lcd_);
        lv_image_set_src(img_, &pix_dsc_);
        lv_obj_set_pos(img_, 0, 0);

        // Grid: the rule of thirds.
        grid_ = lv_obj_create(lcd_);
        style_plain(grid_);
        lv_obj_set_size(grid_, kLcdW, kLcdH);
        for (int i = 1; i <= 2; ++i) {
            for (int vert = 0; vert < 2; ++vert) {
                lv_obj_t* ln = lv_obj_create(grid_);
                style_plain(ln);
                lv_obj_set_style_bg_color(ln, c(0xffffff), 0);
                lv_obj_set_style_bg_opa(ln, LV_OPA_40, 0);
                if (vert) {
                    lv_obj_set_pos(ln, kLcdW * i / 3, 0);
                    lv_obj_set_size(ln, 1, kLcdH);
                } else {
                    lv_obj_set_pos(ln, 0, kLcdH * i / 3);
                    lv_obj_set_size(ln, kLcdW, 1);
                }
            }
        }

        // The AF frame: four corner brackets in the middle.
        af_ = lv_obj_create(lcd_);
        style_plain(af_);
        lv_obj_set_size(af_, 54, 42);
        lv_obj_center(af_);
        for (int i = 0; i < 4; ++i) {
            lv_align_t at = i == 0 ? LV_ALIGN_TOP_LEFT : i == 1 ? LV_ALIGN_TOP_RIGHT : i == 2 ? LV_ALIGN_BOTTOM_LEFT
                                                                                            : LV_ALIGN_BOTTOM_RIGHT;
            auto sides = lv_border_side_t((i < 2 ? LV_BORDER_SIDE_TOP : LV_BORDER_SIDE_BOTTOM) |
                                          (i % 2 == 0 ? LV_BORDER_SIDE_LEFT : LV_BORDER_SIDE_RIGHT));
            for (int layer = 0; layer < 2; ++layer) {   // a dark edge, then the bracket on it
                lv_obj_t* k = lv_obj_create(af_);
                style_plain(k);
                lv_obj_set_size(k, layer ? 10 : 12, layer ? 8 : 10);
                int d = layer ? 1 : 0;
                lv_obj_align(k, at, i % 2 == 0 ? d : -d, i < 2 ? d : -d);
                lv_obj_set_style_border_width(k, layer ? 2 : 4, 0);
                lv_obj_set_style_border_color(k, c(layer ? kOsd : 0x000000), 0);
                lv_obj_set_style_border_opa(k, layer ? LV_OPA_COVER : LV_OPA_50, 0);
                lv_obj_set_style_border_side(k, sides, 0);
                if (layer) af_corner_[i] = k;
            }
        }

        osd_ = lv_obj_create(lcd_);
        style_plain(osd_);
        lv_obj_set_size(osd_, kLcdW, kLcdH);
        lv_obj_remove_flag(osd_, LV_OBJ_FLAG_SCROLLABLE);
        osd_mode_ = osd_label(osd_);
        lv_obj_set_pos(osd_mode_, 3, 2);
        osd_shots_ = osd_label(osd_);
        lv_obj_align(osd_shots_, LV_ALIGN_TOP_RIGHT, -3, 2);
        osd_icons_ = osd_label(osd_);
        lv_obj_set_pos(osd_icons_, 3, 19);
        osd_batt_ = osd_label(osd_);
        lv_obj_align(osd_batt_, LV_ALIGN_BOTTOM_LEFT, 3, -2);
        osd_stamp_ = osd_label(osd_, &zs_font_12, kStampOrange);
        lv_obj_set_style_bg_opa(osd_stamp_, LV_OPA_TRANSP, 0);
        lv_obj_align(osd_stamp_, LV_ALIGN_BOTTOM_RIGHT, -4, -2);
        osd_zoom_ = osd_label(osd_);
        lv_obj_align(osd_zoom_, LV_ALIGN_BOTTOM_MID, 0, -18);

        // Messages in the middle: "Starting...", the self-timer's count, "No camera".
        msg_ = osd_label(lcd_, &zs_font_14);
        lv_obj_set_style_text_align(msg_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_all(msg_, 3, 0);
        lv_obj_add_flag(msg_, LV_OBJ_FLAG_HIDDEN);
        count_ = label(lcd_, "", &zs_font_28, kOsd);
        lv_obj_set_style_bg_color(count_, c(0x000000), 0);
        lv_obj_set_style_bg_opa(count_, LV_OPA_40, 0);
        lv_obj_set_style_radius(count_, 4, 0);
        lv_obj_set_style_pad_hor(count_, 6, 0);
        lv_obj_add_flag(count_, LV_OBJ_FLAG_HIDDEN);

        // The QR reader's result, over the bottom of the picture.
        qr_box_ = lv_obj_create(lcd_);
        style_plain(qr_box_);
        lv_obj_set_size(qr_box_, kLcdW - 8, 58);
        lv_obj_align(qr_box_, LV_ALIGN_BOTTOM_MID, 0, -14);   // above the soft-key bar
        lv_obj_set_style_bg_color(qr_box_, c(0x000000), 0);
        lv_obj_set_style_bg_opa(qr_box_, LV_OPA_80, 0);
        lv_obj_set_style_radius(qr_box_, 4, 0);
        lv_obj_set_style_pad_all(qr_box_, 4, 0);
        qr_title_ = label(qr_box_, "", &zs_font_14, kAfLock);
        qr_body_ = label(qr_box_, "", &zs_font_12, kOsd);
        lv_obj_set_pos(qr_body_, 0, 18);
        lv_obj_set_width(qr_body_, kLcdW - 16);
        lv_label_set_long_mode(qr_body_, LV_LABEL_LONG_WRAP);
        lv_obj_add_flag(qr_box_, LV_OBJ_FLAG_HIDDEN);

        // The shutter: the LCD goes black for a moment, as it did.
        blackout_ = lv_obj_create(lcd_);
        style_plain(blackout_);
        lv_obj_set_size(blackout_, kLcdW, kLcdH);
        lv_obj_set_style_bg_color(blackout_, c(0x000000), 0);
        lv_obj_set_style_bg_opa(blackout_, LV_OPA_COVER, 0);
        lv_obj_add_flag(blackout_, LV_OBJ_FLAG_HIDDEN);
    }

    void build_panel() {
        lv_obj_t* brand = label(root_, "DigiCam", &zs_font_20, kInk);
        lv_obj_set_pos(brand, kPanelX + 2, 0);
        lv_obj_set_style_text_letter_space(brand, 1, 0);
        lv_obj_t* mp = label(root_, "8.0 MEGA PIXELS", &zs_font_12, kInkSoft);
        lv_obj_set_pos(mp, kPanelX + 3, 21);
        lv_obj_set_style_text_letter_space(mp, 0, 0);

        // The ready lamp, beside the brand.
        led_ = lv_obj_create(root_);
        style_plain(led_);
        lv_obj_set_size(led_, 7, 7);
        lv_obj_set_pos(led_, kScreenW - 12, 8);
        lv_obj_set_style_radius(led_, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(led_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(led_, 1, 0);
        lv_obj_set_style_border_color(led_, c(0x4a4f57), 0);

        // The mode keys, numbered as on the keyboard: the one in use is lit.
        for (int i = 0; i < kModes; ++i) {
            lv_obj_t* k = lv_obj_create(root_);
            style_plain(k);
            lv_obj_set_size(k, kCapW, kCapH);
            lv_obj_set_pos(k, kPanelX + 1 + (i % 2) * (kCapW + 3), kCapY + (i / 2) * (kCapH + 2));
            lv_obj_set_style_radius(k, 3, 0);
            lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_grad_dir(k, LV_GRAD_DIR_VER, 0);
            lv_obj_set_style_shadow_width(k, 2, 0);
            lv_obj_set_style_shadow_offset_y(k, 1, 0);
            lv_obj_set_style_shadow_color(k, c(0x000000), 0);
            lv_obj_set_style_shadow_opa(k, LV_OPA_40, 0);
            lv_obj_remove_flag(k, LV_OBJ_FLAG_SCROLLABLE);
            cap_num_[i] = label(k, std::to_string(i + 1).c_str(), &zs_font_12, kInkSoft);
            lv_obj_align(cap_num_[i], LV_ALIGN_LEFT_MID, 2, 0);
            cap_lbl_[i] = label(k, kModeInfo[i].cap, &zs_font_12, kOsdDim);
            lv_obj_align(cap_lbl_[i], LV_ALIGN_RIGHT_MID, -2, 0);
            cap_[i] = k;
        }

        // The zoom rocker and the buttons, with their keys.
        lv_obj_t* rocker = lv_obj_create(root_);
        style_plain(rocker);
        lv_obj_set_size(rocker, kPanelW - 8, 15);
        lv_obj_set_pos(rocker, kPanelX + 4, kCapY + 4 * (kCapH + 2) + 1);
        lv_obj_set_style_radius(rocker, 7, 0);
        lv_obj_set_style_bg_color(rocker, c(0x5d636c), 0);
        lv_obj_set_style_bg_grad_color(rocker, c(0x2c3036), 0);
        lv_obj_set_style_bg_grad_dir(rocker, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_opa(rocker, LV_OPA_COVER, 0);
        lv_obj_remove_flag(rocker, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t* rl = label(rocker, "W   ZOOM   T", &zs_font_12, 0xe8eaed);
        lv_obj_center(rl);
        hints_ = label(root_, "M menu   H help", &zs_font_12, kInkSoft);
        lv_obj_set_width(hints_, kPanelW);
        lv_obj_set_style_text_align(hints_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(hints_, kPanelX, kCapY + 4 * (kCapH + 2) + 17);
    }

    // ---- The mode keys ----
    void light_mode_key(int m) {
        for (int i = 0; i < kModes; ++i) {
            bool on = i == m;
            lv_obj_set_style_bg_color(cap_[i], c(on ? 0xffffff : 0x454a52), 0);
            lv_obj_set_style_bg_grad_color(cap_[i], c(on ? 0xc9ced5 : 0x24282d), 0);
            lv_obj_set_style_text_color(cap_lbl_[i], c(on ? kInk : kOsdDim), 0);
            lv_obj_set_style_text_color(cap_num_[i], c(on ? kInkSoft : 0x8a9099), 0);
        }
    }

    void pick_mode(int m) {
        m = (m % kModes + kModes) % kModes;
        if (m == mode_) return;
        leave_mode();
        mode_ = m;
        if (photo_mode(m) || m == kMovie) last_shoot_mode_ = m;
        beep(1500, 8);   // the key's click
        light_mode_key(m);
        enter_mode();
    }

    void leave_mode() {
        if (mode_ == kPlay) {
            stop_movie_playback();
            index_view_ = false;
            mag_ = 1;
            drop_play_osd();
            show_msg("");
        }
        if (mode_ == kQr) {
            qr_text_.clear();
            lv_obj_add_flag(qr_box_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(hints_, LV_OBJ_FLAG_HIDDEN);
            shell_set_actions({});
        }
    }

    void enter_mode() {
        relook();
        phase_ = Phase::Live;
        zoom_shown_until_ = 0;
        if (mode_ == kPlay) {
            hal().scan_stop();
            camera_on_ = false;
            open_playback();
        } else {
            if (mode_ == kQr) zoom_ = 1;
            start_camera();
        }
        update_osd();
    }

    // ---- The camera ----
    void start_camera() {
        if (!hal().camera().present) {
            camera_on_ = false;
            std::fill(pix_.begin(), pix_.end(), 0);
            lv_obj_invalidate(img_);
            show_msg("No camera found\nThe Lite model has none");
            return;
        }
        camera_on_ = true;
        cam_state_ = CamState::Off;
        seq_ = 0;
        hal().scan_start();
    }

    void show_msg(const std::string& m) {
        if (m.empty()) {
            lv_obj_add_flag(msg_, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        lv_label_set_text(msg_, m.c_str());
        lv_obj_remove_flag(msg_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_center(msg_);
    }

    bool live_phase() const { return phase_ == Phase::Live || phase_ == Phase::Timer || phase_ == Phase::Focus; }

    // Every 30 ms: the newest frame onto the LCD, into a movie, past the QR reader.
    void poll() {
        if (mplay_.playing) movie_playback_step();
        if (!camera_on_) return;
        if (power().screen_off() && !recording()) {   // nobody is looking: don't run the sensor
            if (hal().scan_state() != CamState::Off) hal().scan_stop();
            slept_ = true;
            return;
        }
        if (slept_) {
            slept_ = false;
            hal().scan_start();
        }
        if (phase_ == Phase::Capture || phase_ == Phase::Process) return;   // rpicam-still has the sensor
        if (mode_ == kQr && !qr_text_.empty()) return;                       // frozen on a code
        CameraFrame f;
        bool got = hal().scan_frame(f);
        CamState st = hal().scan_state();
        if (st != cam_state_) {
            cam_state_ = st;
            show_msg(st == CamState::NoCamera ? "No camera found\nThe Lite model has none"
                     : st == CamState::Starting ? "Starting..."
                                                : "");
        }
        if (!got || f.seq == seq_) return;
        seq_ = f.seq;
        last_w_ = f.w;
        last_h_ = f.h;
        Yuv y{f.w, f.h, f.y, f.u, f.v, turned_};
        if (++frames_ % 10 == 1) scene_ev_ = Developer::brightness(y);
        if (recording()) record_frame(y);
        if (!live_phase()) return;   // the review keeps the stream warm, but shows the photo
        dev_->preview(y, zoom_, kLcdW, kLcdH, pix_.data(), kLcdW);
        lv_obj_invalidate(img_);
        if (mode_ == kQr && frames_ % 3 == 0) {
            QrResult r = qr_decode(f.y, f.w, f.h);
            if (r.found && !r.text.empty()) qr_found(r, f);
        }
    }

    // ---- Keys in the viewfinder ----
    void shoot_key(uint32_t key) {
        if (key == LV_KEY_ENTER || key == ' ') {
            if (mode_ == kMovie) recording() ? stop_movie() : start_movie();
            else if (photo_mode(mode_)) shutter();
            return;
        }
        if (recording()) {   // only zoom while a movie runs
            if (key == 'w' || key == 'W' || key == 't' || key == 'T') zoom_key(key == 't' || key == 'T');
            return;
        }
        if (phase_ == Phase::Review) back_to_live();
        if (phase_ != Phase::Live) return;
        switch (key) {
        case 'w': case 'W': zoom_key(false); return;
        case 't': case 'T': zoom_key(true); return;
        case 'd': case LV_KEY_RIGHT: case '/': pick_mode(mode_ + 1); return;
        case 'D': case LV_KEY_LEFT: case ',': pick_mode(mode_ - 1); return;
        case 'm': case 'M': open_menu(); return;
        case 'p': case 'P': pick_mode(kPlay); return;
        case 'q': case 'Q': pick_mode(kQr); return;
        case 'i': case 'I':
            osd_off_ = !osd_off_;
            update_osd();
            return;
        default: break;
        }
        if (key >= '1' && key <= '8') {
            pick_mode(int(key - '1'));
            return;
        }
        if (!photo_mode(mode_)) return;
        switch (key) {
        case 'f': case 'F': cycle(kFlash); return;
        case 's': case 'S': cycle(kTimer); return;
        case 'e': case LV_KEY_UP: case ';': step(kEv, +1); return;
        case 'E': case LV_KEY_DOWN: case '.': step(kEv, -1); return;
        default: return;
        }
    }

    void cycle(Set s) {
        sets_[s] = (sets_[s] + 1) % int(set_defs()[size_t(s)].values.size());
        beep(2200, 10);
        after_setting_change();
        shell_toast(std::string(set_defs()[size_t(s)].label) + ": " + set_defs()[size_t(s)].values[size_t(sets_[s])]);
    }
    void step(Set s, int d) {
        int n = int(set_defs()[size_t(s)].values.size());
        int v = std::clamp(sets_[s] + d, 0, n - 1);
        if (v == sets_[s]) return;
        sets_[s] = v;
        beep(2200, 10);
        after_setting_change();
    }
    void after_setting_change() {
        relook();
        update_osd();
        save_settings();
    }

    void zoom_key(bool in) {
        double z = in ? zoom_ * 1.25 : zoom_ / 1.25;
        z = std::clamp(z, 1.0, 4.0);
        if (z < 1.05) z = 1.0;
        if (std::abs(z - zoom_) < 1e-6) return;
        zoom_ = z;
        zoom_shown_until_ = lv_tick_get() + 2000;
        update_osd();
    }

    // ---- The screen's icons ----
    int shots_left() const {
        const Size& s = kSizes[set(kSize)];
        double per = double(s.w) * s.h * (set(kQuality) == 0 ? 0.42 : 0.22) + 24000;
        uint64_t free = free_bytes(home_dir());
        uint64_t keep = 64ull << 20;   // leave the system room
        double n = free > keep ? double(free - keep) / per : 0;
        return int(std::min(n, 9999.0));
    }
    int movie_seconds_left() const {
        double per = (set(kMovieSize) == 0 ? 130000.0 : 420000.0) + (set(kMovieSound) == 0 ? 32000 : 0);
        uint64_t free = free_bytes(home_dir());
        uint64_t keep = 64ull << 20;
        double s = free > keep ? double(free - keep) / per : 0;
        return int(std::min(s, 30 * 60.0));
    }

    bool flash_fires() const {
        if (!photo_mode(mode_)) return false;
        if (set(kFlash) == 1) return true;
        if (set(kFlash) == 2) return false;
        return mode_ != kLandscape && mode_ != kNight && mode_ != kSports && scene_ev_ < -1.4;
    }

    void update_osd() {
        bool play = mode_ == kPlay;
        bool hide = osd_off_ && !play;
        lv_obj_update_flag(osd_, LV_OBJ_FLAG_HIDDEN, hide || play || (mode_ == kQr && !qr_text_.empty()));
        lv_obj_update_flag(af_, LV_OBJ_FLAG_HIDDEN, hide || !photo_mode(mode_) || phase_ == Phase::Review);
        lv_obj_update_flag(grid_, LV_OBJ_FLAG_HIDDEN, set(kGrid) == 0 || play || mode_ == kQr || phase_ == Phase::Review);
        uint32_t af = phase_ == Phase::Focus ? kAfLock : kOsd;
        for (auto* k : af_corner_) lv_obj_set_style_border_color(k, c(af), 0);
        if (play) return;

        // Top left: the mode (and REC while a movie runs).
        if (phase_ == Phase::Review) {
            lv_label_set_text(osd_mode_, (LV_SYMBOL_PLAY " " + shot_name(shot_path_)).c_str());
            lv_obj_set_style_text_color(osd_mode_, c(kOsd), 0);
        } else if (recording()) {
            bool on = (lv_tick_get() / 500) % 2 == 0;
            lv_label_set_text(osd_mode_, (std::string(on ? LV_SYMBOL_STOP : " ") + " REC " +
                                          clock_text(int((lv_tick_get() - rec_t0_) / 1000)))
                                             .c_str());
            lv_obj_set_style_text_color(osd_mode_, c(kRec), 0);
        } else {
            lv_label_set_text(osd_mode_, mode_ == kMovie ? LV_SYMBOL_VIDEO " STBY" : kModeInfo[mode_].osd);
            lv_obj_set_style_text_color(osd_mode_, c(kOsd), 0);
        }

        // Top right: size, quality and shots left (or movie time left).
        std::string right;
        if (mode_ == kMovie) {
            right = std::string(set(kMovieSize) == 0 ? "320" : "640") + (set(kMovieSound) == 0 ? "" : " MUTE") +
                    "  " + clock_text(recording() ? movie_seconds_left() - int((lv_tick_get() - rec_t0_) / 1000)
                                                  : movie_seconds_left());
        } else if (mode_ == kQr) {
            right = "";
        } else {
            int n = shots_left();
            right = std::string(kSizes[set(kSize)].tag) + (set(kQuality) == 0 ? " F" : " N") + "  [" +
                    std::to_string(n) + "]";
        }
        lv_label_set_text(osd_shots_, right.c_str());
        lv_obj_update_flag(osd_shots_, LV_OBJ_FLAG_HIDDEN, right.empty());
        lv_obj_align(osd_shots_, LV_ALIGN_TOP_RIGHT, -3, 2);

        // Second line: flash, self-timer, white balance, colours, exposure.
        std::string icons;
        if (photo_mode(mode_)) {
            int fl = set(kFlash);
            icons += fl == 2 ? LV_SYMBOL_CHARGE "off" : fl == 1 ? LV_SYMBOL_CHARGE : LV_SYMBOL_CHARGE "A";
            if (fl == 0 && flash_fires()) icons += "!";
            if (set(kTimer)) icons += std::string("  " ZS_ICON_CLOCK) + (set(kTimer) == 1 ? "2" : "10");
            if (set(kStamp)) icons += "  DATE";
        }
        if (mode_ != kQr) {
            if (set(kWb)) icons += std::string("  ") + kWbTag[set(kWb)];
            if (set(kColour)) icons += std::string("  ") + kColourTag[set(kColour)];
            if (set(kEv) != 6 && mode_ != kMovie) icons += "  " + set_defs()[kEv].values[size_t(set(kEv))];
        }
        if (mode_ == kQr) icons = "Point at a QR code";
        while (!icons.empty() && icons[0] == ' ') icons.erase(0, 1);
        lv_label_set_text(osd_icons_, icons.c_str());
        lv_obj_update_flag(osd_icons_, LV_OBJ_FLAG_HIDDEN, icons.empty());

        BatteryInfo b = hal().battery();
        const char* sym = b.percent < 0 ? LV_SYMBOL_BATTERY_FULL
                          : b.percent > 80 ? LV_SYMBOL_BATTERY_FULL
                          : b.percent > 55 ? LV_SYMBOL_BATTERY_3
                          : b.percent > 30 ? LV_SYMBOL_BATTERY_2
                          : b.percent > 10 ? LV_SYMBOL_BATTERY_1
                                           : LV_SYMBOL_BATTERY_EMPTY;
        lv_label_set_text(osd_batt_, b.charging ? (std::string(sym) + LV_SYMBOL_CHARGE).c_str() : sym);
        lv_obj_set_style_text_color(osd_batt_, c(b.percent >= 0 && b.percent <= 10 ? kRec : kOsd), 0);

        bool stamp = photo_mode(mode_) && set(kStamp) != 0;
        lv_label_set_text(osd_stamp_, stamp ? stamp_text(std::time(nullptr), set(kStamp) == 2).c_str() : "");
        lv_obj_align(osd_stamp_, LV_ALIGN_BOTTOM_RIGHT, -4, -2);

        // The zoom bar, for a moment after W or T.
        if (zoom_shown_until_) {
            int lit = int(std::lround((zoom_ - 1) / 3.0 * 10));
            std::string bar = "W ";
            for (int i = 0; i < 10; ++i) bar += i < lit ? "|" : ".";
            bar += fmt(" T  %.1fx", zoom_);
            lv_label_set_text(osd_zoom_, bar.c_str());
            lv_obj_remove_flag(osd_zoom_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(osd_zoom_, LV_ALIGN_BOTTOM_MID, 0, -18);
        } else {
            lv_obj_add_flag(osd_zoom_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    // The lamp: green when ready, orange blinking while the card is written,
    // red for the self-timer (blinking) and while recording.
    void update_led(uint32_t now) {
        uint32_t col = kLedGreen;
        bool on = true;
        if (phase_ == Phase::Capture || phase_ == Phase::Process) {
            col = kLedOrange;
            on = (now / 150) % 2 == 0;
        } else if (phase_ == Phase::Timer) {
            col = kRec;
            on = timer_led_on_;
        } else if (recording()) {
            col = kRec;
        } else if (!camera_on_ && mode_ != kPlay) {
            col = 0x6b6b6b;
        }
        lv_obj_set_style_bg_color(led_, c(on ? col : 0x3a3d42), 0);
        lv_obj_set_style_shadow_width(led_, on ? 6 : 0, 0);
        lv_obj_set_style_shadow_color(led_, c(col), 0);
        if (recording() && (now / 500) % 2 != rec_blink_) {
            rec_blink_ = (now / 500) % 2;
            update_osd();
        }
    }

    // ---- Taking a photo ----
    void shutter() {
        if (phase_ != Phase::Live || !camera_on_ || cam_state_ != CamState::Running) {
            if (camera_on_ && cam_state_ != CamState::Running) shell_toast("The camera is still starting");
            return;
        }
        if (shots_left() <= 0) {
            show_msg("CARD FULL");
            return;
        }
        if (set(kTimer)) {
            phase_ = Phase::Timer;
            timer_end_ = lv_tick_get() + (set(kTimer) == 1 ? 2000 : 10000);
            timer_beat_ = 0;
            lv_obj_remove_flag(count_, LV_OBJ_FLAG_HIDDEN);
            timer_tick(lv_tick_get());
            return;
        }
        focus();
    }

    // The self-timer: the lamp blinks once a second, then fast for the last two.
    void timer_tick(uint32_t now) {
        if (now >= timer_end_) {
            lv_obj_add_flag(count_, LV_OBJ_FLAG_HIDDEN);
            timer_led_on_ = false;
            hal().set_led(Hal::Led::Status1, false);
            focus();
            return;
        }
        uint32_t left = timer_end_ - now;
        uint32_t period = left <= 2000 ? 250 : 1000;
        uint32_t beat = left / period;
        if (beat != timer_beat_) {
            timer_beat_ = beat;
            timer_led_on_ = true;
            timer_led_at_ = now;
            hal().set_led(Hal::Led::Status1, true);
            beep(left <= 2000 ? 2400 : 2000, 30);
        } else if (timer_led_on_ && now - timer_led_at_ > period / 2) {
            timer_led_on_ = false;
            hal().set_led(Hal::Led::Status1, false);
        }
        lv_label_set_text(count_, std::to_string((left + 999) / 1000).c_str());
        lv_obj_align(count_, LV_ALIGN_CENTER, 0, 0);
    }

    void cancel_shot() {
        phase_ = Phase::Live;
        lv_obj_add_flag(count_, LV_OBJ_FLAG_HIDDEN);
        hal().set_led(Hal::Led::Status1, false);
        timer_led_on_ = false;
        update_osd();
    }

    // Focus lock: the brackets go green with the double beep.
    void focus() {
        phase_ = Phase::Focus;
        focus_t0_ = lv_tick_get();
        beep(2700, 35);
        beep_later(110, 2700, 35);
        update_osd();
    }
    void focus_tick(uint32_t now) {
        if (now - focus_t0_ >= 420) capture();
    }

    void capture() {
        // The newest frame: the photo in the simulator, the fallback on the Cardputer.
        CameraFrame f;
        live_.w = 0;
        if (hal().scan_frame(f) || last_w_) {
            if (f.y) {
                live_.w = f.w;
                live_.h = f.h;
                live_.turned = turned_;
                live_.data.assign(f.y, f.y + size_t(f.w) * f.h * 3 / 2);
            }
        }
        fire_flash_ = flash_fires();
        // The shutter: a click, the LCD dark for a moment.
        beep(1900, 12);
        beep_later(80, 700, 25);
        lv_obj_remove_flag(blackout_, LV_OBJ_FLAG_HIDDEN);
        blackout_until_ = lv_tick_get() + (fire_flash_ ? 260 : 140);
        if (fire_flash_) lv_obj_set_style_bg_color(blackout_, c(0xffffff), 0);   // the flash lights the scene
        else lv_obj_set_style_bg_color(blackout_, c(0x000000), 0);
        phase_ = Phase::Capture;
        update_osd();
        shot_path_ = next_path("IMG_", ".JPG");
        if (shot_path_.empty()) {
            shell_toast("Couldn't make the DCIM folder");
            back_to_live();
            return;
        }
        const Size& s = kSizes[set(kSize)];
        if (!kit::simulated() && kit::have("rpicam-still")) {
            // The full-size picture: the stream lets go of the sensor and
            // rpicam-still takes it at the size picked, the zoom as its crop.
            hal().scan_stop();
            still_path_ = home_dir() + "/.cache/digicam-still.yuv";
            mkdirs(home_dir() + "/.cache");
            std::remove(still_path_.c_str());
            double side = 1.0 / zoom_, off = (1.0 - side) / 2;
            std::vector<std::string> argv = {"rpicam-still", "--nopreview", "--timeout", "700", "--encoding", "yuv420",
                                             "--width", std::to_string(s.w), "--height", std::to_string(s.h),
                                             "--roi", fmt("%.4f,%.4f,%.4f,%.4f", off, off, side, side),
                                             "--output", still_path_};
            argv.insert(argv.end(), {"--rotation", still_rotation_});
            if (mode_ == kNight) argv.insert(argv.end(), {"--exposure", "long"});
            if (mode_ == kSports) argv.insert(argv.end(), {"--exposure", "sport"});
            job_.reset();
            job_.start(argv);
            capture_t0_ = lv_tick_get();
        } else {
            capture_tick();
        }
    }

    // rpicam-still finished (or there is none): develop and save on a worker.
    void capture_tick() {
        const Size& s = kSizes[set(kSize)];
        bool device = !kit::simulated() && kit::have("rpicam-still");
        if (device && job_.running()) {
            if (lv_tick_get() - capture_t0_ > 15000) job_.cancel();
            return;
        }
        auto src = std::make_shared<YuvCopy>();
        double zoom = zoom_;
        int ow = s.w, oh = s.h;
        bool fallback = false;
        if (device) {
            std::vector<uint8_t> raw;
            size_t want = size_t(s.w) * s.h * 3 / 2;
            if (job_.status() == kit::Done::Ok && read_file(still_path_, raw) && raw.size() >= want) {
                src->w = s.w;
                src->h = s.h;
                if (raw.size() == want) {
                    src->data = std::move(raw);
                } else {
                    // Rows padded to a stride: take each row's first w bytes.
                    size_t stride = raw.size() * 2 / 3 / size_t(s.h);
                    src->data.resize(want);
                    uint8_t* o = src->data.data();
                    for (int y = 0; y < s.h; ++y, o += s.w) std::memcpy(o, &raw[size_t(y) * stride], size_t(s.w));
                    const uint8_t* up = raw.data() + stride * size_t(s.h);
                    for (int p = 0; p < 2; ++p)
                        for (int y = 0; y < s.h / 2; ++y, o += s.w / 2)
                            std::memcpy(o, up + (size_t(p) * (s.h / 2) + size_t(y)) * (stride / 2), size_t(s.w / 2));
                }
                zoom = 1;   // rpicam-still cropped (and turned) already
                src->turned = false;
            } else {
                fallback = true;
            }
            std::remove(still_path_.c_str());
        }
        if (!device || fallback) {
            if (live_.w == 0) {
                shell_toast("Couldn't take the photo");
                back_to_live();
                return;
            }
            *src = std::move(live_);
            live_ = YuvCopy{};
            if (fallback) {
                ow = 640;
                oh = 480;
                shell_toast("Saved at 640 x 480: the full-size shot failed");
            }
        }
        phase_ = Phase::Process;
        done_ = false;
        saved_ok_ = false;
        Look lk = look(fire_flash_);
        int quality = set(kQuality) == 0 ? 92 : 78;
        int stamp = set(kStamp);
        std::string path = shot_path_;
        long when = long(std::time(nullptr));
        review_.assign(size_t(kLcdW) * kLcdH, 0);
        uint16_t* review = review_.data();
        worker_ = std::thread([this, src, zoom, ow, oh, lk, quality, stamp, path, when, review] {
            Developer dev(lk);
            Rgb pic;
            pic.w = ow;
            pic.h = oh;
            pic.px.resize(size_t(ow) * oh * 3);
            dev.develop(src->view(), zoom, ow, oh, pic.px.data(), ow * 3);
            if (stamp) stamp_date(pic.px.data(), ow, oh, ow * 3, when, stamp == 2);
            char dt[32];
            std::time_t tt = when;
            std::tm lt{};
            localtime_r(&tt, &lt);
            std::strftime(dt, sizeof dt, "%Y:%m:%d %H:%M:%S", &lt);
            std::vector<uint8_t> jpg =
                jpeg_encode(pic.px.data(), ow, oh, quality, exif_block("ZeroOS", "DigiCam", dt, ow, oh));
            saved_ok_ = write_file(path, jpg);
            fit_whole(pic, review, kLcdW, kLcdH, kLcdW);
            done_ = true;
        });
    }

    void process_done() {
        worker_.join();
        if (!saved_ok_) shell_toast("Couldn't save the photo: is the card full?");
        int secs = set(kReview) == 0 ? 0 : set(kReview) == 1 ? 2 : 5;
        bool device = !kit::simulated() && kit::have("rpicam-still");
        if (device && camera_on_) hal().scan_start();   // warm up while the photo is shown
        if (saved_ok_ && secs) {
            phase_ = Phase::Review;
            review_until_ = lv_tick_get() + uint32_t(secs) * 1000;
            pix_.swap(review_);
            pix_dsc_.data = reinterpret_cast<const uint8_t*>(pix_.data());
            lv_image_set_src(img_, &pix_dsc_);
            lv_obj_invalidate(img_);
            show_msg("");
            update_osd();
        } else {
            back_to_live();
        }
    }

    void back_to_live() {
        phase_ = Phase::Live;
        cam_state_ = CamState::Off;   // so poll() says "Starting..." while the stream comes back
        hal().set_led(Hal::Led::Status1, false);
        if (camera_on_ && hal().scan_state() == CamState::Off) hal().scan_start();
        update_osd();
    }

    // DCIM/100DIGIC/IMG_0001.JPG and on: one number for photos and movies,
    // a new folder after 9999.
    std::string next_path(const char* prefix, const char* ext) {
        if (next_number_ == 0) {
            next_folder_ = 100;
            next_number_ = 1;
            for (auto& sub : list_dir_sorted(dcim_dir(), true)) {
                if (sub.size() != 8 || sub.substr(3) != "DIGIC" || !std::isdigit((unsigned char)sub[0])) continue;
                int folder = std::atoi(sub.substr(0, 3).c_str());
                for (auto& f : list_dir_sorted(dcim_dir() + "/" + sub, false)) {
                    if (f.size() < 8 || !std::isdigit((unsigned char)f[4])) continue;
                    int n = std::atoi(f.substr(4, 4).c_str());
                    if (folder > next_folder_ || (folder == next_folder_ && n >= next_number_)) {
                        next_folder_ = folder;
                        next_number_ = n + 1;
                    }
                }
            }
        }
        if (next_number_ > 9999) {
            next_number_ = 1;
            ++next_folder_;
        }
        std::string dir = dcim_dir() + fmt("/%03dDIGIC", next_folder_);
        mkdirs(dir);
        struct stat st;
        if (stat(dir.c_str(), &st) != 0) return "";
        return dir + fmt("/%s%04d%s", prefix, next_number_++, ext);
    }

    // ---- Movies ----
    bool recording() const { return avi_.is_open(); }

    void start_movie() {
        if (!camera_on_ || cam_state_ != CamState::Running) {
            if (camera_on_) shell_toast("The camera is still starting");
            return;
        }
        if (movie_seconds_left() < 2) {
            show_msg("CARD FULL");
            return;
        }
        movie_path_ = next_path("MVI_", ".AVI");
        int w = set(kMovieSize) == 0 ? 320 : 640, h = w * 3 / 4;
        rec_sound_ = set(kMovieSound) == 0 && hal().record_start();
        rec_wav_ = rec_sound_ ? hal().record_state().path : "";
        rec_wav_off_ = 0;
        if (movie_path_.empty() || !avi_.open(movie_path_, w, h, rec_sound_ ? 16000 : 0)) {
            if (rec_sound_) hal().record_stop();
            shell_toast("Couldn't start the movie: is the card full?");
            return;
        }
        movie_w_ = w;
        movie_h_ = h;
        movie_rgb_.resize(size_t(w) * h * 3);
        movie_dev_ = std::make_unique<Developer>(look(false));
        rec_t0_ = lv_tick_get();
        rec_shown_s_ = -1;
        beep(2400, 40);
        hal().set_led(Hal::Led::Status1, true);
        update_osd();
    }

    void record_frame(const Yuv& y) {
        movie_dev_->develop(y, zoom_, movie_w_, movie_h_, movie_rgb_.data(), movie_w_ * 3);
        if (!avi_.add_frame(jpeg_encode(movie_rgb_.data(), movie_w_, movie_h_, 80))) {
            stop_movie();
            shell_toast("The movie stopped: the card is full");
            return;
        }
        feed_sound();
    }

    // The sound: the HAL's recorder writes a WAV as it goes; what is new in
    // it goes into the movie next to the frames.
    void feed_sound() {
        if (!rec_sound_ || rec_wav_.empty()) return;
        FILE* f = std::fopen(rec_wav_.c_str(), "rb");
        if (!f) return;
        if (rec_wav_off_ == 0) {   // find the 'data' chunk
            uint8_t h[512];
            size_t n = std::fread(h, 1, sizeof h, f);
            for (size_t i = 12; i + 8 <= n;) {
                uint32_t len = uint32_t(h[i + 4] | h[i + 5] << 8 | h[i + 6] << 16) | uint32_t(h[i + 7]) << 24;
                if (!std::memcmp(h + i, "data", 4)) {
                    rec_wav_off_ = long(i + 8);
                    break;
                }
                if (len > 4096) break;
                i += 8 + len + (len & 1);
            }
            if (rec_wav_off_ == 0) {
                std::fclose(f);
                return;
            }
        }
        std::fseek(f, rec_wav_off_, SEEK_SET);
        std::vector<uint8_t> buf(64 * 1024);
        size_t n;
        while ((n = std::fread(buf.data(), 1, buf.size(), f)) > 0) {
            n &= ~size_t(1);
            if (!n) break;
            avi_.add_sound(buf.data(), n);
            rec_wav_off_ += long(n);
        }
        std::fclose(f);
    }

    void stop_movie() {
        if (!recording()) return;
        double secs = (lv_tick_get() - rec_t0_) / 1000.0;
        if (rec_sound_) {
            hal().record_stop();
            feed_sound();
            if (!rec_wav_.empty()) hal().delete_recording(rec_wav_);
        }
        int frames = avi_.frames();
        bool ok = avi_.close(secs);
        hal().set_led(Hal::Led::Status1, false);
        if (frames == 0) std::remove(movie_path_.c_str());
        if (closing_) return;
        beep(2400, 25);
        beep_later(120, 2400, 25);
        shell_toast(!ok ? "The movie may be incomplete: the card is full?"
                        : frames == 0 ? "Nothing recorded"
                                      : "Saved " + shot_name(movie_path_) + " (" + clock_text(int(secs)) + ")");
        update_osd();
    }

    // ---- The menu ----
    void open_menu() {
        menu_tab_ = mode_ == kMovie ? 1 : 0;
        menu_row_ = 0;
        menu_top_ = 0;
        menu_ = lv_obj_create(lcd_);
        style_plain(menu_);
        lv_obj_set_size(menu_, kLcdW, kLcdH);
        lv_obj_set_style_bg_color(menu_, c(kMenuBg), 0);
        lv_obj_set_style_bg_opa(menu_, LV_OPA_COVER, 0);
        lv_obj_remove_flag(menu_, LV_OBJ_FLAG_SCROLLABLE);
        beep(2200, 10);
        draw_menu();
    }
    void close_menu() {
        if (!menu_) return;
        lv_obj_delete(menu_);
        menu_ = nullptr;
        save_settings();
        update_osd();
    }

    std::vector<int> menu_items() const {
        std::vector<int> v;
        for (int i = 0; i < kSets; ++i)
            if (set_defs()[size_t(i)].tab == menu_tab_) v.push_back(i);
        return v;
    }

    void draw_menu() {
        lv_obj_clean(menu_);
        static const char* const kTabs[] = {ZS_ICON_CAMERA " REC", LV_SYMBOL_VIDEO " MOVIE", LV_SYMBOL_SETTINGS " SETUP"};
        for (int t = 0; t < 3; ++t) {
            lv_obj_t* tab = lv_obj_create(menu_);
            style_plain(tab);
            lv_obj_set_pos(tab, t * 64, 0);
            lv_obj_set_size(tab, 64, 18);
            bool sel = t == menu_tab_;
            lv_obj_set_style_bg_color(tab, c(sel ? kMenuSel : kMenuRow), 0);
            lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(tab, 1, 0);
            lv_obj_set_style_border_color(tab, c(sel && menu_row_ < 0 ? kMenuGold : kMenuBg), 0);
            lv_obj_t* l = label(tab, kTabs[t], &zs_font_12, sel ? kMenuGold : 0x8ea3c9);
            lv_obj_center(l);
        }
        std::vector<int> items = menu_items();
        const int rows = 6, rh = 17;
        if (menu_row_ >= 0) {
            if (menu_row_ < menu_top_) menu_top_ = menu_row_;
            if (menu_row_ >= menu_top_ + rows) menu_top_ = menu_row_ - rows + 1;
        }
        for (int r = 0; r < rows && menu_top_ + r < int(items.size()); ++r) {
            int idx = menu_top_ + r, s = items[size_t(idx)];
            bool sel = idx == menu_row_;
            lv_obj_t* row = lv_obj_create(menu_);
            style_plain(row);
            lv_obj_set_pos(row, 2, 20 + r * rh);
            lv_obj_set_size(row, kLcdW - 4, rh - 1);
            lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
            if (sel) {
                lv_obj_set_style_bg_color(row, c(kMenuSel), 0);
                lv_obj_set_style_bg_grad_color(row, c(kMenuSelLow), 0);
                lv_obj_set_style_bg_grad_dir(row, LV_GRAD_DIR_VER, 0);
                lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
                lv_obj_set_style_radius(row, 2, 0);
            }
            const SetDef& d = set_defs()[size_t(s)];
            lv_obj_t* k = label(row, d.label, &zs_font_12, sel ? kMenuGold : 0xe6ebf5);
            lv_obj_align(k, LV_ALIGN_LEFT_MID, 4, 0);
            std::string v = s == kReset ? (sel ? "Enter" : "") : d.values[size_t(sets_[s])];
            if (s == kSize) v = v.substr(0, v.find(' '));
            if (sel && s != kReset) v = std::string(LV_SYMBOL_LEFT " ") + v + " " LV_SYMBOL_RIGHT;
            lv_obj_t* val = label(row, v.c_str(), &zs_font_12, sel ? 0xffffff : 0x9fb4da);
            lv_obj_align(val, LV_ALIGN_RIGHT_MID, -4, 0);
        }
        // The footer: what the keys do, and where in a long tab this is.
        lv_obj_t* foot = lv_obj_create(menu_);
        style_plain(foot);
        lv_obj_set_size(foot, kLcdW, 20);
        lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(foot, c(kMenuRow), 0);
        lv_obj_set_style_bg_opa(foot, LV_OPA_COVER, 0);
        lv_obj_t* fl = label(foot, menu_row_ < 0 ? ", / tab   ; . item   M close" : ", / change   ; . item   M close",
                             &zs_font_12, 0x8ea3c9);
        lv_obj_align(fl, LV_ALIGN_LEFT_MID, 4, 0);
        if (int(items.size()) > rows) {
            lv_obj_t* m = label(foot, fmt("%d/%d", (menu_row_ < 0 ? 0 : menu_row_) + 1, int(items.size())).c_str(),
                                &zs_font_12, 0x5d76a8);
            lv_obj_align(m, LV_ALIGN_RIGHT_MID, -4, 0);
        }
    }

    void menu_key(uint32_t key) {
        std::vector<int> items = menu_items();
        bool up = key == LV_KEY_UP || key == ';', down = key == LV_KEY_DOWN || key == '.';
        bool left = key == LV_KEY_LEFT || key == ',', right = key == LV_KEY_RIGHT || key == '/';
        if (key == 'm' || key == 'M') {
            close_menu();
            return;
        }
        if (key >= '1' && key <= '3') {
            menu_tab_ = int(key - '1');
            menu_row_ = 0;
            menu_top_ = 0;
        } else if (up) {
            menu_row_ = menu_row_ <= 0 ? -1 : menu_row_ - 1;
        } else if (down) {
            menu_row_ = std::min(menu_row_ + 1, int(items.size()) - 1);
        } else if (menu_row_ < 0 && (left || right)) {
            menu_tab_ = (menu_tab_ + (right ? 1 : 2)) % 3;
            menu_top_ = 0;
        } else if (menu_row_ >= 0 && (left || right || key == LV_KEY_ENTER)) {
            int s = items[size_t(menu_row_)];
            if (s == kReset) {
                if (key == LV_KEY_ENTER)
                    shell_confirm("Reset DigiCam's settings?", "Size, flash, colours and the rest go back to how they came.",
                                  "Reset", [this] {
                                      for (int i = 0; i < kSets; ++i) sets_[i] = set_defs()[size_t(i)].dflt;
                                      after_setting_change();
                                      if (menu_) draw_menu();
                                      shell_toast("Settings reset");
                                  });
                return;
            }
            int n = int(set_defs()[size_t(s)].values.size());
            int d = left ? -1 : 1;
            sets_[s] = s == kEv ? std::clamp(sets_[s] + d, 0, n - 1) : (sets_[s] + d + n) % n;
            after_setting_change();
        } else {
            return;
        }
        beep(2200, 8);
        draw_menu();
    }

    // ---- Help: the quick guide card ----
    void open_help() {
        help_ = lv_obj_create(root_);
        style_plain(help_);
        lv_obj_set_size(help_, kScreenW, kContentH);
        lv_obj_set_style_bg_color(help_, c(0xf4f1e8), 0);   // the printed card in the box
        lv_obj_set_style_bg_opa(help_, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(help_, 5, 0);
        lv_obj_remove_flag(help_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t* t = label(help_, "DigiCam  QUICK GUIDE", &zs_font_14, 0x1a2a5a);
        lv_obj_set_pos(t, 0, 0);
        lv_obj_t* close = label(help_, "H or Esc closes", &zs_font_12, 0x6a6f78);
        lv_obj_align(close, LV_ALIGN_TOP_RIGHT, 0, 2);
        static const char* const kLeft =
            "Enter  Shutter / movie\n"
            "W  T   Zoom out / in\n"
            "D  , /  Next, previous mode\n"
            "1 - 8  Pick a mode\n"
            "; .    Exposure +/-\n"
            "F  S   Flash, self-timer\n"
            "I      Icons on / off";
        static const char* const kRight =
            "M   Menu\n"
            "P   Playback\n"
            "Q   QR codes\n"
            "PLAYBACK\n"
            ", /  Previous, next\n"
            "W T  Index, magnify\n"
            "Del  Erase   Esc back";
        lv_obj_t* l = label(help_, kLeft, &zs_font_12, 0x23262b);
        lv_obj_set_pos(l, 0, 20);
        lv_obj_set_style_text_line_space(l, -2, 0);
        lv_obj_t* r = label(help_, kRight, &zs_font_12, 0x23262b);
        lv_obj_set_pos(r, 168, 20);
        lv_obj_set_style_text_line_space(r, -2, 0);
        lv_obj_t* foot = label(help_, "The arrow keys work too: Fn + F, Z, X, C.", &zs_font_12, 0x6a6f78);
        lv_obj_align(foot, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    }
    void close_help() {
        lv_obj_delete(help_);
        help_ = nullptr;
    }

    // ---- Playback ----
    void open_playback() {
        shots_ = all_shots();
        shot_ = shots_.empty() ? -1 : int(shots_.size()) - 1;   // the newest first
        mag_ = 1;
        index_view_ = false;
        thumbs_.clear();
        show_shot();
    }

    // Decode a picture (or a movie's first frame) at least min_w x min_h.
    bool load(const std::string& path, int min_w, int min_h, Rgb& out, AviInfo* info = nullptr) {
        std::vector<uint8_t> data;
        if (is_movie(path)) {
            AviInfo local;
            AviInfo& in = info ? *info : local;
            return avi_read(path, in) && avi_frame(path, in, 0, data) &&
                   jpeg_decode(data.data(), data.size(), min_w, min_h, out);
        }
        return read_file(path, data) && jpeg_decode(data.data(), data.size(), min_w, min_h, out);
    }

    void show_shot() {
        show_msg("");
        std::fill(pix_.begin(), pix_.end(), 0);
        lv_obj_add_flag(osd_, LV_OBJ_FLAG_HIDDEN);
        drop_play_osd();
        if (shot_ < 0) {
            lv_obj_invalidate(img_);
            show_msg("No pictures yet");
            return;
        }
        if (index_view_) {
            draw_index();
            return;
        }
        const std::string& path = shots_[size_t(shot_)];
        AviInfo info;
        Rgb pic;
        bool movie = is_movie(path);
        bool ok = load(path, kLcdW * mag_, kLcdH * mag_, pic, &info);
        if (!ok) {
            show_msg(movie ? "Can't play this movie" : "Can't show this picture");
        } else if (mag_ > 1) {
            double cw = pic.w / double(mag_), ch = pic.h / double(mag_);
            double cx = std::clamp(pan_x_ * pic.w - cw / 2, 0.0, pic.w - cw);
            double cy = std::clamp(pan_y_ * pic.h - ch / 2, 0.0, pic.h - ch);
            fit_rgb(pic, cx, cy, cw, ch, pix_.data(), kLcdW, kLcdH, kLcdW);
        } else {
            fit_whole(pic, pix_.data(), kLcdW, kLcdH, kLcdW);
        }
        lv_obj_invalidate(img_);

        // The playback icons: name and count above, date and size below.
        play_osd_ = lv_obj_create(lcd_);
        style_plain(play_osd_);
        lv_obj_set_size(play_osd_, kLcdW, kLcdH);
        lv_obj_remove_flag(play_osd_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t* a = osd_label(play_osd_);
        lv_label_set_text(a, (std::string(movie ? LV_SYMBOL_VIDEO " " : LV_SYMBOL_PLAY " ") + shot_name(path)).c_str());
        lv_obj_set_pos(a, 3, 2);
        lv_obj_t* b = osd_label(play_osd_);
        lv_label_set_text(b, fmt("%d/%d", shot_ + 1, int(shots_.size())).c_str());
        lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -3, 2);
        struct stat st;
        char when[32] = "";
        if (stat(path.c_str(), &st) == 0) {
            std::tm lt{};
            std::time_t t = st.st_mtime;
            localtime_r(&t, &lt);
            std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &lt);
        }
        lv_obj_t* d = osd_label(play_osd_);
        lv_label_set_text(d, when);
        lv_obj_align(d, LV_ALIGN_BOTTOM_LEFT, 3, -2);
        std::string size;
        if (movie && ok) size = clock_text(int(info.seconds() + 0.5)) + fmt("  %d", info.w);
        else if (ok) {
            std::vector<uint8_t> data;
            int w = 0, h = 0;
            if (read_file(path, data)) jpeg_size(data.data(), data.size(), w, h);
            size = fmt("%dx%d", w, h);
        }
        if (mag_ > 1) size = fmt("x%d", mag_);
        lv_obj_t* e = osd_label(play_osd_);
        lv_label_set_text(e, size.c_str());
        lv_obj_align(e, LV_ALIGN_BOTTOM_RIGHT, -3, -2);
        if (movie && ok) {
            lv_obj_t* p = osd_label(play_osd_, &zs_font_14);
            lv_label_set_text(p, LV_SYMBOL_PLAY "  Enter");
            lv_obj_center(p);
            movie_hint_ = p;
        }
    }

    void drop_play_osd() {
        if (play_osd_) lv_obj_delete(play_osd_);
        play_osd_ = nullptr;
        movie_hint_ = nullptr;   // it was on play_osd_
    }

    // Index: nine at a time, the picked one framed in orange.
    void draw_index() {
        constexpr int tw = 60, th = 45;
        int first = shot_ / 9 * 9;
        play_osd_ = lv_obj_create(lcd_);
        style_plain(play_osd_);
        lv_obj_set_size(play_osd_, kLcdW, kLcdH);
        lv_obj_remove_flag(play_osd_, LV_OBJ_FLAG_SCROLLABLE);
        for (int i = 0; i < 9 && first + i < int(shots_.size()); ++i) {
            int x = 4 + (i % 3) * 63, y = 3 + (i / 3) * 47;
            const std::string& path = shots_[size_t(first + i)];
            auto it = thumbs_.find(path);
            if (it == thumbs_.end()) {
                std::vector<uint16_t> t(size_t(tw) * th, 0);
                Rgb pic;
                if (load(path, tw, th, pic)) fit_whole(pic, t.data(), tw, th, tw);
                if (thumbs_.size() > 64) thumbs_.clear();
                it = thumbs_.emplace(path, std::move(t)).first;
            }
            for (int r = 0; r < th; ++r)
                std::memcpy(&pix_[size_t(y + r) * kLcdW + x], &it->second[size_t(r) * tw], tw * 2);
            if (first + i == shot_) {
                lv_obj_t* f = lv_obj_create(play_osd_);
                style_plain(f);
                lv_obj_set_pos(f, x - 2, y - 2);
                lv_obj_set_size(f, tw + 4, th + 4);
                lv_obj_set_style_border_width(f, 2, 0);
                lv_obj_set_style_border_color(f, c(kStampOrange), 0);
            }
            if (is_movie(path)) {
                lv_obj_t* m = label(play_osd_, LV_SYMBOL_VIDEO, &zs_font_12, kOsd);
                lv_obj_set_pos(m, x + 2, y + 1);
            }
        }
        lv_obj_invalidate(img_);
    }

    void play_key(uint32_t key) {
        if (key == 'm' || key == 'M') return;   // nothing to set in playback
        if (key >= '1' && key <= '8') {
            pick_mode(int(key - '1'));
            return;
        }
        if (key == 'd') {
            pick_mode(mode_ + 1);
            return;
        }
        if (key == 'D') {
            pick_mode(mode_ - 1);
            return;
        }
        if (key == 'p' || key == 'P') {
            pick_mode(last_shoot_mode_);
            return;
        }
        if (key == LV_KEY_ENTER || key == ' ') {
            if (mplay_.open) {
                pause_movie_playback(!mplay_.paused);
                return;
            }
            if (index_view_) {
                index_view_ = false;
                show_shot();
                return;
            }
            if (shot_ >= 0 && is_movie(shots_[size_t(shot_)])) start_movie_playback();
            return;
        }
        if (shot_ < 0) return;
        bool left = key == LV_KEY_LEFT || key == ',', right = key == LV_KEY_RIGHT || key == '/';
        bool up = key == LV_KEY_UP || key == ';', down = key == LV_KEY_DOWN || key == '.';
        if (mplay_.open) return;
        if (mag_ > 1) {   // pan the magnified picture
            double step = 0.25 / mag_;
            if (left) pan_x_ -= step;
            else if (right) pan_x_ += step;
            else if (up) pan_y_ -= step;
            else if (down) pan_y_ += step;
            else if (key == 't' || key == 'T') mag_ = std::min(mag_ * 2, 4);
            else if (key == 'w' || key == 'W') mag_ /= 2;
            else return;
            pan_x_ = std::clamp(pan_x_, 0.0, 1.0);
            pan_y_ = std::clamp(pan_y_, 0.0, 1.0);
            show_shot();
            return;
        }
        int n = int(shots_.size());
        if (left || right || (index_view_ && (up || down))) {
            int d = left ? -1 : right ? 1 : up ? -3 : 3;
            shot_ = index_view_ ? std::clamp(shot_ + d, 0, n - 1) : (shot_ + d + n) % n;
            show_shot();
        } else if (key == 'w' || key == 'W') {
            index_view_ = true;
            show_shot();
        } else if (key == 't' || key == 'T') {
            if (index_view_) {
                index_view_ = false;
            } else if (!is_movie(shots_[size_t(shot_)])) {
                mag_ = 2;
                pan_x_ = pan_y_ = 0.5;
            }
            show_shot();
        } else if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL || key == kKeyBackspace || key == kKeyDel) {
            std::string path = shots_[size_t(shot_)];
            shell_confirm(is_movie(path) ? "Erase this movie?" : "Erase this picture?", shot_name(path), "Erase",
                          [this, path] {
                              if (std::remove(path.c_str()) != 0) {
                                  shell_toast("Couldn't erase it");
                                  return;
                              }
                              thumbs_.erase(path);
                              int keep = shot_;
                              shots_ = all_shots();
                              shot_ = shots_.empty() ? -1 : std::min(keep, int(shots_.size()) - 1);
                              shell_toast("Erased");
                              if (mode_ == kPlay) show_shot();
                          });
        }
    }

    struct MoviePlay {
        bool open = false, playing = false, paused = false;
        std::string path;
        AviInfo info;
        uint32_t t0 = 0, paused_at = 0;
        size_t shown = size_t(-1);
        bool sound = false;
    };

    void start_movie_playback() {
        const std::string& path = shots_[size_t(shot_)];
        mplay_ = MoviePlay{};
        if (!avi_read(path, mplay_.info)) {
            shell_toast("Can't play this movie");
            return;
        }
        mplay_.open = mplay_.playing = true;
        mplay_.path = path;
        mplay_.t0 = lv_tick_get();
        if (movie_hint_) lv_obj_add_flag(movie_hint_, LV_OBJ_FLAG_HIDDEN);
        std::string wav = home_dir() + "/.cache/digicam-sound.wav";
        mkdirs(home_dir() + "/.cache");
        if (avi_sound_to_wav(path, mplay_.info, wav)) mplay_.sound = hal().play(wav);
    }
    void pause_movie_playback(bool pause) {
        if (!mplay_.open || pause == mplay_.paused) return;
        uint32_t now = lv_tick_get();
        if (pause) mplay_.paused_at = now;
        else mplay_.t0 += now - mplay_.paused_at;
        mplay_.paused = pause;
        mplay_.playing = !pause;
        if (mplay_.sound) hal().set_paused(pause);
        if (movie_hint_) {
            lv_label_set_text(movie_hint_, pause ? LV_SYMBOL_PAUSE : "");
            lv_obj_update_flag(movie_hint_, LV_OBJ_FLAG_HIDDEN, !pause);
            lv_obj_center(movie_hint_);
        }
    }
    void stop_movie_playback() {
        if (!mplay_.open) return;
        if (mplay_.sound) hal().stop();
        std::remove((home_dir() + "/.cache/digicam-sound.wav").c_str());
        mplay_ = MoviePlay{};
    }
    void movie_playback_step() {
        double t = (lv_tick_get() - mplay_.t0) / 1000.0;
        size_t i = size_t(t * mplay_.info.fps);
        if (i >= mplay_.info.frames.size()) {
            stop_movie_playback();
            show_shot();
            return;
        }
        if (i == mplay_.shown) return;
        mplay_.shown = i;
        std::vector<uint8_t> data;
        Rgb pic;
        if (avi_frame(mplay_.path, mplay_.info, i, data) && jpeg_decode(data.data(), data.size(), kLcdW, kLcdH, pic)) {
            fit_whole(pic, pix_.data(), kLcdW, kLcdH, kLcdW);
            lv_obj_invalidate(img_);
        }
    }

    // ---- QR codes ----
    void qr_found(const QrResult& r, const CameraFrame& f) {
        // Outline the code on the picture (it is drawn with the zoom's crop).
        double cw = f.w / zoom_, ch = f.h / zoom_, x0 = (f.w - cw) / 2, y0 = (f.h - ch) / 2;
        auto px = [&](int i) {
            int x = int((r.x[i] - x0) * kLcdW / cw);
            return turned_ ? kLcdW - 1 - x : x;
        };
        auto py = [&](int i) {
            int y = int((r.y[i] - y0) * kLcdH / ch);
            return turned_ ? kLcdH - 1 - y : y;
        };
        for (int i = 0; i < 4; ++i) line(px(i), py(i), px((i + 1) % 4), py((i + 1) % 4), 0x07e0);
        lv_obj_invalidate(img_);
        qr_text_ = r.text;
        hal().scan_stop();   // the frozen picture stays; no need to keep the sensor on
        beep(1760, 50);

        WifiCode w;
        std::string body;
        const char* enter = "Save";
        if (parse_wifi(qr_text_, w)) {
            qr_kind_ = Kind::Wifi;
            lv_label_set_text(qr_title_, "Wi-Fi network");
            body = printable(w.ssid, 40) + "\n" + (w.password.empty() ? "Open, no password" : "Password included");
            enter = "Join";
        } else if (is_link(qr_text_)) {
            qr_kind_ = Kind::Link;
            lv_label_set_text(qr_title_, "Link");
            body = printable(qr_text_, 60);
            enter = "Open";
        } else if (is_sync_id(qr_text_)) {
            qr_kind_ = Kind::SyncId;
            lv_label_set_text(qr_title_, "Sync device");
            body = qr_text_.substr(0, 15) + "...";
            enter = "Add to Sync";
        } else {
            qr_kind_ = Kind::Text;
            lv_label_set_text(qr_title_, "QR code");
            body = printable(qr_text_, 60);
        }
        lv_label_set_text(qr_body_, body.c_str());
        lv_obj_remove_flag(qr_box_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(hints_, LV_OBJ_FLAG_HIDDEN);   // the bar covers them
        std::vector<Action> a;
        a.push_back({enter, 0, "Enter", [this] { qr_act(); }});
        a.push_back({"Save", 's', "S", [this] { save_text(); }});
        if (qr_kind_ == Kind::Link) a.push_back({"Open on monitor", 'o', "O", [this] { open_link(); }});
        a.push_back({"Scan again", 0, "Esc", nullptr});
        shell_set_actions(std::move(a));
        update_osd();
    }

    void qr_rescan() {
        qr_text_.clear();
        lv_obj_add_flag(qr_box_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(hints_, LV_OBJ_FLAG_HIDDEN);
        shell_set_actions({});
        seq_ = 0;
        cam_state_ = CamState::Off;
        hal().scan_start();
        update_osd();
    }

    // A two-pixel line on the picture, for the outline of a code.
    void line(int x0, int y0, int x1, int y1, uint16_t color) {
        int dx = std::abs(x1 - x0), dy = std::abs(y1 - y0), steps = dx > dy ? dx : dy;
        for (int i = 0; i <= steps; ++i) {
            int x = steps ? x0 + (x1 - x0) * i / steps : x0, y = steps ? y0 + (y1 - y0) * i / steps : y0;
            for (int oy = 0; oy < 2; ++oy)
                for (int ox = 0; ox < 2; ++ox)
                    if (x + ox >= 0 && x + ox < kLcdW && y + oy >= 0 && y + oy < kLcdH)
                        pix_[size_t(y + oy) * kLcdW + x + ox] = color;
        }
    }

    void open_link() {
        if (qr_kind_ != Kind::Link) return;
        if (hal().dock_open("browser", qr_text_)) shell_toast("Opened on the monitor");
        else shell_toast("Links open on a monitor, in Dock mode");
    }

    void qr_act() {
        WifiCode w;
        switch (qr_kind_) {
        case Kind::Wifi:
            parse_wifi(qr_text_, w);
            shell_toast("Connecting to " + w.ssid + "...");
            lv_refr_now(nullptr);   // connecting takes a few seconds: show the notice first
            shell_toast(hal().wifi_connect(w.ssid, w.password) ? "Connected to " + w.ssid : "Could not connect");
            break;
        case Kind::Link: open_link(); break;
        case Kind::SyncId:
            if (!hal().sync_running()) shell_toast("Turn on Sync first");
            else shell_toast(hal().sync_add_device(qr_text_, "") ? "Added; accept it on the other device too"
                                                                 : "Couldn't add that device");
            break;
        case Kind::Text: save_text(); break;
        }
    }

    void save_text() {
        std::string dir = home_dir() + "/Notes";
        mkdir(dir.c_str(), 0755);
        std::ofstream f(dir + "/scans.txt", std::ios::app);
        char when[32];
        std::time_t now = std::time(nullptr);
        std::tm lt{};
        localtime_r(&now, &lt);
        std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &lt);
        if (f) f << when << "  " << qr_text_ << "\n";
        shell_toast(f ? "Saved to Notes/scans.txt" : "Couldn't save to ~/Notes");
    }

    enum class Kind { Text, Wifi, Link, SyncId };

    lv_obj_t* root_ = nullptr;
    lv_timer_t* poll_ = nullptr;
    bool closing_ = false;
    // The body.
    std::vector<uint16_t> body_px_;
    lv_image_dsc_t body_dsc_{};
    lv_obj_t *cap_[kModes] = {}, *cap_lbl_[kModes] = {}, *cap_num_[kModes] = {}, *led_ = nullptr, *hints_ = nullptr;
    // The LCD.
    lv_obj_t *lcd_ = nullptr, *img_ = nullptr, *osd_ = nullptr, *grid_ = nullptr, *af_ = nullptr, *af_corner_[4] = {};
    lv_obj_t *osd_mode_ = nullptr, *osd_shots_ = nullptr, *osd_icons_ = nullptr, *osd_batt_ = nullptr,
             *osd_stamp_ = nullptr, *osd_zoom_ = nullptr, *msg_ = nullptr, *count_ = nullptr, *blackout_ = nullptr;
    lv_obj_t *qr_box_ = nullptr, *qr_title_ = nullptr, *qr_body_ = nullptr;
    lv_obj_t *menu_ = nullptr, *help_ = nullptr, *play_osd_ = nullptr, *movie_hint_ = nullptr;
    std::vector<uint16_t> pix_, review_;
    lv_image_dsc_t pix_dsc_{};

    int sets_[kSets] = {};
    int mode_ = kAuto, last_shoot_mode_ = kAuto;
    bool osd_off_ = false;
    std::unique_ptr<Developer> dev_;
    double zoom_ = 1, scene_ev_ = 0;
    uint32_t zoom_shown_until_ = 0, slow_at_ = 0;

    bool camera_on_ = false, slept_ = false;
    // The Cardputer Zero's camera sits upside down. A newer ZeroOS turns its
    // stream and says so in ZEROOS_CAMERA_ROTATION (the angle, for our own
    // rpicam-still photos too); with an older one DigiCam turns the stream
    // itself. The simulator's pretend camera is the right way up.
    const char* const os_rotation_ = std::getenv("ZEROOS_CAMERA_ROTATION");
    const bool turned_ = !kit::simulated() && !os_rotation_;
    const std::string still_rotation_ = os_rotation_ ? os_rotation_ : "180";
    CamState cam_state_ = CamState::Off;
    uint32_t seq_ = 0;
    int frames_ = 0, last_w_ = 0, last_h_ = 0;

    Phase phase_ = Phase::Live;
    uint32_t timer_end_ = 0, timer_beat_ = 0, timer_led_at_ = 0, focus_t0_ = 0, capture_t0_ = 0, review_until_ = 0,
             blackout_until_ = 0;
    bool timer_led_on_ = false, fire_flash_ = false;
    uint32_t pending_beep_at_ = 0;
    int pending_beep_hz_ = 0, pending_beep_ms_ = 0;
    kit::Job job_;
    std::thread worker_;
    std::atomic<bool> done_{false}, saved_ok_{false};
    YuvCopy live_;
    std::string shot_path_, still_path_;
    int next_folder_ = 100, next_number_ = 0;

    AviWriter avi_;
    std::unique_ptr<Developer> movie_dev_;
    std::vector<uint8_t> movie_rgb_;
    std::string movie_path_, rec_wav_;
    int movie_w_ = 320, movie_h_ = 240, rec_shown_s_ = -1;
    uint32_t rec_t0_ = 0, rec_blink_ = 0;
    bool rec_sound_ = false;
    long rec_wav_off_ = 0;

    int menu_tab_ = 0, menu_row_ = 0, menu_top_ = 0;

    std::vector<std::string> shots_;
    int shot_ = -1, mag_ = 1;
    double pan_x_ = 0.5, pan_y_ = 0.5;
    bool index_view_ = false;
    std::map<std::string, std::vector<uint16_t>> thumbs_;
    MoviePlay mplay_;

    std::string qr_text_;
    Kind qr_kind_ = Kind::Text;
};
}  // namespace

std::unique_ptr<App> make_camera_app() { return std::make_unique<DigiCamApp>(); }

}  // namespace zs
