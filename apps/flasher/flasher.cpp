// ESP Flasher: put firmware on an ESP32 board plugged into the USB port, with
// esptool. The firmware is a .bin file you have, one from LauncherHub (the
// catalog M5Launcher uses, about 400 firmwares for the Cardputer alone), or
// M5Launcher itself from its GitHub releases. Also: what the board is, a
// back-up of its whole flash, and erasing it. README.md has the keys.
//
//   Home      a List screen (docs/UX.md in the OS): the board, what to flash, tools, speed
//   Devices   which kind of board, for the catalog or M5Launcher
//   Catalog   LauncherHub's firmware for that board, most downloaded first; type to filter
//   Versions  one firmware's versions; Enter downloads to ~/Firmware
//   Files     the .bin files in ~/Firmware and ~/Downloads
//   Confirm   what a file is, where it goes, and Flash
//   Run       esptool or curl at work: a progress bar and what it says
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "apps/common.h"
#include "apps/flasher/esp.h"
#include "apps/kit/run.h"
#include "apps/kit/ui.h"
#include "ui/list_view.h"
#include "apps/kit/look.h"

namespace zs {
namespace {
using namespace theme;
using namespace flasher;

const int kBauds[] = {115200, 230400, 460800, 921600};

struct Port {
    std::string dev;    // /dev/ttyACM0
    std::string about;  // "USB JTAG/serial debug unit"
};

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

// The USB product name of a tty, from sysfs (walks up to the USB device).
std::string product_of(const std::string& tty) {
    std::string base = "/sys/class/tty/" + tty + "/device";
    for (int up = 0; up < 4; ++up) {
        std::string p = trim(kit::read_file(base + "/product", 256));
        if (!p.empty()) return p;
        base += "/..";
    }
    return "";
}

// Boards on the USB port. The Grove UART is left out: esptool can't reset a
// board into download mode through it.
std::vector<Port> find_ports() {
    if (kit::simulated()) return {{"/dev/ttyACM0", "USB JTAG/serial debug unit"}};
    std::vector<Port> v;
    for (auto& n : kit::list_files("/dev")) {
        if (n.rfind("ttyUSB", 0) != 0 && n.rfind("ttyACM", 0) != 0) continue;
        std::string p = product_of(n);
        v.push_back({"/dev/" + n, p.empty() ? "USB serial" : p});
    }
    return v;
}

// One line in a list row: long names are cut with "..." rather than wrapped.
std::string fit(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    size_t cut = n - 3;
    while (cut > 0 && (uint8_t(s[cut]) & 0xC0) == 0x80) --cut;   // not inside a UTF-8 character
    return s.substr(0, cut) + "...";
}

std::string base_name(const std::string& p) {
    size_t s = p.rfind('/');
    return s == std::string::npos ? p : p.substr(s + 1);
}

long file_size(const std::string& p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0 ? long(st.st_size) : -1;
}

std::string read_head(const std::string& path, size_t n) {
    std::ifstream f(path, std::ios::binary);
    std::string s(n, '\0');
    f.read(&s[0], std::streamsize(n));
    s.resize(size_t(f.gcount()));
    return s;
}

std::string firmware_dir() { return home_dir() + "/Firmware"; }
std::string cache_dir() { return home_dir() + "/.cache/zeroos/flasher"; }
std::string config_path() { return home_dir() + "/.config/zeroos/flasher"; }

// ---- What the simulator shows (no board, no network)

const char* kSimListing =
    R"({"category":"cardputer","page":1,"page_size":100,"total":402,"items":[)"
    R"({"fid":"s1","name":"M5Launcher Cardputer & ADV","author":"bmorcelli"},)"
    R"({"fid":"s2","name":"Bruce for Cardputer & ADV","author":"owner"},)"
    R"({"fid":"s3","name":"NEMO For Cardputer & ADV","author":"4x0nn"},)"
    R"({"fid":"s4","name":"UIFlow2.0","author":"m5stack"},)"
    R"({"fid":"s5","name":"Ultimate Remote - Cardputer & ADV","author":"geo_tp"},)"
    R"({"fid":"s6","name":"Doom for Cardputer","author":"romalik"},)"
    R"({"fid":"s7","name":"MicroHydra for Cardputer","author":"echolalia"}]})";

const char* kSimVersions =
    R"({"fid":"s1","name":"M5Launcher Cardputer & ADV","versions":[)"
    R"({"version":"3.0.0","file":"https://example.invalid/launcher-3.0.0.bin","published_at":"2026-11-09","Fs":1431680},)"
    R"({"version":"2.8.0","file":"https://example.invalid/launcher-2.8.0.bin","published_at":"2026-07-31","Fs":1401280}]})";

std::vector<std::string> sim_connect() {
    return {"esptool.py v4.7.0", "Serial port /dev/ttyACM0", "Connecting...",
            "Chip is ESP32-S3 (QFN56) (revision v0.2)", "Features: WiFi, BLE", "Crystal is 40MHz",
            "MAC: 34:85:18:5a:0c:20", "Uploading stub...", "Running stub...", "Stub running..."};
}

std::vector<std::string> sim_info() {
    auto v = sim_connect();
    for (const char* l : {"Manufacturer: 20", "Device: 4017", "Detected flash size: 8MB", "Hard resetting via RTS pin..."})
        v.push_back(l);
    return v;
}

std::vector<std::string> sim_progress(const std::string& verb, const std::vector<std::string>& tail) {
    auto v = sim_connect();
    v.push_back("Changing baud rate to 460800");
    v.push_back("Changed.");
    for (int p = 0; p <= 100; p += 10) v.push_back(fmt("%s at 0x%08x... (%d %%)", verb.c_str(), p * 0x3000, p));
    for (auto& l : tail) v.push_back(l);
    return v;
}

// A small full image (an ESP32-S3 bootloader header and a partition table),
// so a "download" in the simulator gives something to look at.
std::string sim_image() {
    std::string s(0x9000, char(0xFF));
    const unsigned char hdr[16] = {0xE9, 4, 2, 0x3F, 0, 0, 0, 0, 0xEE, 0, 0, 0, 9, 0, 0, 0};
    for (int i = 0; i < 16; ++i) s[i] = char(hdr[i]);
    s[0x8000] = char(0xAA);
    s[0x8001] = char(0x50);
    return s;
}

class FlasherApp : public App {
public:
    void build(lv_obj_t* root) override {
        root_ = root;
        load_config();
        ports_ = find_ports();
        show_home();
    }

