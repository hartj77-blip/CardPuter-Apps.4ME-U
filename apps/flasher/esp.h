// ESP Flasher's logic, with no screen: what a .bin file is and where it goes,
// the LauncherHub firmware catalog, the boards it knows, and reading what
// esptool and curl print. Tested by tests/flasher_test.cpp.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zs::flasher {

// A board the catalog and M5Launcher's releases have firmware for.
struct Device {
    const char* name;       // "Cardputer"
    const char* hub;        // LauncherHub's category ("cardputer")
    const char* launcher;   // M5Launcher's release file, Launcher-<this>.bin ("" = none)
};
const std::vector<Device>& devices();
// The index in devices() of a hub category, or 0 (Cardputer) if unknown.
int device_index(const std::string& hub);

// ---- .bin files

// Espressif's chip id in an image header (esp_chip_id_t): 9 is "ESP32-S3".
// "" for an id it doesn't know.
std::string chip_name(int id);

// What a .bin file holds, from its first bytes (at least 0x8002 of them for
// a full image to be recognised).
struct Image {
    enum Kind { Unknown, Full, App };
    Kind kind = Unknown;
    uint32_t offset = 0;     // where it is written: 0x0 for a full image, 0x10000 for an app
    int chip = -1;           // chip id from the header, -1 if none
    int flash_mb = 0;        // flash size the bootloader was built for (full images), 0 if unknown
};
Image inspect(const std::string& head);
// "ESP32-S3, 8 MB flash", "ESP32 app (written at 0x10000)", "not an ESP32 image"
std::string describe(const Image& im);

// Does a board's chip ("ESP32-S3", from esptool) match an image's? True when
// either is unknown.
bool chip_matches(const Image& im, const std::string& board_chip);

// ---- esptool

// What esptool says about a board (flash_id, and the start of every command).
struct Board {
    std::string chip;    // "ESP32-S3"
    std::string mac;     // "34:85:18:01:02:03"
    int flash_mb = 0;    // 8
};
// Reads one line of esptool's output into `b`. True if it found something.
bool read_board_line(const std::string& line, Board& b);

// The percentage in a progress line, or -1: esptool 4 "Writing at 0x00010000... (45 %)",
// esptool 5 "Writing at 0x0001a3f0 [===>   ]  45.3% 196608/1592704 bytes...", curl "####   45.3%".
int percent(const std::string& line);

// Why a run of esptool failed, from its output, as a sentence for the user.
// "" when the output doesn't say.
std::string failure_hint(const std::vector<std::string>& lines);

// "0x0", "0x10000"
std::string hex(uint32_t v);

// ---- LauncherHub (api.launcherhub.net), M5Launcher's firmware catalog

struct Entry {
    std::string fid, name, author;
};
struct Listing {
    int total = 0, page = 1, page_size = 100;
    std::vector<Entry> items;
};
bool parse_listing(const std::string& json, Listing& out);

struct Version {
    std::string version, file, date;
    long size = 0;
};
// A firmware's versions, newest first. Versions without a single file to
// download (none seen so far) are left out.
bool parse_versions(const std::string& json, std::string& name, std::vector<Version>& out);

std::string url_encode(const std::string& s);
std::string listing_url(const std::string& category, int page, const std::string& query);
std::string versions_url(const std::string& fid);
// M5Launcher's newest release on GitHub, for a board's release file.
std::string launcher_url(const std::string& file);

// A safe file name for a download: "Bruce for Cardputer & ADV", "1.16" ->
// "Bruce-for-Cardputer-ADV-1.16.bin".
std::string file_name(const std::string& name, const std::string& version);

// "1.4 MB", "820 KB", "512 bytes"
std::string human_size(long bytes);

}  // namespace zs::flasher
