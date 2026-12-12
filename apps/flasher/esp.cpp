#include "apps/flasher/esp.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

#include "apps/browser/json.h"

namespace zs::flasher {

const std::vector<Device>& devices() {
    // Hub categories are LauncherHub's (M5Launcher's OTA_TAG for each board,
    // and api.launcherhub.net/devices); release files are M5Launcher's build
    // names (its .github/workflows/main.yml). "" where there is none: the
    // T-Display S3s have no LauncherHub category, the T-Deck Plus shares the
    // T-Deck's, and the T-Embed's Launcher is the T-Embed CC1101's.
    static const std::vector<Device> v = {
        {"Cardputer", "cardputer", "m5stack-cardputer"},
        {"Cardputer ADV", "cardputer-adv", "m5stack-cardputer"},
        {"StickC Plus2", "stickc-plus2", "m5stack-cplus2"},
        {"StickC Plus", "stickc-plus", "m5stack-plus"},
        {"StickS3", "sticks3", "m5stack-sticks3"},
        {"Core2", "core2", "m5stack-core2"},
        {"CoreS3", "cores3", "m5stack-cores3"},
        {"Core (Basic, Gray, Fire)", "core-series", "m5stack-core"},
        {"Dial / DinMeter", "dinmeter", "m5stack-dinmeter"},
        {"Tab5", "tab5", "m5stack-tab5"},
        {"PaperS3", "paper-s3", "m5stack-paper-s3"},
        {"LilyGO T-Deck", "t-deck", "lilygo-t-deck"},
        {"LilyGO T-Deck Plus", "", "lilygo-t-deck-plus"},
        {"LilyGO T-Deck Pro", "t-deck-pro", "lilygo-t-deck-pro"},
        {"LilyGO T-LoRa Pager", "t-lora-pager", "lilygo-t-lora-pager"},
        {"LilyGO T-Embed CC1101", "t-embed-cc1101", "lilygo-t-embed-all"},
        {"LilyGO T-Embed", "t-embed", ""},
        {"LilyGO T-Watch S3", "t-watch-s3", "lilygo-t-watch-s3"},
        {"LilyGO T-Watch Ultra", "t-watch-ultra", "lilygo-t-watch-ultra"},
        {"LilyGO T-HMI", "t-hmi", "lilygo-t-hmi"},
        {"LilyGO T5 E-Paper S3 Pro", "t-t5s3", "lilygo-t5-epaper-s3-pro"},
        {"LilyGO T-Display S3 Touch", "", "lilygo-t-display-S3-touch"},
        {"LilyGO T-Display S3 Pro", "", "lilygo-t-display-S3-pro"},
        {"LilyGO T-Display S3 AMOLED", "", "lilygo-t-display-S3-amoled"},
        {"LilyGO T-Display S3 AMOLED Plus", "", "lilygo-t-display-S3-amoled-plus"},
        {"LilyGO T-Display C5", "t-display-c5", "lilygo-t-display-c5"},
        {"LilyGO T-Display P4", "t-display-p4", "lilygo-t-display-p4"},
        {"LilyGO T-Dongle S3", "t-dongle-s3", "lilygo-t-dongle-s3-tft"},
        {"LilyGO T-Dongle C5", "", "lilygo-t-dongle-c5-tft"},
        {"Cheap Yellow Display (2432S028)", "CYD", "CYD-2432S028"},
    };
    return v;
}

int device_index(const std::string& key) {
    auto& d = devices();
    for (size_t i = 0; i < d.size(); ++i)
        if (key == d[i].name) return int(i);
    for (size_t i = 0; i < d.size(); ++i)
        if (*d[i].hub && key == d[i].hub) return int(i);
    return 0;
}

std::string chip_name(int id) {
    switch (id) {
        case 0x00: return "ESP32";
        case 0x02: return "ESP32-S2";
        case 0x05: return "ESP32-C3";
        case 0x09: return "ESP32-S3";
        case 0x0C: return "ESP32-C2";
        case 0x0D: return "ESP32-C6";
        case 0x10: return "ESP32-H2";
        case 0x12: return "ESP32-P4";
        case 0x14: return "ESP32-C61";
        case 0x17: return "ESP32-C5";
        default: return "";
    }
}

namespace {
uint8_t at(const std::string& s, size_t i) { return i < s.size() ? uint8_t(s[i]) : 0; }

// An image header (esp_image_header_t) starts with 0xE9; its chip id is the
// 16-bit value at byte 12, and the high nibble of byte 3 is the flash size.
bool header_at(const std::string& s, size_t off) { return s.size() >= off + 16 && at(s, off) == 0xE9; }
int chip_at(const std::string& s, size_t off) { return at(s, off + 12) | (at(s, off + 13) << 8); }
int flash_at(const std::string& s, size_t off) {
    int code = at(s, off + 3) >> 4;
    return code <= 7 ? 1 << code : 0;   // 0 = 1 MB ... 7 = 128 MB
}
// The partition table, always at 0x8000 in a full image: entries start AA 50.
bool table(const std::string& s) { return at(s, 0x8000) == 0xAA && at(s, 0x8001) == 0x50; }
}  // namespace

Image inspect(const std::string& head) {
    Image im;
    // A full image (bootloader, partition table, app; esptool merge_bin, M5Burner):
    // the bootloader at 0x0 (S2, S3, C-series) or at 0x1000 (the first ESP32).
    for (size_t boot : {size_t(0), size_t(0x1000)}) {
        if (header_at(head, boot) && table(head)) {
            im.kind = Image::Full;
            im.offset = 0;
            im.chip = chip_at(head, boot);
            im.flash_mb = flash_at(head, boot);
            return im;
        }
    }
    // An app on its own (PlatformIO's firmware.bin): written at the first app
    // partition, 0x10000 in the usual layouts.
    if (header_at(head, 0)) {
        im.kind = Image::App;
        im.offset = 0x10000;
        im.chip = chip_at(head, 0);
    }
    return im;
}

std::string describe(const Image& im) {
    std::string chip = im.chip >= 0 ? chip_name(im.chip) : "";
    if (chip.empty() && im.chip >= 0) chip = "an unknown chip";
    switch (im.kind) {
        case Image::Full:
            return chip + (im.flash_mb ? ", " + std::to_string(im.flash_mb) + " MB flash" : "");
        case Image::App:
            return chip + " app only (written at " + hex(im.offset) + ")";
        default:
            return "not an ESP32 image";
    }
}

bool chip_matches(const Image& im, const std::string& board_chip) {
    if (im.chip < 0 || board_chip.empty()) return true;
    std::string mine = chip_name(im.chip);
    return mine.empty() || mine == board_chip;
}

namespace {
std::string trim(std::string s) {
    while (!s.empty() && std::isspace(uint8_t(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(uint8_t(s[i]))) ++i;
    return s.substr(i);
}
bool starts(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
// "ESP32-S3 (QFN56) (revision v0.2)" -> "ESP32-S3"
std::string first_word(const std::string& s) {
    std::string t = trim(s);
    size_t sp = t.find(' ');
    return sp == std::string::npos ? t : t.substr(0, sp);
}
}  // namespace

std::string chip_family(const std::string& chip) {
    // Longest first: "ESP32-C61" before "ESP32-C6".
    for (const char* f : {"ESP32-C61", "ESP32-S2", "ESP32-S3", "ESP32-C2", "ESP32-C3", "ESP32-C5", "ESP32-C6",
                          "ESP32-H2", "ESP32-P4"})
        if (chip.rfind(f, 0) == 0) return f;
    if (chip.rfind("ESP8684", 0) == 0) return "ESP32-C2";
    if (chip.rfind("ESP8685", 0) == 0) return "ESP32-C3";
    if (chip.rfind("ESP32", 0) == 0) return "ESP32";   // ESP32-D0WD-V3, ESP32-PICO-D4, ESP32-U4WDH...
    return chip;
}

bool read_board_line(const std::string& raw, Board& b) {
    std::string line = trim(raw);
    // esptool 4: "Chip is ESP32-S3 (QFN56) (revision v0.2)"; 5: "Chip type:  ESP32-S3 (QFN56) ..."
    if (starts(line, "Chip is ")) {
        b.chip = chip_family(first_word(line.substr(8)));
        return true;
    }
    if (starts(line, "Chip type:")) {
        b.chip = chip_family(first_word(line.substr(10)));
        return true;
    }
    if (starts(line, "MAC:")) {
        b.mac = trim(line.substr(4));
        return true;
    }
    // esptool 4: "Detected flash size: 8MB"; 5: "Flash size: 8MB" is printed too.
    for (const char* key : {"Detected flash size:", "Flash size:"}) {
        if (starts(line, key)) {
            int mb = std::atoi(trim(line.substr(std::string(key).size())).c_str());
            if (mb > 0) {
                b.flash_mb = mb;
                return true;
            }
        }
    }
    return false;
}

int percent(const std::string& line) {
    size_t p = line.rfind('%');
    if (p == std::string::npos) return -1;
    size_t end = p;
    while (end > 0 && line[end - 1] == ' ') --end;
    size_t start = end;
    while (start > 0 && (std::isdigit(uint8_t(line[start - 1])) || line[start - 1] == '.')) --start;
    if (start == end) return -1;
    double v = std::atof(line.substr(start, end - start).c_str());
    if (v < 0 || v > 100) return -1;
    return int(v);
}

std::string failure_hint(const std::vector<std::string>& lines) {
    auto has = [&](const char* s) {
        for (auto& l : lines)
            if (l.find(s) != std::string::npos) return true;
        return false;
    };
    if (has("No module named"))
        return "A part esptool needs is missing: sudo apt install python3-serial python3-intelhex";
    if (has("Permission denied"))
        return "No permission to use the port. Your user needs to be in the dialout group.";
    if (has("exclusively lock") || has("Device or resource busy") || has("Resource temporarily unavailable"))
        return "The port is in use. Close it in Serial (or any other program), then try again.";
    if (has("Failed to connect") || has("No serial data received") || has("Wrong boot mode") ||
        has("Timed out waiting for packet"))
        return "The board didn't answer. Put it in download mode: hold its BOOT button (G0 on a "
               "Cardputer) while you plug it in, then try again.";
    if (has("could not open port") || has("No such file or directory"))
        return "The board isn't on that port any more. Plug it in again and look for boards again.";
    if (has("exceeds") && has("flash"))
        return "The file is bigger than the board's flash.";
    return "";
}

std::string hex(uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof b, "0x%X", unsigned(v));
    return b;
}

bool parse_listing(const std::string& json, Listing& out) {
    web::Json j;
    if (!web::Json::parse(json, j) || j.type != web::Json::Obj || !j.has("items")) return false;
    out = Listing{};
    out.total = j["total"].integer();
    out.page = j["page"].integer(1);
    out.page_size = j["page_size"].integer(100);
    for (auto& it : j["items"].a) {
        Entry e{it["fid"].str(), trim(it["name"].str()), trim(it["author"].str())};
        if (e.fid.empty() || e.name.empty()) continue;
        out.items.push_back(std::move(e));
    }
    return true;
}

bool parse_versions(const std::string& json, std::string& name, std::vector<Version>& out) {
    web::Json j;
    if (!web::Json::parse(json, j) || j.type != web::Json::Obj || !j.has("versions")) return false;
    name = trim(j["name"].str());
    out.clear();
    for (auto& v : j["versions"].a) {
        Version x{trim(v["version"].str()), v["file"].str(), v["published_at"].str(), long(v["Fs"].num())};
        if (x.file.empty() || x.file.rfind("http", 0) != 0) continue;
        if (x.version.empty()) x.version = "?";
        out.push_back(std::move(x));
    }
    return true;
}

std::string url_encode(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            o += char(c);
        } else {
            char b[4];
            std::snprintf(b, sizeof b, "%%%02X", c);
            o += b;
        }
    }
    return o;
}

std::string listing_url(const std::string& category, int page, const std::string& query) {
    std::string u = "https://api.launcherhub.net/firmwares?category=" + url_encode(category) + "&order_by=downloads";
    if (page > 1) u += "&page=" + std::to_string(page);
    if (!query.empty()) u += "&q=" + url_encode(query);
    return u;
}

std::string versions_url(const std::string& fid) {
    return "https://api.launcherhub.net/firmwares?fid=" + url_encode(fid);
}

std::string launcher_url(const std::string& file) {
    return "https://github.com/bmorcelli/Launcher/releases/latest/download/Launcher-" + file + ".bin";
}

std::string file_name(const std::string& name, const std::string& version) {
    std::string o;
    auto add = [&o](const std::string& s) {
        for (unsigned char c : s) {
            // A dot only after a letter or digit: no "..", no hidden files.
            if (std::isalnum(c) || c == '_' || (c == '.' && !o.empty() && std::isalnum(uint8_t(o.back()))))
                o += char(c);
            else if (!o.empty() && o.back() != '-') o += '-';
        }
        while (!o.empty() && o.back() == '-') o.pop_back();
    };
    add(name);
    if (o.size() > 60) o.resize(60);
    while (!o.empty() && o.back() == '-') o.pop_back();
    if (!version.empty()) {
        if (!o.empty()) o += '-';
        add(version);
    }
    while (!o.empty() && (o.front() == '-' || o.front() == '.')) o.erase(o.begin());
    if (o.empty()) o = "firmware";
    return o + ".bin";
}

std::string human_size(long bytes) {
    char b[32];
    if (bytes >= 1024 * 1024) std::snprintf(b, sizeof b, "%.1f MB", double(bytes) / (1024 * 1024));
    else if (bytes >= 1024) std::snprintf(b, sizeof b, "%ld KB", (bytes + 512) / 1024);
    else std::snprintf(b, sizeof b, "%ld bytes", bytes);
    return b;
}

// ---- Meshtastic

namespace {
bool starts_with(const std::string& s, const std::string& p) { return s.rfind(p, 0) == 0; }
bool ends_with(const std::string& s, const std::string& e) {
    return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0;
}
}  // namespace

bool parse_mesh_boards(const std::string& json, std::vector<MeshBoard>& out) {
    web::Json j;
    if (!web::Json::parse(json, j) || j.type != web::Json::Arr) return false;
    out.clear();
    for (auto& b : j.a) {
        // "esp32", "esp32-s3", "esp32-c3", "esp32-c6": the chips esptool flashes.
        if (!starts_with(b["architecture"].str(), "esp32")) continue;
        MeshBoard m;
        m.target = b["platformioTarget"].str();
        m.name = trim(b["displayName"].str());
        m.vendor = b["tags"].at(0).str();
        m.supported = b["activelySupported"].boolean(true);
        // The target names a folder and a URL: a plain name only.
        bool plain = !m.target.empty() && m.target[0] != '.';
        for (unsigned char c : m.target) plain = plain && (std::isalnum(c) || c == '-' || c == '_' || c == '.');
        if (!plain || m.target.find("..") != std::string::npos || m.name.empty()) continue;
        out.push_back(std::move(m));
    }
    std::stable_sort(out.begin(), out.end(), [](const MeshBoard& a, const MeshBoard& b) {
        if (a.supported != b.supported) return a.supported;
        std::string x = a.name, y = b.name;
        for (auto& c : x) c = char(std::tolower(uint8_t(c)));
        for (auto& c : y) c = char(std::tolower(uint8_t(c)));
        return x < y;
    });
    return true;
}

bool parse_mesh_releases(const std::string& json, std::vector<MeshRelease>& out) {
    web::Json j;
    if (!web::Json::parse(json, j) || j.type != web::Json::Obj || !j.has("releases")) return false;
    out.clear();
    for (const char* kind : {"stable", "alpha"}) {
        for (auto& r : j["releases"][kind].a) {
            std::string v = r["id"].str();
            if (!v.empty() && v[0] == 'v') v.erase(0, 1);
            // Only a version can name a folder on release.meshtastic.org.
            bool ok = !v.empty();
            for (unsigned char c : v) ok = ok && (std::isalnum(c) || c == '.' || c == '-');
            if (ok) out.push_back({v, kind[0] == 'a'});
        }
    }
    return true;
}

namespace {
// A partition's offset by its name, else by its subtype: some boards' tables
// call app1 "flashApp" (the first ESP32's), so Meshtastic's web flasher
// looks for the subtype too.
long part_offset(const web::Json& parts, const char* name, const char* subtype) {
    for (int pass = 0; pass < 2; ++pass) {
        for (auto& p : parts.a) {
            if ((pass == 0 && p["name"].str() == name) || (pass == 1 && p["subtype"].str() == subtype)) {
                std::string o = p["offset"].str();
                char* end = nullptr;
                long v = std::strtol(o.c_str(), &end, 16);
                if (o.empty() || !end || *end) return -1;
                return v;
            }
        }
    }
    return -1;
}
}  // namespace

bool parse_mesh_manifest(const std::string& json, std::vector<Part>& parts, std::string& mcu,
                         std::vector<std::string>& md5s) {
    web::Json j;
    if (!web::Json::parse(json, j) || j.type != web::Json::Obj || !j.has("files")) return false;
    parts.clear();
    md5s.clear();
    mcu = j["mcu"].str();
    const web::Json* factory = nullptr;
    const web::Json* ota = nullptr;
    const web::Json* fs = nullptr;
    for (auto& f : j["files"].a) {
        std::string n = f["name"].str(), part = f["part_name"].str();
        // A name with a slash, or "..", would write outside the folder.
        if (n.empty() || n.find('/') != std::string::npos || n.find("..") != std::string::npos) continue;
        if (ends_with(n, ".factory.bin")) factory = &f;
        else if (part == "app1" || (part.empty() && (starts_with(n, "bleota") || (starts_with(n, "mt-") && ends_with(n, "-ota.bin")))))
            ota = &f;
        else if (part == "spiffs" || (part.empty() && starts_with(n, "littlefs")))
            fs = &f;
    }
    if (!factory) return false;
    auto add = [&](const web::Json* f, long off) {
        if (!f || off < 0) return;
        parts.push_back({uint32_t(off), (*f)["name"].str()});
        md5s.push_back((*f)["md5"].str());
    };
    add(factory, 0);
    add(ota, part_offset(j["part"], "app1", "ota_1"));
    add(fs, part_offset(j["part"], "spiffs", "spiffs"));
    return true;
}

std::string mcu_chip(const std::string& mcu) {
    // "esp32s3", "esp32-s3" -> "ESP32-S3"; "esp32" -> "ESP32"
    std::string m;
    for (char c : mcu)
        if (c != '-' && c != '_') m += char(std::toupper(uint8_t(c)));
    if (m.rfind("ESP32", 0) != 0) return "";
    if (m.size() == 5) return m;
    return "ESP32-" + m.substr(5);
}

std::string mesh_boards_url() { return "https://api.meshtastic.org/resource/deviceHardware"; }
std::string mesh_releases_url() { return "https://api.meshtastic.org/github/firmware/list"; }
std::string mesh_file_url(const std::string& version, const std::string& file) {
    return "https://release.meshtastic.org/" + version + "/" + file;
}
std::string mesh_manifest_name(const std::string& target, const std::string& version) {
    return "firmware-" + target + "-" + version + ".mt.json";
}

// ---- RNode firmware

const std::vector<RNodeBoard>& rnode_boards() {
    // The ESP32 boards in rnodeconf --autoinstall (RNS/Utilities/rnodeconf.py,
    // Reticulum 1.6.2), with the product and model codes it writes to the
    // EEPROM for each band, and its esptool --flash_size. The LoRa32 v2.1 with
    // a TCXO takes its own firmware, but keeps the v2.1's model codes.
    static const std::vector<RNodeBoard> v = {
        {"Heltec LoRa32 v3", "heltec32v3", 9, 8, "c1",
         {{"433 MHz", "c5", nullptr}, {"868 / 915 / 923 MHz", "ca", nullptr}}},
        {"Heltec LoRa32 v4", "heltec32v4pa", 9, 16, "c3", {{"868 / 915 / 923 MHz", "c8", nullptr}}},
        {"Heltec LoRa32 v2", "heltec32v2", 0, 8, "c0",
         {{"433 MHz", "c4", nullptr}, {"868 / 915 / 923 MHz", "c9", nullptr}}},
        {"LilyGO T-Beam", "tbeam", 0, 4, "e0",
         {{"433 MHz (SX1278)", "e4", nullptr},
          {"868 / 915 / 923 MHz (SX1276)", "e9", nullptr},
          {"433 MHz (SX1268)", "e3", "tbeam_sx1262"},
          {"868 / 915 / 923 MHz (SX1262)", "e8", "tbeam_sx1262"}}},
        {"LilyGO T-Beam Supreme", "tbeam_supreme", 9, 4, "ea",
         {{"433 MHz", "db", nullptr}, {"868 / 915 / 923 MHz", "dc", nullptr}}},
        {"LilyGO T-Deck", "tdeck", 9, 4, "d0", {{"433 MHz", "d4", nullptr}, {"868 / 915 / 923 MHz", "d9", nullptr}}},
        {"LilyGO T3S3", "t3s3", 9, 4, "03",
         {{"433 MHz (SX1268)", "a1", nullptr},
          {"868 / 915 / 923 MHz (SX1262)", "a6", nullptr},
          {"433 MHz (SX1278)", "a5", "t3s3_sx127x"},
          {"868 / 915 / 923 MHz (SX1276)", "aa", "t3s3_sx127x"},
          {"2.4 GHz (SX1280 with PA)", "ac", "t3s3_sx1280_pa"}}},
        {"LilyGO LoRa32 v2.1 (T3 v1.6)", "lora32v21", 0, 4, "b1",
         {{"433 MHz", "b4", nullptr},
          {"868 / 915 / 923 MHz", "b9", nullptr},
          {"433 MHz, with TCXO", "b4", "lora32v21_tcxo"},
          {"868 / 915 / 923 MHz, with TCXO", "b9", "lora32v21_tcxo"}}},
        {"LilyGO LoRa32 v2.0", "lora32v20", 0, 4, "b0",
         {{"433 MHz", "b3", nullptr}, {"868 / 915 / 923 MHz", "b8", nullptr}}},
        {"LilyGO LoRa32 v1.0", "lora32v10", 0, 4, "b2",
         {{"433 MHz", "ba", nullptr}, {"868 / 915 / 923 MHz", "bb", nullptr}}},
        {"Seeed XIAO ESP32S3 + Wio-SX1262", "xiao_esp32s3", 9, 8, "eb",
         {{"433 MHz", "de", nullptr}, {"868 MHz", "dd", nullptr}}},
    };
    return v;
}

std::string rnode_stem(const RNodeBoard& b, const RNodeBand& band) { return band.stem ? band.stem : b.stem; }
std::string rnode_zip(const std::string& stem) { return "rnode_firmware_" + stem + ".zip"; }
std::string rnode_release_url() {
    return "https://github.com/markqvist/RNode_Firmware/releases/latest/download/release.json";
}
std::string rnode_url(const std::string& version, const std::string& zip) {
    return "https://github.com/markqvist/RNode_Firmware/releases/download/" + version + "/" + zip;
}

bool parse_rnode_release(const std::string& json, const std::string& zip, std::string& version,
                         std::string& sha256) {
    web::Json j;
    if (!web::Json::parse(json, j) || j.type != web::Json::Obj || !j.has(zip.c_str())) return false;
    const web::Json& e = j[zip.c_str()];
    version = e["version"].str();
    sha256 = e["hash"].str();
    // A version names a folder and a URL: digits and dots only. The hash is 64 hex digits.
    if (version.empty() || sha256.size() != 64) return false;
    for (unsigned char c : version)
        if (!std::isdigit(c) && c != '.') return false;
    for (unsigned char c : sha256)
        if (!std::isxdigit(c)) return false;
    return true;
}

std::vector<Part> rnode_parts(const RNodeBoard& b, const std::string& stem, const std::string& dir) {
    // As rnodeconf runs esptool: the first ESP32 boots from 0x1000, the others from 0x0;
    // the console (its web pages) goes in the file system at 0x210000.
    std::string f = dir + "/rnode_firmware_" + stem;
    return {{0xe000, f + ".boot_app0"},
            {b.chip == 0 ? 0x1000u : 0x0u, f + ".bootloader"},
            {0x10000, f + ".bin"},
            {0x210000, dir + "/console_image.bin"},
            {0x8000, f + ".partitions"}};
}

std::string rnode_hint(const std::vector<std::string>& lines) {
    auto has = [&](const char* s) {
        for (auto& l : lines)
            if (l.find(s) != std::string::npos) return true;
        return false;
    };
    if (has("No module named"))
        return "A part rnodeconf needs is missing: sudo apt install python3-serial python3-cryptography";
    if (has("Permission denied"))
        return "No permission to use the port. Your user needs to be in the dialout group.";
    if (has("Could not open the specified serial port"))
        return "The board isn't on that port any more. Plug it in again, look for boards again, then flash it again.";
    if (has("No answer from device") || has("Could not detect a connected RNode") || has("did not respond"))
        return "The board has its RNode firmware, but didn't answer rnodeconf. Unplug it, plug it in "
               "again, then flash it again.";
    if (has("has not been provisioned"))
        return "The board's RNode settings weren't written. Flash it again with \"Erase the board first\" on.";
    return "";
}

std::string appended_hash(const std::string& image) {
    // esp_image_header_t: byte 23 is hash_appended. The SHA-256 is then the last 32 bytes.
    if (image.size() < 24 + 32 || uint8_t(image[0]) != 0xE9 || image[23] != 1) return "";
    std::string o;
    char b[3];
    for (size_t i = image.size() - 32; i < image.size(); ++i) {
        std::snprintf(b, sizeof b, "%02x", unsigned(uint8_t(image[i])));
        o += b;
    }
    return o;
}

}  // namespace zs::flasher