    void tick() override {
        if (pending_search_) {
            pending_search_ = false;
            query_ = typed_;
            fetch_listing(1, false);
            return;
        }
        if (!job_.started()) return;
        std::vector<std::string> lines;
        if (job_.drain(lines)) {
            if (page_ == Page::Run) out_.batch(true);
            for (auto& l : lines) line_in(l);
            if (page_ == Page::Run) out_.batch(false);
        }
        if (!job_.running() && !finished_) {
            finished_ = true;
            done();
        }
    }

    bool on_key(uint32_t key) override {
        switch (page_) {
            case Page::Home:
            case Page::Devices:
            case Page::Catalog:
            case Page::Versions:
            case Page::Files:
            case Page::Confirm:
                return list_.key(key);
            default:
                return false;
        }
    }

    bool on_back() override {
        switch (page_) {
            case Page::Home: return false;
            case Page::Devices:
            case Page::Files: show_home(); return true;
            case Page::Catalog: stop_job(); show_devices(); return true;
            case Page::Versions: stop_job(); show_catalog(); return true;
            case Page::Search: show_catalog(); return true;
            case Page::Confirm: back_from_confirm(); return true;
            case Page::Run: leave_run(); return true;
        }
        return false;
    }

private:
    enum class Page { Home, Devices, Catalog, Versions, Search, Files, Confirm, Run };
    // What job_ is doing.
    enum class Kind { None, Info, Flash, Backup, Erase, Download, Listing, Versions };
    // Where Esc on the Confirm page goes.
    enum class From { Home, Files, Versions };

    void clear() {
        if (group) lv_group_remove_all_objs(group);
        list_.reset();
        lv_obj_clean(root_);
        title_ = bar_ = nullptr;
    }

