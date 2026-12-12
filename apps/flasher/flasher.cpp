// ESP Flasher: put firmware on an ESP32 board plugged into the USB port, with
// esptool. The firmware is a .bin file you have, one from LauncherHub (the
// catalog M5Launcher uses, about 400 firmwares for the Cardputer alone),
// M5Launcher itself from its GitHub releases, Meshtastic from its release
// server, or RNode firmware for Reticulum (then set up with rnodeconf, as its
// own installer does). Also: what the board is, a back-up of its whole flash,
// and erasing it. README.md has the keys.
//
//   Home         a List screen (docs/UX.md in the OS): the board, what to flash, tools, speed
//   Devices      which kind of board, for the catalog or M5Launcher
//   Catalog      LauncherHub's firmware for that board, most downloaded first; type to filter
//   Versions     one firmware's versions; Enter downloads to ~/Firmware
//   MeshBoards   the ESP32 boards Meshtastic builds for; type to filter
//   MeshVersions Meshtastic's releases; Enter downloads that board's files
//   RnBoards     the ESP32 boards RNode firmware is built for
//   RnBands      the board's radio band (rnodeconf writes it to the board)
//   Files        the .bin files in ~/Firmware and ~/Downloads
//   Confirm      what a file is, where it goes, and Flash
//   Bundle       the same for a firmware in several files (Meshtastic, RNode)
//   Run          esptool, curl or rnodeconf at work: a progress bar and what it says
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <functional>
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

const char* kSimMeshBoards =
    R"([{"platformioTarget":"heltec-v3","architecture":"esp32-s3","activelySupported":true,"displayName":"Heltec V3","tags":["Heltec"]},)"
    R"({"platformioTarget":"m5stack-cardputer-adv","architecture":"esp32-s3","activelySupported":true,"displayName":"Cardputer Mesh Kit","tags":["M5Stack"]},)"
    R"({"platformioTarget":"tbeam","architecture":"esp32","activelySupported":true,"displayName":"LILYGO T-Beam","tags":["LilyGo"]},)"
    R"({"platformioTarget":"t-deck","architecture":"esp32-s3","activelySupported":true,"displayName":"LILYGO T-Deck","tags":["LilyGo"]},)"
    R"({"platformioTarget":"tlora-t3s3-v1","architecture":"esp32-s3","activelySupported":true,"displayName":"LILYGO T-LoRa T3-S3","tags":["LilyGo"]},)"
    R"({"platformioTarget":"tlora-v2-1-1_6","architecture":"esp32","activelySupported":false,"displayName":"LILYGO T-LoRa V2.1-1.6","tags":["LilyGo"]}])";

const char* kSimMeshReleases =
    R"({"releases":{"stable":[{"id":"v2.7.26.54e0d8d"},{"id":"v2.7.15.567b8ea"}],)"
    R"("alpha":[{"id":"v2.8.3.65961e2"},{"id":"v2.8.2.d5f1619"}]}})";

// A manifest like release.meshtastic.org's, for any board in the simulator.
std::string sim_mesh_manifest(const std::string& target, const std::string& v) {
    return R"({"mcu":"esp32s3","files":[{"name":"firmware-)" + target + "-" + v +
           R"(.factory.bin","md5":""},{"name":"mt-esp32s3-ota.bin","md5":"","part_name":"app1"},)"
           R"({"name":"littlefs-)" + target + "-" + v + R"(.bin","md5":"","part_name":"spiffs"}],)"
           R"("part":[{"name":"app1","subtype":"ota_1","offset":"0x340000"},{"name":"spiffs","subtype":"spiffs","offset":"0x670000"}]})";
}

// RNode's release.json, as it lists one board's zip.
std::string sim_rnode_release(const std::string& zip) {
    return R"({")" + zip + R"(":{"hash":")" + std::string(64, '0') + R"(","version":"1.86"}})";
}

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

// A small ESP32-S3 app image with its SHA-256 appended, as an RNode's is.
std::string sim_app() {
    std::string s(0x400, char(0x11));
    const unsigned char hdr[24] = {0xE9, 4, 2, 0x2F, 0, 0, 0, 0, 0xEE, 0, 0, 0, 9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    for (int i = 0; i < 24; ++i) s[size_t(i)] = char(hdr[i]);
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
            case Page::MeshBoards:
            case Page::MeshVersions:
            case Page::RnBoards:
            case Page::RnBands:
            case Page::Files:
            case Page::Confirm:
            case Page::Bundle:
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
            case Page::MeshBoards:
            case Page::RnBoards: stop_job(); show_home(); return true;
            case Page::MeshVersions: stop_job(); show_mesh_boards(); return true;
            case Page::RnBands: show_rnode_boards(); return true;
            case Page::Confirm: back_from_confirm(); return true;
            case Page::Bundle: bundle_back_(); return true;
            case Page::Run: leave_run(); return true;
        }
        return false;
    }

