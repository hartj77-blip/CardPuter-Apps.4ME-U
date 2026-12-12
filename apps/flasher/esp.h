// ESP Flasher's logic, with no screen: what a .bin file is and where it goes,
// the LauncherHub firmware catalog, the boards it knows, Meshtastic's
// releases, RNode firmware for Reticulum, and reading what esptool and curl
// print. Tested by tests/flasher_test.cpp.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zs::flasher {

// A board the catalog and M5Launcher's releases have firmware for.
struct Device {
    const char* name;       // "Cardputer"
    const char* hub;        // LauncherHub's category ("cardputer"; "" = none)
    const char* launcher;   // M5Launcher's release file, Launcher-<this>.bin ("" = none)
};
const std::vector<Device>& devices();
// The index in devices() of a board's name, or of a hub category (what older
// settings kept), or 0 (Cardputer) if neither matches.
int device_index(const std::string& name_or_hub);

// One file of a firmware that comes in parts, and where it is written.
struct Part {
    uint32_t offset = 0;
    std::string file;
};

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

// The chip family of what esptool calls a chip, as chip_name() names them:
// "ESP32-D0WD-V3" -> "ESP32", "ESP32-S2FH4" -> "ESP32-S2", "ESP8685" -> "ESP32-C3".
std::string chip_family(const std::string& chip);

// What esptool says about a board (flash_id, and the start of every command).
struct Board {
    std::string chip;    // "ESP32-S3": its family (chip_family)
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

// ---- Meshtastic (api.meshtastic.org, release.meshtastic.org)

// A board Meshtastic builds for, from its hardware list.
struct MeshBoard {
    std::string target;    // "heltec-v3": the name in its file names
    std::string name;      // "Heltec V3"
    std::string vendor;    // "Heltec" (the list's first tag), "" if none
    bool supported = true; // Meshtastic still builds and tests it
};
// The ESP32 boards in api.meshtastic.org/resource/deviceHardware, the ones
// Meshtastic still supports first, each group sorted by name.
bool parse_mesh_boards(const std::string& json, std::vector<MeshBoard>& out);

struct MeshRelease {
    std::string version;   // "2.7.26.54e0d8d"
    bool alpha = false;
};
// api.meshtastic.org/github/firmware/list: the stable releases, then the alphas.
bool parse_mesh_releases(const std::string& json, std::vector<MeshRelease>& out);

// A board's manifest for one release (firmware-<target>-<version>.mt.json):
// what to write for a fresh install, as Meshtastic's web flasher does it.
// The factory image at 0x0, then the OTA app and the file system at their
// partitions' offsets (when the manifest has them). `mcu` is "esp32s3".
// False if it isn't a manifest or has no factory image.
bool parse_mesh_manifest(const std::string& json, std::vector<Part>& parts, std::string& mcu,
                         std::vector<std::string>& md5s);
// "esp32s3" -> "ESP32-S3", as esptool names chips. "" if unknown.
std::string mcu_chip(const std::string& mcu);

std::string mesh_boards_url();
std::string mesh_releases_url();
std::string mesh_file_url(const std::string& version, const std::string& file);
std::string mesh_manifest_name(const std::string& target, const std::string& version);

// ---- RNode firmware (Reticulum's LoRa radio), from Mark Qvist's releases

struct RNodeBand {
    const char* label;     // "868 / 915 / 923 MHz"
    const char* model;     // EEPROM model code for rnodeconf --model ("ca")
    const char* stem;      // firmware, rnode_firmware_<stem>.zip; nullptr = the board's
};
// The ESP32 boards rnodeconf --autoinstall offers, with what it writes for them.
struct RNodeBoard {
    const char* name;      // "Heltec LoRa32 v3"
    const char* stem;      // "heltec32v3"
    int chip;              // image chip id: 0 ESP32, 9 ESP32-S3
    int flash_mb;          // the --flash_size rnodeconf gives esptool
    const char* product;   // EEPROM product code for rnodeconf --product ("c1")
    std::vector<RNodeBand> bands;
};
const std::vector<RNodeBoard>& rnode_boards();
// The firmware's file stem for a board and band: the band's own or the board's.
std::string rnode_stem(const RNodeBoard& b, const RNodeBand& band);
std::string rnode_zip(const std::string& stem);   // "rnode_firmware_heltec32v3.zip"
std::string rnode_release_url();                  // the newest release's release.json
std::string rnode_url(const std::string& version, const std::string& zip);
// release.json: a zip's version and SHA-256. False if it isn't listed.
bool parse_rnode_release(const std::string& json, const std::string& zip, std::string& version,
                         std::string& sha256);
// What rnodeconf writes for a board, from the zip unpacked in `dir`.
std::vector<Part> rnode_parts(const RNodeBoard& b, const std::string& stem, const std::string& dir);
// Why rnodeconf failed, from its output, as a sentence for the user. "" when
// the output doesn't say.
std::string rnode_hint(const std::vector<std::string>& lines);
// The SHA-256 an ESP32 app image carries at its end, in hex (what rnodeconf
// -H sets so the RNode trusts its firmware). "" if the image has none.
std::string appended_hash(const std::string& image);

}  // namespace zs::flasher