    void stop_job() {
        job_.reset();
        kind_ = Kind::None;
        finished_ = true;
    }

    // ---- Settings: the board kind and speed, kept in ~/.config/zeroos/flasher
    void load_config() {
        std::istringstream in(kit::read_file(config_path(), 4096));
        for (std::string l; std::getline(in, l);) {
            if (l.rfind("device=", 0) == 0) device_ = device_index(l.substr(7));
            if (l.rfind("baud=", 0) == 0) {
                int b = std::atoi(l.c_str() + 5);
                for (int i = 0; i < int(std::size(kBauds)); ++i)
                    if (kBauds[i] == b) baud_i_ = i;
            }
        }
    }
    void save_config() {
        kit::make_dirs(home_dir() + "/.config/zeroos");
        kit::write_file(config_path(), std::string("device=") + devices()[size_t(device_)].hub +
                                           fmt("\nbaud=%d\n", kBauds[baud_i_]));
    }

    bool have_port() const { return port_i_ >= 0 && port_i_ < int(ports_.size()); }
    std::string port() const { return have_port() ? ports_[size_t(port_i_)].dev : ""; }
    // The package's esptool (upstream, with the stubs for every chip:
    // prepare.sh), else one on PATH (pip's, or Debian's).
    static constexpr const char* kBundled = "/usr/lib/zeroos/flasher";
    static bool bundled() { return kit::is_dir(std::string(kBundled) + "/esptool"); }
    std::vector<std::string> esptool() const {
        if (!kit::simulated() && bundled()) return {"python3", "-m", "esptool"};
        if (kit::have("esptool")) return {"esptool"};
        if (kit::have("esptool.py")) return {"esptool.py"};
        return {"esptool"};   // Job reports it missing
    }
    std::string board_text() const {
        if (board_.chip.empty()) return "";
        return board_.chip + (board_.flash_mb ? fmt(", %d MB", board_.flash_mb) : "");
    }

    // ---- Home
    void show_home() {
        page_ = Page::Home;
        clear();
        if (port_i_ >= int(ports_.size())) port_i_ = 0;
        if (ports_.empty()) port_i_ = -1;
        else if (port_i_ < 0) port_i_ = 0;
        shell_set_actions({{"Open", 0, "Enter", nullptr},
                           {"Look for boards", 'r', nullptr, [this] { rescan(); }},
                           {"Board info", 'i', nullptr, [this] { run_info(); }},
                           {"Back up the flash", 'b', nullptr, [this] { run_backup(); }},
                           {"Erase the flash", 'e', nullptr, [this] { ask_erase(); }}});
        kit::title_row(root_, "ESP Flasher", have_port() ? board_text() : "no board");
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        if (ports_.empty()) {
            list_.add(LV_SYMBOL_USB, "No board found. Plug one in, then look again", "", [this] { rescan(); });
        } else if (ports_.size() == 1) {
            list_.add(LV_SYMBOL_USB, ports_[0].about, ports_[0].dev.substr(5), [this] { run_info(); });
        } else {
            std::vector<std::string> names;
            for (auto& p : ports_) names.push_back(p.dev.substr(5));
            list_.add_choice(LV_SYMBOL_USB, "Board", names, port_i_, [this](int i) {
                port_i_ = i;
                board_ = {};
            });
        }
        list_.add(LV_SYMBOL_DOWNLOAD, "Get firmware (LauncherHub)", devices()[size_t(device_)].name,
                  [this] { launcher_ = false; show_devices(); });
        list_.add(LV_SYMBOL_HOME, "Get M5Launcher (GitHub)", "", [this] { launcher_ = true; show_devices(); });
        list_.add(LV_SYMBOL_DIRECTORY, "Flash a file", "~/Firmware", [this] { show_files(); });
        list_.add(LV_SYMBOL_EYE_OPEN, "Board info", board_text(), [this] { run_info(); });
        list_.add(LV_SYMBOL_SAVE, "Back up the board's flash", "", [this] { run_backup(); });
        list_.add(LV_SYMBOL_TRASH, "Erase the board's flash", "", [this] { ask_erase(); });
        std::vector<std::string> bauds;
        for (int b : kBauds) bauds.push_back(std::to_string(b));
        list_.add_choice(LV_SYMBOL_SETTINGS, "Speed (baud)", bauds, baud_i_, [this](int i) {
            baud_i_ = i;
            save_config();
        });
        list_.finish();
    }