private:
    enum class Page {
        Home, Devices, Catalog, Versions, Search, MeshBoards, MeshVersions, RnBoards, RnBands,
        Files, Confirm, Bundle, Run
    };
    // What job_ is doing. MeshBoards and MeshReleases fetch a list for a list
    // screen, as Listing and Versions do; Steps is one step of steps_.
    enum class Kind { None, Info, Flash, Backup, Erase, Download, Listing, Versions, MeshBoards, MeshReleases, Steps };
    static bool fetching(Kind k) {
        return k == Kind::Listing || k == Kind::Versions || k == Kind::MeshBoards || k == Kind::MeshReleases;
    }

    // One step of a job in several (downloading a firmware's files, then
    // checking them; flashing, then setting up an RNode). Each runs when the
    // one before ends well.
    struct Step {
        std::string label;                  // what the Run page says as it starts
        std::vector<std::string> argv;
        std::vector<std::string> sim;       // what the simulator shows
        bool split_cr = false;
        bool esptool = false;               // failure_hint() reads its output
        bool rnodeconf = false;             // rnode_hint() reads its output
        const char* risky = nullptr;        // stopping it half-way asks first, saying this
        std::string part, final;            // a download: part is renamed final when it ends well
        std::vector<std::pair<std::string, std::string>> sim_files;   // simulator: files it makes
        std::function<bool()> after;        // when it ends well; false: stop, fail_ says why
        std::function<void()> on_fail;      // tidies up when it fails
        std::string fails;                  // what to say when it fails ("" = what the tool said)
        // It ended well only if it said one of these (rnodeconf exits 0 even when it fails).
        std::vector<std::string> ok_when;
    };
    // A firmware in several files, ready to flash (the Bundle page).
    struct Bundle {
        std::string title;                  // "Meshtastic 2.7.26 for Heltec V3"
        std::string chip;                   // "ESP32-S3"
        std::vector<Part> parts;            // full paths
        std::vector<std::string> opts;      // write_flash options (RNode: --flash_mode dio ...)
        bool rnode = false;
        std::string product, model, hash, band;   // RNode: what rnodeconf writes
    };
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
        loading_ = false;
    }

    // ---- Settings: the board kind and speed, kept in ~/.config/zeroos/flasher
    void load_config() {
        std::istringstream in(kit::read_file(config_path(), 4096));
        for (std::string l; std::getline(in, l);) {
            if (l.rfind("device=", 0) == 0) device_ = device_index(l.substr(7));
            if (l.rfind("meshtastic=", 0) == 0) mesh_target_ = l.substr(11);
            if (l.rfind("rnode=", 0) == 0) rnode_name_ = l.substr(6);
            if (l.rfind("baud=", 0) == 0) {
                int b = std::atoi(l.c_str() + 5);
                for (int i = 0; i < int(std::size(kBauds)); ++i)
                    if (kBauds[i] == b) baud_i_ = i;
            }
        }
    }
    void save_config() {
        kit::make_dirs(home_dir() + "/.config/zeroos");
        kit::write_file(config_path(), std::string("device=") + devices()[size_t(device_)].name +
                                           fmt("\nbaud=%d\n", kBauds[baud_i_]) + "meshtastic=" + mesh_target_ +
                                           "\nrnode=" + rnode_name_ + "\n");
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
        list_.add(ZS_ICON_CHIP, "Get Meshtastic", mesh_board_name(), [this] { show_mesh_boards(); });
        list_.add(LV_SYMBOL_WIFI, "Get RNode for Reticulum", rnode_name_, [this] { show_rnode_boards(); });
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
            if (launcher_ ? !*d[i].launcher : !*d[i].hub) continue;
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
        fetch_source_ = "LauncherHub";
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
        fetch_source_ = "LauncherHub";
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

    // ---- Meshtastic: its ESP32 boards, then a release
    std::string mesh_board_name() const {
        for (auto& b : mesh_boards_)
            if (b.target == mesh_target_) return b.name;
        return mesh_target_;
    }

    // A list for a list screen, into the cache, as the catalog's are.
    void fetch(Kind kind, const std::string& url, const std::string& file, const char* source) {
        loading_ = true;
        fetch_source_ = source;
        kit::make_dirs(cache_dir());
        start(kind, {"curl", "-fsSL", "-m", "30", "-o", cache_dir() + "/" + file, url}, {});
    }
    std::string fetched(const std::string& file, const std::string& sim) const {
        return kit::simulated() ? sim : kit::read_file(cache_dir() + "/" + file);
    }

    void show_mesh_boards() {
        page_ = Page::MeshBoards;
        if (mesh_boards_.empty() && !loading_) {
            fetch_error_.clear();
            fetch(Kind::MeshBoards, mesh_boards_url(), "meshtastic-boards.json", "Meshtastic");
        }
        clear();
        shell_set_actions({{"Releases", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, "Meshtastic for...", loading_ ? "loading..." : fmt("%d", int(mesh_boards_.size())));
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.set_empty_text(loading_ ? "Getting Meshtastic's boards..."
                                      : (fetch_error_.empty() ? "No boards found" : fetch_error_));
        int focus = 0;
        for (size_t i = 0; i < mesh_boards_.size(); ++i) {
            const MeshBoard& b = mesh_boards_[i];
            int row = list_.add(ZS_ICON_CHIP, fit(b.name, 26), b.supported ? fit(b.vendor, 10) : "older",
                                [this, i] { picked_mesh_board(i); });
            if (!b.supported) list_.set_value_color(row, kWarn);
            if (b.target == mesh_target_) focus = row;
        }
        list_.finish();
        list_.focus(focus);
    }

    void picked_mesh_board(size_t i) {
        mesh_target_ = mesh_boards_[i].target;
        save_config();
        page_ = Page::MeshVersions;
        if (mesh_releases_.empty()) {
            fetch_error_.clear();
            fetch(Kind::MeshReleases, mesh_releases_url(), "meshtastic-releases.json", "Meshtastic");
        }
        show_mesh_versions();
    }

    std::string mesh_dir(const std::string& version) const {
        return firmware_dir() + "/Meshtastic-" + mesh_target_ + "-" + version;
    }

    void show_mesh_versions() {
        page_ = Page::MeshVersions;
        clear();
        shell_set_actions({{"Download", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, fit(mesh_board_name(), 30), loading_ ? "loading..." : "Meshtastic");
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.set_empty_text(loading_ ? "Getting Meshtastic's releases..."
                                      : (fetch_error_.empty() ? "No release found" : fetch_error_));
        for (size_t i = 0; i < mesh_releases_.size(); ++i) {
            const MeshRelease& r = mesh_releases_[i];
            bool have = kit::exists(mesh_dir(r.version) + "/firmware-" + mesh_target_ + "-" + r.version + ".factory.bin");
            int row = list_.add(have ? LV_SYMBOL_OK : LV_SYMBOL_DOWNLOAD, r.version, r.alpha ? "alpha" : "stable",
                                [this, i] { get_mesh(mesh_releases_[i].version); });
            list_.set_value_color(row, r.alpha ? kWarn : kGood);
        }
        list_.finish();
    }

    // Its manifest, then the files it names, then their MD5s: what
    // Meshtastic's web flasher writes for a fresh install.
    void get_mesh(const std::string& version) {
        std::string dir = mesh_dir(version);
        std::string target = mesh_target_, name = mesh_board_name();
        std::string manifest = dir + "/" + mesh_manifest_name(target, version);
        kit::make_dirs(dir);
        bundle_ = {};
        bundle_.title = "Meshtastic " + version + " for " + name;
        auto after_manifest = [this, dir, version, manifest, target] {
            std::string text = kit::read_file(manifest);
            std::vector<Part> parts;
            std::vector<std::string> md5s;
            std::string mcu;
            if (!parse_mesh_manifest(text, parts, mcu, md5s)) {
                std::remove(manifest.c_str());
                fail_ = "Meshtastic sent something unexpected for this board.";
                return false;
            }
            bundle_.chip = mcu_chip(mcu);
            std::string sums;
            for (size_t i = 0; i < parts.size(); ++i) {
                std::string path = dir + "/" + parts[i].file;
                bundle_.parts.push_back({parts[i].offset, path});
                if (!md5s[i].empty()) sums += md5s[i] + "  " + path + "\n";
                if (kit::exists(path)) continue;
                Step d = download_step(mesh_file_url(version, parts[i].file), path);
                d.sim_files = {{path, i == 0 ? sim_image() : std::string(4096, char(0xFF))}};
                steps_.push_back(std::move(d));
            }
            if (!sums.empty() && !kit::simulated()) {
                kit::write_file(dir + "/md5sums", sums);
                Step c;
                c.label = "Checking the files";
                c.argv = {"md5sum", "-c", "--quiet", dir + "/md5sums"};
                c.fails = "A file didn't download whole. Try again.";
                // Download them all again next time.
                c.on_fail = [this] {
                    for (auto& p : bundle_.parts) std::remove(p.file.c_str());
                };
                steps_.push_back(std::move(c));
            }
            return true;
        };
        std::vector<Step> steps;
        if (kit::exists(manifest)) {
            steps_.clear();
            if (!after_manifest()) {
                shell_toast(fail_);
                return;
            }
            steps = std::move(steps_);
            steps_.clear();
        } else {
            Step m = download_step(mesh_file_url(version, mesh_manifest_name(target, version)), manifest, false);
            m.label = "Getting the list of files";
            m.fails = "Meshtastic " + version + " has no build for " + name + ", or Meshtastic can't be reached.";
            m.sim_files = {{manifest, sim_mesh_manifest(target, version)}};
            m.after = after_manifest;
            steps.push_back(std::move(m));
        }
        run_back_ = [this] { show_mesh_versions(); };
        bundle_back_ = [this] { show_mesh_versions(); };
        run_steps("Downloading", bundle_.title, std::move(steps), [this] { new_bundle(); });
    }

    // ---- RNode firmware for Reticulum: the board, then its band
    void show_rnode_boards() {
        page_ = Page::RnBoards;
        clear();
        shell_set_actions({{"Pick", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, "RNode for...", "Reticulum");
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        int focus = 0;
        auto& v = rnode_boards();
        for (size_t i = 0; i < v.size(); ++i) {
            int row = list_.add(ZS_ICON_CHIP, v[i].name, chip_name(v[i].chip), [this, i] { picked_rnode_board(i); });
            if (rnode_name_ == v[i].name) focus = row;
        }
        list_.finish();
        list_.focus(focus);
    }

    void picked_rnode_board(size_t i) {
        rnode_i_ = i;
        rnode_name_ = rnode_boards()[i].name;
        save_config();
        if (rnode_boards()[i].bands.size() == 1) {
            get_rnode(0);
            return;
        }
        show_rnode_bands();
    }

    void show_rnode_bands() {
        page_ = Page::RnBands;
        clear();
        const RNodeBoard& b = rnode_boards()[rnode_i_];
        shell_set_actions({{"Download", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, fit(b.name, 30), "which band?");
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        for (size_t i = 0; i < b.bands.size(); ++i)
            list_.add(LV_SYMBOL_WIFI, b.bands[i].label, "", [this, i] { get_rnode(i); });
        list_.finish();
    }

    // The newest release's release.json (a version and SHA-256 for each
    // board's zip), the zip, then it is checked and unpacked: as rnodeconf
    // --autoinstall gets it.
    void get_rnode(size_t band_i) {
        const RNodeBoard& b = rnode_boards()[rnode_i_];
        const RNodeBand& band = b.bands[band_i];
        std::string stem = rnode_stem(b, band);
        bundle_ = {};
        bundle_.title = std::string("RNode for ") + b.name;
        bundle_.chip = chip_name(b.chip);
        bundle_.rnode = true;
        bundle_.product = b.product;
        bundle_.model = band.model;
        bundle_.band = band.label;
        bundle_.opts = {"--flash_mode", "dio", "--flash_freq", "80m", "--flash_size", fmt("%dMB", b.flash_mb)};
        std::string release = cache_dir() + "/rnode-release.json";
        kit::make_dirs(cache_dir());
        Step r = download_step(rnode_release_url(), release, false);
        r.label = "Asking GitHub for RNode's newest release";
        r.fails = "Couldn't reach GitHub. Are you online?";
        r.sim_files = {{release, sim_rnode_release(rnode_zip(stem))}};
        size_t board_i = rnode_i_;
        r.after = [this, release, stem, board_i] {
            const RNodeBoard& b = rnode_boards()[board_i];
            std::string version, sha, zip = rnode_zip(stem);
            std::string text = kit::read_file(release);
            if (!parse_rnode_release(text, zip, version, sha)) {
                fail_ = "RNode's newest release has no firmware for this board.";
                return false;
            }
            std::string dir = firmware_dir() + "/RNode-" + stem + "-" + version;
            std::string zip_path = dir + "/" + zip;
            kit::make_dirs(dir);
            bundle_.title += " (" + version + ")";
            bundle_.parts = rnode_parts(b, stem, dir);
            if (kit::exists(bundle_.parts[2].file)) return true;   // unpacked already
            if (!kit::exists(zip_path)) {
                Step d = download_step(rnode_url(version, zip), zip_path);
                d.sim_files = {{zip_path, "PK"}};
                steps_.push_back(std::move(d));
            }
            Step u;
            u.label = "Checking and unpacking it";
            u.argv = {"sh", "-c", "echo \"$1  $2\" | sha256sum -c --quiet - && python3 -m zipfile -e \"$2\" \"$3\"",
                      "sh", sha, zip_path, dir};
            u.sim = {"Checked.", "Unpacked."};
            for (auto& p : bundle_.parts) u.sim_files.push_back({p.file, p.offset == 0x10000 ? sim_app() : std::string(64, char(0xFF))});
            u.fails = "The download doesn't match RNode's release (its SHA-256 is wrong). Try again.";
            u.on_fail = [zip_path] { std::remove(zip_path.c_str()); };
            steps_.push_back(std::move(u));
            return true;
        };
        run_back_ = [this] { show_rnode_bands(); };
        bundle_back_ = [this] {
            if (rnode_boards()[rnode_i_].bands.size() == 1) show_rnode_boards();
            else show_rnode_bands();
        };
        std::vector<Step> steps;
        steps.push_back(std::move(r));
        run_steps("Downloading", bundle_.title, std::move(steps), [this] {
            // What rnodeconf -H sets: the app's own SHA-256, from its last 32 bytes.
            bundle_.hash = appended_hash(kit::read_file(bundle_.parts[2].file, 8 << 20));
            new_bundle();
        });
    }

    // A download as one step: curl to <file>.part, renamed when it's whole.
    Step download_step(const std::string& url, const std::string& path, bool progress = true) {
        Step d;
        d.label = "Downloading " + base_name(path);
        d.argv = {"curl", "-fL", "--retry", "2", "-m", "600"};
        if (progress) d.argv.push_back("--progress-bar");
        else d.argv.push_back("-sS");
        for (const std::string& a : {std::string("-o"), path + ".part", url}) d.argv.push_back(a);
        for (int p = 0; p <= 100; p += 25) d.sim.push_back(fmt("######## %d.0%%", p));
        d.split_cr = progress;
        d.part = path + ".part";
        d.final = path;
        d.fails = "The download failed. Are you online?";
        return d;
    }

    // ---- Bundle: a firmware in several files, where each goes, and Flash
    long bundle_bytes() const {
        long n = 0;
        for (auto& p : bundle_.parts) n += std::max(0L, file_size(p.file));
        return n;
    }
    // The flash it needs: the end of its last file, in MB rounded up.
    int bundle_mb() const {
        long end = 0;
        for (auto& p : bundle_.parts) end = std::max(end, long(p.offset) + std::max(0L, file_size(p.file)));
        return int((end + (1 << 20) - 1) >> 20);
    }

    void new_bundle() {
        erase_first_ = 1;   // a fresh install, as Meshtastic's and RNode's installers do it
        show_bundle();
    }

    void show_bundle() {
        page_ = Page::Bundle;
        clear();
        shell_set_actions({{"Flash", 0, "Enter", nullptr}, {"Back", 0, "Esc", nullptr}});
        kit::title_row(root_, fit(bundle_.title, 30), human_size(bundle_bytes()));
        list_.build(root_, 2, 20, kScreenW - 4, kit::body_h(root_) - 20);
        list_.add(LV_SYMBOL_CHARGE, "Flash it", have_port() ? port().substr(5) : "no board", [this] { ask_flash_bundle(); });
        list_.add_choice(LV_SYMBOL_TRASH, "Erase the board first", {"Off", "On"}, erase_first_,
                         [this](int i) { erase_first_ = i; });
        list_.add(ZS_ICON_CHIP, "Made for", bundle_.chip + fmt(", needs %d MB flash", bundle_mb()), nullptr);
        if (bundle_.rnode) list_.add(LV_SYMBOL_WIFI, "Band", bundle_.band, nullptr);
        if (!board_.chip.empty()) {
            int b = list_.add(LV_SYMBOL_USB, "Board", board_text(), nullptr);
            if (!bundle_fits()) list_.set_value_color(b, kBad);
        } else {
            list_.add(LV_SYMBOL_USB, "Board", "not checked (Board info)", [this] { run_info(); });
        }
        for (auto& p : bundle_.parts) list_.add(LV_SYMBOL_FILE, fit(base_name(p.file), 22), hex(p.offset), nullptr);
        list_.finish();
    }

    bool bundle_chip_ok() const { return board_.chip.empty() || bundle_.chip.empty() || board_.chip == bundle_.chip; }
    bool bundle_fits() const {
        return bundle_chip_ok() && !(board_.flash_mb && bundle_mb() > board_.flash_mb);
    }

    void ask_flash_bundle() {
        if (!need_port()) return;
        std::string detail = bundle_.rnode
                                 ? "Everything on the board is replaced, then rnodeconf sets it up as an RNode for " +
                                       bundle_.band + ". Keep it plugged in until it's done."
                                 : "Everything on the board is replaced. Keep it plugged in until it's done.";
        if (!bundle_chip_ok())
            detail = "This is for " + bundle_.chip + ", but the board is " + board_.chip + ". It won't start. " + detail;
        else if (board_.flash_mb && bundle_mb() > board_.flash_mb)
            detail = fmt("This needs %d MB of flash; the board has %d MB. ", bundle_mb(), board_.flash_mb) + detail;
        shell_confirm("Flash " + bundle_.title + "?", detail, "Flash", [this] { run_flash_bundle(); });
    }

    // rnodeconf, from the Reticulum this package carries (prepare.sh), else one on PATH.
    std::vector<std::string> rnodeconf(std::vector<std::string> rest) const {
        std::vector<std::string> v;
        if (!kit::simulated() && kit::is_dir(std::string(kBundled) + "/RNS")) v = {"python3", "-m", "RNS.Utilities.rnodeconf"};
        else v = {"rnodeconf"};
        v.push_back(port());
        for (auto& r : rest) v.push_back(std::move(r));
        return v;
    }

    void run_flash_bundle() {
        std::vector<std::string> rest = {"write_flash"};
        if (erase_first_) rest.push_back("--erase-all");
        for (auto& o : bundle_.opts) rest.push_back(o);
        for (auto& p : bundle_.parts) {
            rest.push_back(hex(p.offset));
            rest.push_back(p.file);
        }
        std::vector<Step> steps;
        Step w;
        w.label = fmt("Writing %d files", int(bundle_.parts.size()));
        w.argv = esptool_args(rest);
        w.sim = sim_progress("Writing", {"Hash of data verified.", "Leaving...", "Hard resetting via RTS pin..."});
        w.esptool = true;
        w.risky = "The board won't start until it's flashed again.";
        steps.push_back(std::move(w));
        if (bundle_.rnode) {
            // As rnodeconf --autoinstall does after flashing: let the board
            // start, write its EEPROM (product, model, band), then the
            // firmware's checksum, which the RNode checks before it runs.
            Step wait;
            wait.label = "Waiting for the board to start";
            wait.argv = {"sleep", "7"};
            steps.push_back(std::move(wait));
            const char* half = "The board has its firmware, but isn't set up as an RNode yet. Flash it again to finish.";
            Step rom;
            rom.label = "Setting it up as an RNode (rnodeconf)";
            rom.argv = rnodeconf({"-r", "--product", bundle_.product, "--model", bundle_.model, "--hwrev", "1"});
            rom.sim = {"Opening serial port " + port() + "...", "Device connected", "Current firmware version: 1.86",
                       "Bootstrapping device EEPROM...", "EEPROM written! Validating...", "EEPROM Bootstrapping successful!"};
            rom.rnodeconf = true;
            rom.risky = half;
            rom.ok_when = {"EEPROM Bootstrapping successful", "a valid EEPROM was already present"};
            steps.push_back(std::move(rom));
            if (!bundle_.hash.empty()) {
                Step h;
                h.label = "Setting the firmware's checksum (rnodeconf)";
                h.argv = rnodeconf({"-H", bundle_.hash});
                h.sim = {"Opening serial port " + port() + "...", "Device connected", "Firmware hash set"};
                h.rnodeconf = true;
                h.risky = half;
                h.ok_when = {"Firmware hash set"};
                steps.push_back(std::move(h));
            }
        }
        run_back_ = [this] { show_home(); };
        run_steps("Flashing", bundle_.title, std::move(steps), [this] {
            finish_run("Flashed", kGood,
                       bundle_.rnode ? "Done. It's an RNode now: with it plugged in, turn on USB RNode in Reticulum."
                                     : "Done. The board restarts into Meshtastic.");
            shell_toast("Flashed");
        });
    }

    // ---- Steps: a job in several, on the Run page
    void run_steps(const std::string& title, const std::string& what, std::vector<Step> steps,
                   std::function<void()> then) {
        show_run(title, what);
        steps_title_ = title;
        steps_ = std::move(steps);
        step_i_ = 0;
        steps_then_ = std::move(then);
        fail_.clear();
        if (steps_.empty()) {
            job_.reset();
            steps_then_();
            return;
        }
        start_step();
    }

    void start_step() {
        Step& st = steps_[step_i_];
        run_title_ = steps_.size() > 1 ? steps_title_ + fmt(" (%d/%d)", int(step_i_ + 1), int(steps_.size())) : steps_title_;
        if (title_) lv_label_set_text(title_, run_title_.c_str());
        if (bar_) lv_bar_set_value(bar_, 0, LV_ANIM_OFF);
        out_.append(st.label);
        step_log_from_ = log_.size();
        start(Kind::Steps, st.argv, st.sim, st.split_cr);
    }

    // Did the step say what it says when it worked? (Always, if it has nothing to say.)
    bool step_said_ok() const {
        const Step& st = steps_[step_i_];
        if (st.ok_when.empty()) return true;
        for (size_t i = std::min(step_log_from_, log_.size()); i < log_.size(); ++i)
            for (auto& w : st.ok_when)
                if (log_[i].find(w) != std::string::npos) return true;
        return false;
    }

    // A step ended well: on to the next, or what follows them.
    void step_done() {
        Step& st = steps_[step_i_];
        if (kit::simulated())
            for (auto& f : st.sim_files) kit::write_file(f.first + (f.first == st.final ? ".part" : ""), f.second);
        if (!st.final.empty() && std::rename(st.part.c_str(), st.final.c_str()) != 0) {
            finish_run("Failed", kBad, "Could not save " + st.final);
            return;
        }
        std::function<bool()> after = st.after;   // it may add steps (and move st)
        if (after && !after()) {
            finish_run("Failed", kBad, fail_.empty() ? "It didn't work." : fail_);
            return;
        }
        if (++step_i_ < steps_.size()) {
            start_step();
            return;
        }
        steps_then_();
    }

    void step_failed(bool cancelled, bool missing) {
        Step& st = steps_[step_i_];
        if (!st.part.empty()) std::remove(st.part.c_str());
        if (st.on_fail) st.on_fail();
        if (cancelled) {
            finish_run("Stopped", kBad, "Stopped.");
            return;
        }
        if (missing) {
            std::string prog = st.argv.empty() ? "" : st.argv[0];
            finish_run("Not installed", kBad,
                       prog == "curl" ? "curl is not installed: sudo apt install curl"
                                      : (st.rnodeconf ? "rnodeconf is missing: reinstall ESP Flasher from Apps"
                                                      : prog + " is missing: reinstall ESP Flasher from Apps"));
            return;
        }
        std::string hint = st.esptool ? failure_hint(log_) : st.rnodeconf ? rnode_hint(log_) : "";
        if (hint.empty()) hint = st.fails;
        if (hint.empty()) hint = "It didn't work: what it said is above.";
        if (st.rnodeconf && st.risky) hint += std::string(" ") + st.risky;
        finish_run("Failed", kBad, hint);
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
        info_from_ = page_;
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
        if (fetching(kind_)) {
            if (!l.empty()) fetch_error_ = l;   // curl -sS: only errors
            return;
        }
        read_board_line(l, board_);
        log_.push_back(l);
        if (log_.size() > 400) {
            log_.erase(log_.begin(), log_.begin() + 200);
            step_log_from_ = step_log_from_ > 200 ? step_log_from_ - 200 : 0;
        }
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
        if (!fetching(k)) last_kind_ = k;
        bool ok = job_.status() == kit::Done::Ok;
        bool missing = job_.status() == kit::Done::Missing;
        bool cancelled = job_.status() == kit::Done::Cancelled;
        if (fetching(k)) {
            loading_ = false;
            if (missing) fetch_error_ = "curl is not installed (sudo apt install curl)";
            else if (!ok && fetch_error_.empty()) fetch_error_ = "Couldn't reach " + fetch_source_ + ". Are you online?";
            else if (!ok) fetch_error_ = "Couldn't reach " + fetch_source_ + ": " + fetch_error_;
            if (k == Kind::Listing) listing_done(ok);
            else if (k == Kind::Versions) versions_done(ok);
            else if (k == Kind::MeshBoards) mesh_boards_done(ok);
            else mesh_releases_done(ok);
            return;
        }
        if (page_ != Page::Run) return;
        if (k == Kind::Steps) {
            if (ok && !step_said_ok()) ok = false;
            if (ok) step_done();
            else step_failed(cancelled, missing);
            return;
        }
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
        shell_set_actions({{"Back", 0, "Esc", nullptr}});
        if (title_) lv_label_set_text(title_, title.c_str());
        if (bar_) {
            lv_bar_set_value(bar_, 100, LV_ANIM_OFF);
            lv_obj_set_style_bg_color(bar_, lv_color_hex(color), LV_PART_INDICATOR);
        }
        out_.append(message);
    }

    void leave_run() {
        if (job_.running() && kind_ == Kind::Steps) {
            const char* risky = step_i_ < steps_.size() ? steps_[step_i_].risky : nullptr;
            if (!risky) {
                job_.cancel();
                return;   // done() says "Stopped"; Esc again goes back
            }
            shell_confirm("Stop " + steps_title_ + "?", risky, "Stop", [this] {
                if (job_.running()) job_.cancel();
            });
            return;
        }
        if (!job_.running() && last_kind_ == Kind::Steps) {
            job_.reset();
            last_kind_ = Kind::None;
            if (run_back_) run_back_();
            else show_home();
            return;
        }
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
        else if (last_kind_ == Kind::Info && info_from_ == Page::Bundle) show_bundle();
        else if (last_kind_ == Kind::Info && info_from_ == Page::Confirm) show_confirm(file_, confirm_from_);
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

    void mesh_boards_done(bool ok) {
        std::vector<MeshBoard> b;
        if (ok && !parse_mesh_boards(fetched("meshtastic-boards.json", kSimMeshBoards), b))
            fetch_error_ = "Meshtastic sent something unexpected";
        else if (ok) mesh_boards_ = std::move(b);
        if (page_ == Page::MeshBoards) show_mesh_boards();
    }

    void mesh_releases_done(bool ok) {
        std::vector<MeshRelease> r;
        if (ok && !parse_mesh_releases(fetched("meshtastic-releases.json", kSimMeshReleases), r))
            fetch_error_ = "Meshtastic sent something unexpected";
        else if (ok) mesh_releases_ = std::move(r);
        if (page_ == Page::MeshVersions) show_mesh_versions();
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

    std::string fetch_source_ = "LauncherHub";   // what a list comes from, for its errors
    std::vector<MeshBoard> mesh_boards_;
    std::vector<MeshRelease> mesh_releases_;
    std::string mesh_target_;    // the Meshtastic board picked last ("heltec-v3")
    size_t rnode_i_ = 0;         // the RNode board, in rnode_boards()
    std::string rnode_name_;     // its name, kept in the settings
    Bundle bundle_;
    std::function<void()> bundle_back_;   // where Esc on the Bundle page goes

    std::vector<Step> steps_;
    size_t step_i_ = 0;
    size_t step_log_from_ = 0;            // where the step's output starts in log_
    std::string steps_title_;
    std::function<void()> steps_then_;    // when the last step ends well
    std::function<void()> run_back_;      // where Esc goes once they're done
    std::string fail_;                    // why a step's after() stopped
    Kind last_kind_ = Kind::None;   // what the Run page showed
    Page info_from_ = Page::Home;   // where Board info was asked from: Esc goes back there
    std::string backup_path_;
};
}  // namespace

std::unique_ptr<App> make_flasher_app() { return std::make_unique<FlasherApp>(); }

}  // namespace zs