    void rescan() {
        ports_ = find_ports();
        board_ = {};
        show_home();
        shell_toast(ports_.empty() ? "No board found" : fmt("%d found", int(ports_.size())));
    }

    bool need_port() {
        if (have_port()) return true;
        shell_toast("Plug in a board first, then look again (R)");
        return false;
    }

    // ---- Devices: which board the firmware is for
    void show_devices() {
        page_ = Page::Devices;
        clear();
        shell_set_actions({{"Pick", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, launcher_ ? "M5Launcher for..." : "Firmware for...", "");
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        auto& d = devices();
        int focus = 0;
        for (size_t i = 0; i < d.size(); ++i) {
            if (launcher_ && !*d[i].launcher) continue;
            int row = list_.add(ZS_ICON_CHIP, d[i].name, "", [this, i] { picked_device(int(i)); });
            if (int(i) == device_) focus = row;
        }
        list_.finish();
        list_.focus(focus);
    }

    void picked_device(int i) {
        device_ = i;
        save_config();
        if (launcher_) {
            const Device& d = devices()[size_t(i)];
            std::string name = std::string("Launcher-") + d.launcher;
            download(launcher_url(d.launcher), firmware_dir() + "/" + name + ".bin", "M5Launcher", From::Home);
            return;
        }
        query_.clear();
        fetch_listing(1, false);
    }

    // ---- Catalog: LauncherHub's firmware for the board
    void fetch_listing(int page, bool append) {
        if (!append) listing_ = {};
        loading_ = true;
        show_catalog();
        kit::make_dirs(cache_dir());
        start(Kind::Listing,
              {"curl", "-fsSL", "-m", "30", "-o", cache_dir() + "/list.json",
               listing_url(devices()[size_t(device_)].hub, page, query_)},
              {});
        append_ = append;
    }

    void show_catalog() {
        page_ = Page::Catalog;
        clear();
        shell_set_actions({{"Versions", 0, "Enter", nullptr},
                           {"Search", 's', nullptr, [this] { ask_search(); }},
                           {"Back", 0, "Esc", nullptr}});
        std::string note = loading_ ? "loading..." : fmt("%d", listing_.total);
        if (!query_.empty()) note = "\"" + query_ + "\"  " + note;
        kit::title_row(root_, devices()[size_t(device_)].name, note);
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.set_empty_text(loading_ ? "Getting the list from LauncherHub..."
                                      : (fetch_error_.empty() ? "No firmware found" : fetch_error_));
        int first_new = -1;
        for (size_t i = 0; i < listing_.items.size(); ++i) {
            const Entry& e = listing_.items[i];
            int row = list_.add(LV_SYMBOL_DOWNLOAD, fit(e.name, 26), fit(e.author, 10), [this, i] { fetch_versions(i); });
            if (int(i) == new_from_) first_new = row;
        }
        int shown = int(listing_.items.size());
        if (!loading_ && shown < listing_.total)
            list_.add(LV_SYMBOL_PLUS, fmt("More (%d of %d)", shown, listing_.total), "",
                      [this] { fetch_listing(listing_.page + 1, true); });
        list_.finish();
        if (first_new >= 0) list_.focus(first_new);
        new_from_ = -1;
    }

    void ask_search() {
        page_ = Page::Search;
        stop_job();
        clear();
        kit::input_screen(root_, group, "Search LauncherHub", "a name, e.g. bruce", query_,
                          [this](const std::string& v) { typed_ = v; pending_search_ = true; },
                          "Searches every firmware for this board. Empty shows them all.", "Search");
    }

    // ---- Versions of one firmware
    void fetch_versions(size_t i) {
        entry_ = listing_.items[i];
        versions_.clear();
        loading_ = true;
        show_versions();
        kit::make_dirs(cache_dir());
        start(Kind::Versions, {"curl", "-fsSL", "-m", "30", "-o", cache_dir() + "/versions.json", versions_url(entry_.fid)},
              {});
    }

    void show_versions() {
        page_ = Page::Versions;
        clear();
        shell_set_actions({{"Download", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, fit(entry_.name, 30), loading_ ? "loading..." : entry_.author);
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.set_empty_text(loading_ ? "Getting its versions..."
                                      : (fetch_error_.empty() ? "No version to download" : fetch_error_));
        for (size_t i = 0; i < versions_.size(); ++i) {
            const Version& v = versions_[i];
            std::string path = firmware_dir() + "/" + file_name(entry_.name, v.version);
            bool have = kit::exists(path);
            std::string value = v.date + (v.size > 0 ? "  " + human_size(v.size) : "");
            int row = list_.add(have ? LV_SYMBOL_OK : LV_SYMBOL_DOWNLOAD, v.version, value, [this, i, path] {
                download(versions_[i].file, path, entry_.name + " " + versions_[i].version, From::Versions);
            });
            if (have) list_.set_value_color(row, kGood);
        }
        list_.finish();
    }

    // ---- Downloading a firmware to ~/Firmware
    void download(const std::string& url, const std::string& path, const std::string& what, From from) {
        if (kit::exists(path) && file_size(path) > 0) {
            shell_toast("Already downloaded");
            show_confirm(path, from);
            return;
        }
        kit::make_dirs(firmware_dir());
        dl_path_ = path;
        dl_from_ = from;
        show_run("Downloading", what);
        std::vector<std::string> sim;
        for (int p = 0; p <= 100; p += 20) sim.push_back(fmt("######## %d.0%%", p));
        // To a .part file first: a download cut short never looks like firmware.
        start(Kind::Download, {"curl", "-fL", "--retry", "2", "-m", "600", "--progress-bar", "-o", path + ".part", url},
              sim, true);
        out_.append("From " + url);
    }

    // ---- Files: the .bin files you have
    void show_files() {
        page_ = Page::Files;
        clear();
        files_.clear();
        for (const std::string& dir : {firmware_dir(), home_dir() + "/Downloads"}) {
            for (auto& n : kit::list_files(dir)) {
                if (n.size() < 5) continue;
                std::string ext = n.substr(n.size() - 4);
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext != ".bin") continue;
                files_.push_back(dir + "/" + n);
            }
        }
        // Newest first.
        std::sort(files_.begin(), files_.end(), [](const std::string& a, const std::string& b) {
            struct stat sa{}, sb{};
            stat(a.c_str(), &sa);
            stat(b.c_str(), &sb);
            return sa.st_mtime > sb.st_mtime;
        });
        shell_set_actions({{"Flash", 0, "Enter", nullptr},
                           {"Back", 0, "Esc", nullptr},
                           {"Delete", 'd', nullptr, [this] { delete_file(); }, !files_.empty(), true,
                            "Delete this file?"}});
        kit::title_row(root_, "Flash a file", fmt("%d", int(files_.size())));
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.set_empty_text("No .bin files in ~/Firmware or ~/Downloads");
        for (size_t i = 0; i < files_.size(); ++i)
            list_.add(LV_SYMBOL_FILE, fit(base_name(files_[i]), 26), human_size(file_size(files_[i])),
                      [this, i] { show_confirm(files_[i], From::Files); });
        list_.finish();
    }

    void delete_file() {
        int i = list_.focused();
        if (i < 0 || i >= int(files_.size())) return;
        std::string name = base_name(files_[size_t(i)]);
        if (std::remove(files_[size_t(i)].c_str()) == 0) shell_toast("Deleted " + name);
        else shell_toast("Could not delete " + name);
        show_files();
    }

    // ---- Confirm: what the file is, where it goes
    void show_confirm(const std::string& path, From from) {
        page_ = Page::Confirm;
        confirm_from_ = from;
        file_ = path;
        image_ = inspect(read_head(path, 0x9000));
        offset_i_ = image_.offset == 0x10000 ? 2 : 0;
        erase_first_ = 0;
        clear();
        shell_set_actions({{"Flash", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        long size = file_size(path);
        kit::title_row(root_, fit(base_name(path), 30), size >= 0 ? human_size(size) : "");
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.add(LV_SYMBOL_CHARGE, "Flash it", have_port() ? port().substr(5) : "no board", [this] { ask_flash(); });
        list_.add_choice(LV_SYMBOL_RIGHT, "Write at", {"0x0", "0x1000", "0x10000"}, offset_i_,
                         [this](int i) { offset_i_ = i; });
        list_.add_choice(LV_SYMBOL_TRASH, "Erase the board first", {"Off", "On"}, erase_first_,
                         [this](int i) { erase_first_ = i; });
        int made = list_.add(ZS_ICON_CHIP, "Made for", describe(image_), nullptr);
        if (image_.kind == Image::Unknown) list_.set_value_color(made, kWarn);
        if (!board_.chip.empty()) {
            int b = list_.add(LV_SYMBOL_USB, "Board", board_text(), nullptr);
            if (!chip_matches(image_, board_.chip) || (image_.flash_mb && board_.flash_mb &&
                                                       image_.flash_mb > board_.flash_mb))
                list_.set_value_color(b, kBad);
        } else {
            list_.add(LV_SYMBOL_USB, "Board", "not checked (Board info)", [this] { run_info(); });
        }
        list_.finish();
    }

    void back_from_confirm() {
        switch (confirm_from_) {
            case From::Files: show_files(); return;
            case From::Versions: show_versions(); return;
            default: show_home(); return;
        }
    }

    void ask_flash() {
        if (!need_port()) return;
        std::string detail = "Everything on the board is replaced. Keep it plugged in until it's done.";
        if (!chip_matches(image_, board_.chip))
            detail = "This file is for " + chip_name(image_.chip) + ", but the board is " + board_.chip +
                     ". It won't start. " + detail;
        else if (image_.kind == Image::Unknown)
            detail = "This doesn't look like ESP32 firmware. " + detail;
        shell_confirm("Flash " + base_name(file_) + "?", detail, "Flash", [this] { run_flash(); });
    }

    // ---- esptool
    std::vector<std::string> esptool_args(std::vector<std::string> rest) {
        std::vector<std::string> v = esptool();
        v.push_back("--port");
        v.push_back(port());
        v.push_back("--baud");
        v.push_back(std::to_string(kBauds[baud_i_]));
        for (auto& r : rest) v.push_back(std::move(r));
        return v;
    }

    void run_info() {
        if (!need_port()) return;
        board_ = {};
        show_run("Board info", port());
        start(Kind::Info, esptool_args({"flash_id"}), sim_info());
    }

    void run_flash() {
        uint32_t off = offset_i_ == 1 ? 0x1000 : offset_i_ == 2 ? 0x10000 : 0;
        std::vector<std::string> rest = {"write_flash"};
        if (erase_first_) rest.push_back("--erase-all");
        rest.push_back(hex(off));
        rest.push_back(file_);
        show_run("Flashing", base_name(file_));
        start(Kind::Flash, esptool_args(rest),
              sim_progress("Writing", {"Wrote 1431680 bytes (912345 compressed) at 0x00000000 in 21.4 seconds",
                                       "Hash of data verified.", "Leaving...", "Hard resetting via RTS pin..."}));
    }

    void run_backup() {
        if (!need_port()) return;
        kit::make_dirs(firmware_dir());
        char stamp[32];
        std::time_t t = std::time(nullptr);
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&t));
        std::string chip = board_.chip.empty() ? "esp32" : board_.chip;
        backup_path_ = firmware_dir() + "/backup-" + chip + "-" + stamp + ".bin";
        show_run("Backing up", "to ~/Firmware");
        start(Kind::Backup, esptool_args({"read_flash", "0", "ALL", backup_path_}),
              sim_progress("Reading", {"Read 8388608 bytes at 0x00000000 in 190.2 seconds", "Hard resetting via RTS pin..."}));
    }

    void ask_erase() {
        if (!need_port()) return;
        shell_confirm("Erase the board's flash?", "Its firmware and everything it saved go. It won't start until you flash it.",
                      "Erase", [this] {
                          show_run("Erasing", port());
                          start(Kind::Erase, esptool_args({"erase_flash"}),
                                sim_progress("Erasing", {"Chip erase completed successfully in 9.8s",
                                                          "Hard resetting via RTS pin..."}));
                      });
    }

    // ---- Run: a job's progress and output
    void show_run(const std::string& title, const std::string& what) {
        page_ = Page::Run;
        clear();
        run_title_ = title;
        shell_set_actions({{"Stop", 0, "Esc", nullptr}});
        title_ = kit::title_row(root_, title, "");
        bar_ = thin_bar(root_, kScreenW - 8, 4, kInfo);
        lv_obj_set_pos(bar_, 4, 20);
        lv_bar_set_value(bar_, 0, LV_ANIM_OFF);
        out_.build(root_, 28, 2);
        out_.set_placeholder(what);
        log_.clear();
    }

    void start(Kind kind, std::vector<std::string> argv, std::vector<std::string> sim, bool split_cr = false) {
        job_.reset();
        kind_ = kind;
        finished_ = false;
        fetch_error_.clear();
        kit::RunOpts o;
        o.sim = std::move(sim);
        o.split_cr = split_cr;
        // Plain lines: esptool and curl draw their progress for a terminal
        // otherwise; and Python writes each line as it goes, not at the end.
        o.env = {"TERM=dumb", "PYTHONUNBUFFERED=1"};
        if (bundled()) o.env.push_back(std::string("PYTHONPATH=") + kBundled);
        job_.start(std::move(argv), std::move(o));
    }

    void line_in(const std::string& l) {
        if (kind_ == Kind::Listing || kind_ == Kind::Versions) {
            if (!l.empty()) fetch_error_ = l;   // curl -sS: only errors
            return;
        }
        read_board_line(l, board_);
        log_.push_back(l);
        if (log_.size() > 400) log_.erase(log_.begin(), log_.begin() + 200);
        int p = percent(l);
        if (p >= 0) {
            if (bar_) lv_bar_set_value(bar_, p, LV_ANIM_OFF);
            if (title_) lv_label_set_text(title_, (run_title_ + fmt("  %d%%", p)).c_str());
            return;   // the bar shows it
        }
        if (page_ == Page::Run && !l.empty()) out_.append(l);
    }

    void done() {
        Kind k = kind_;
        kind_ = Kind::None;
        if (k != Kind::Listing && k != Kind::Versions) last_kind_ = k;
        bool ok = job_.status() == kit::Done::Ok;
        bool missing = job_.status() == kit::Done::Missing;
        bool cancelled = job_.status() == kit::Done::Cancelled;
        if (k == Kind::Listing || k == Kind::Versions) {
            loading_ = false;
            if (missing) fetch_error_ = "curl is not installed (sudo apt install curl)";
            else if (!ok && fetch_error_.empty()) fetch_error_ = "Couldn't reach LauncherHub. Are you online?";
            else if (!ok) fetch_error_ = "Couldn't reach LauncherHub: " + fetch_error_;
            if (k == Kind::Listing) listing_done(ok);
            else versions_done(ok);
            return;
        }
        if (page_ != Page::Run) return;
        shell_set_actions({{"Back", 0, "Esc", nullptr}});
        if (cancelled) {
            finish_run("Stopped", kBad, "Stopped.");
            if (k == Kind::Download) std::remove((dl_path_ + ".part").c_str());
            return;
        }
        if (missing) {
            finish_run("Not installed", kBad,
                       k == Kind::Download ? "curl is not installed: sudo apt install curl"
                                           : "esptool is missing: reinstall ESP Flasher from Apps");
            return;
        }
        if (!ok) {
            std::string hint = failure_hint(log_);
            if (k == Kind::Download) {
                std::remove((dl_path_ + ".part").c_str());
                hint = "The download failed. Are you online?";
            }
            finish_run("Failed", kBad, hint.empty() ? "It didn't work: what esptool said is above." : hint);
            return;
        }
        switch (k) {
            case Kind::Info:
                finish_run("Board info", kGood, board_.chip.empty() ? "Done." : "Board: " + board_text() + ".");
                break;
            case Kind::Flash:
                finish_run("Flashed", kGood, "Done. The board restarts with its new firmware.");
                shell_toast("Flashed");
                break;
            case Kind::Erase:
                finish_run("Erased", kGood, "Done. The board's flash is empty.");
                break;
            case Kind::Backup:
                if (kit::simulated()) kit::write_file(backup_path_, sim_image());
                finish_run("Backed up", kGood, "Saved to ~/Firmware/" + base_name(backup_path_) + ". Flash it at 0x0 to put it back.");
                break;
            case Kind::Download: {
                std::string part = dl_path_ + ".part";
                if (kit::simulated()) kit::write_file(part, sim_image());
                if (std::rename(part.c_str(), dl_path_.c_str()) != 0) {
                    finish_run("Failed", kBad, "Could not save " + dl_path_);
                    return;
                }
                show_confirm(dl_path_, dl_from_);
                break;
            }
            default: break;
        }
    }

    void finish_run(const std::string& title, uint32_t color, const std::string& message) {
        if (title_) lv_label_set_text(title_, title.c_str());
        if (bar_) {
            lv_bar_set_value(bar_, 100, LV_ANIM_OFF);
            lv_obj_set_style_bg_color(bar_, lv_color_hex(color), LV_PART_INDICATOR);
        }
        out_.append(message);
    }

    void leave_run() {
        if (job_.running()) {
            if (kind_ == Kind::Download || kind_ == Kind::Info) {
                job_.cancel();
                return;   // done() says "Stopped"; Esc again goes back
            }
            shell_confirm("Stop " + run_title_ + "?",
                          kind_ == Kind::Flash || kind_ == Kind::Erase
                              ? "The board won't start until it's flashed again."
                              : "The back-up so far is thrown away.",
                          "Stop", [this] {
                              if (job_.running()) job_.cancel();
                              if (kind_ == Kind::Backup) std::remove(backup_path_.c_str());
                          });
            return;
        }
        job_.reset();
        if (last_kind_ == Kind::Download && dl_from_ == From::Versions) show_versions();
        else show_home();
    }

    void listing_done(bool ok) {
        Listing l;
        std::string text = kit::simulated() ? std::string(kSimListing) : kit::read_file(cache_dir() + "/list.json");
        if (ok && !parse_listing(text, l)) fetch_error_ = "LauncherHub sent something unexpected";
        if (ok && fetch_error_.empty()) {
            if (append_) {
                new_from_ = int(listing_.items.size());
                for (auto& e : l.items) listing_.items.push_back(std::move(e));
                listing_.page = l.page;
                listing_.total = l.total;
            } else {
                listing_ = std::move(l);
            }
        }
        if (page_ == Page::Catalog) show_catalog();
    }

    void versions_done(bool ok) {
        std::string text = kit::simulated() ? std::string(kSimVersions) : kit::read_file(cache_dir() + "/versions.json");
        std::string name;
        if (ok && !parse_versions(text, name, versions_)) fetch_error_ = "LauncherHub sent something unexpected";
        if (page_ == Page::Versions) show_versions();
    }

    lv_obj_t* root_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* bar_ = nullptr;
    Page page_ = Page::Home;
    ListView list_;
    kit::OutputView out_;
    kit::Job job_;
    Kind kind_ = Kind::None;
    bool finished_ = true;
    std::vector<std::string> log_;
    std::string run_title_;

    std::vector<Port> ports_;
    int port_i_ = 0;
    Board board_;
    int device_ = 0;
    int baud_i_ = 2;          // 460800
    bool launcher_ = false;   // Devices picks for M5Launcher, not the catalog

    Listing listing_;
    std::string query_, typed_;
    bool pending_search_ = false;
    bool loading_ = false;
    bool append_ = false;
    int new_from_ = -1;
    std::string fetch_error_;
    Entry entry_;
    std::vector<Version> versions_;

    std::vector<std::string> files_;
    std::string file_;
    Image image_;
    int offset_i_ = 0;
    int erase_first_ = 0;
    From confirm_from_ = From::Home;

    std::string dl_path_;
    From dl_from_ = From::Home;
    Kind last_kind_ = Kind::None;   // what the Run page showed
    std::string backup_path_;
};
}  // namespace

std::unique_ptr<App> make_flasher_app() { return std::make_unique<FlasherApp>(); }

}  // namespace zs
