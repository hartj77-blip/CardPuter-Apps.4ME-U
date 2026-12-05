// ESP Flasher's logic without a board or a network: what a .bin file is, the
// LauncherHub catalog's answers, and reading esptool's and curl's output.
// cmake ... && ctest, or run flasher_test.
#include <cstdio>
#include <string>
#include <vector>

#include "apps/flasher/esp.h"

using namespace zs::flasher;

static int failures = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                \
        }                                                              \
    } while (0)

// An image header at `off`: magic, segments, SPI mode, flash size/speed byte,
// entry point, then the extended header with the chip id at byte 12.
static void header(std::string& s, size_t off, int chip, int size_code) {
    const unsigned char h[16] = {0xE9, 4, 2, uint8_t(size_code << 4 | 0xF), 0xac, 0x88, 0x3c, 0x40,
                                 0xEE, 0, 0, 0, uint8_t(chip & 0xff), uint8_t(chip >> 8), 0, 0};
    for (int i = 0; i < 16; ++i) s[off + size_t(i)] = char(h[i]);
}
static void partition_table(std::string& s) {
    s[0x8000] = char(0xAA);
    s[0x8001] = char(0x50);
}

int main() {
    // A full ESP32-S3 image, as M5Burner and LauncherHub serve them: the
    // bootloader at 0x0 (8 MB flash), the partition table at 0x8000.
    {
        std::string s(0x9000, char(0xFF));
        header(s, 0, 9, 3);
        partition_table(s);
        Image im = inspect(s);
        CHECK(im.kind == Image::Full);
        CHECK(im.offset == 0);
        CHECK(im.chip == 9);
        CHECK(im.flash_mb == 8);
        CHECK(describe(im) == "ESP32-S3, 8 MB flash");
        CHECK(chip_matches(im, "ESP32-S3"));
        CHECK(!chip_matches(im, "ESP32"));
        CHECK(chip_matches(im, ""));
    }
    // A full image for the first ESP32: 4 KB of 0xFF, the bootloader at 0x1000.
    {
        std::string s(0x9000, char(0xFF));
        header(s, 0x1000, 0, 2);
        partition_table(s);
        Image im = inspect(s);
        CHECK(im.kind == Image::Full);
        CHECK(im.offset == 0);
        CHECK(im.chip == 0);
        CHECK(im.flash_mb == 4);
        CHECK(describe(im) == "ESP32, 4 MB flash");
    }
    // An app on its own (PlatformIO's firmware.bin): no partition table.
    {
        std::string s(0x9000, char(0x00));
        header(s, 0, 5, 2);
        Image im = inspect(s);
        CHECK(im.kind == Image::App);
        CHECK(im.offset == 0x10000);
        CHECK(describe(im) == "ESP32-C3 app only (written at 0x10000)");
    }
    // Not firmware at all; too short; an unknown chip.
    {
        Image im = inspect("PK\x03\x04 a zip file");
        CHECK(im.kind == Image::Unknown);
        CHECK(describe(im) == "not an ESP32 image");
        CHECK(inspect("").kind == Image::Unknown);
        std::string s(0x100, char(0));
        header(s, 0, 0x55, 2);
        CHECK(inspect(s).kind == Image::App);
        CHECK(describe(inspect(s)).rfind("an unknown chip", 0) == 0);
        CHECK(chip_matches(inspect(s), "ESP32-S3"));   // unknown: can't say it's wrong
    }
    CHECK(chip_name(0x0D) == "ESP32-C6");
    CHECK(chip_name(0x12) == "ESP32-P4");
    CHECK(chip_name(99).empty());

    // esptool 4.7 (Debian trixie) and esptool 5 describing a board.
    {
        Board b;
        CHECK(read_board_line("Chip is ESP32-S3 (QFN56) (revision v0.2)", b));
        CHECK(b.chip == "ESP32-S3");
        CHECK(read_board_line("MAC: 34:85:18:5a:0c:20\r", b));
        CHECK(b.mac == "34:85:18:5a:0c:20");
        CHECK(read_board_line("Detected flash size: 8MB", b));
        CHECK(b.flash_mb == 8);
        CHECK(!read_board_line("Uploading stub...", b));
        Board c;
        CHECK(read_board_line("Chip type:          ESP32-C3 (QFN32) (revision v0.4)", c));
        CHECK(c.chip == "ESP32-C3");
        CHECK(read_board_line("Flash size: 4MB", c));
        CHECK(c.flash_mb == 4);
        CHECK(!read_board_line("Detected flash size: Unknown", c));
    }

    // Progress lines.
    CHECK(percent("Writing at 0x00010000... (5 %)") == 5);
    CHECK(percent("Writing at 0x0015c000... (100 %)") == 100);
    CHECK(percent("Writing at 0x0001a3f0 [====>          ]  45.3% 196608/1592704 bytes...") == 45);
    CHECK(percent("######################                                     37.5%") == 37);
    CHECK(percent("1048576 (25 %)") == 25);
    CHECK(percent("Hash of data verified.") == -1);
    CHECK(percent("100%% sure") == -1 || percent("100%% sure") == 100);
    CHECK(percent("% alone") == -1);

    // Why it failed.
    CHECK(failure_hint({"Connecting......", "A fatal error occurred: Failed to connect to ESP32-S3: No serial data received."})
              .find("download mode") != std::string::npos);
    CHECK(failure_hint({"could not open port '/dev/ttyACM0': [Errno 13] Permission denied: '/dev/ttyACM0'"})
              .find("dialout") != std::string::npos);
    CHECK(failure_hint({"A fatal error occurred: Could not exclusively lock port /dev/ttyACM0: [Errno 11] Resource temporarily unavailable"})
              .find("in use") != std::string::npos);
    CHECK(failure_hint({"could not open port /dev/ttyUSB0: [Errno 2] No such file or directory: '/dev/ttyUSB0'"})
              .find("isn't on that port") != std::string::npos);
    CHECK(failure_hint({"ModuleNotFoundError: No module named 'serial'"}).find("python3-serial") != std::string::npos);
    CHECK(failure_hint({"something else"}).empty());

    CHECK(hex(0) == "0x0");
    CHECK(hex(0x10000) == "0x10000");

    // LauncherHub: a page of the list (as api.launcherhub.net answers it).
    {
        Listing l;
        bool parsed = parse_listing(
            R"J({"category":"cardputer","order_by":"downloads","page":2,"page_size":100,"total":402,"items":[)J"
            R"J({"fid":"CFW749077c0cf87df91e1459acd40187","name":"Launcher (Hub)","author":"bmorcelli","star":0},)J"
            R"J({"fid":"1897200000000002864","name":"Bruce for Cardputer & ADV ","author":"owner","star":0},)J"
            R"J({"fid":"","name":"no id","author":"x"}]})J",
            l);
        CHECK(parsed);
        CHECK(l.total == 402);
        CHECK(l.page == 2);
        CHECK(l.items.size() == 2);
        CHECK(l.items[1].name == "Bruce for Cardputer & ADV");
        CHECK(l.items[0].fid == "CFW749077c0cf87df91e1459acd40187");
        CHECK(!parse_listing(R"J({"error":"Category not found."})J", l));
        CHECK(!parse_listing("<html>", l));
    }
    // A firmware's versions; one without a file to download is left out.
    {
        std::string name;
        std::vector<Version> v;
        bool parsed = parse_versions(
            R"J({"fid":"CFW749077c0cf87df91e1459acd40187","name":"Launcher (Hub)","author":"bmorcelli","category":"cardputer","star":0,"versions":[)J"
            R"J({"version":"3.0.0","file":"https://github.com/bmorcelli/Launcher/releases/download/3.0.0/Launcher-m5stack-cardputer.bin","published_at":"2026-11-06","Fs":1431680,"s":0,"f":0,"f2":0,"ao":65536,"as":1366144},)J"
            R"J({"version":"2.9.1","install":{"app":{}},"published_at":"2026-09-04"}]})J",
            name, v);
        CHECK(parsed);
        CHECK(name == "Launcher (Hub)");
        CHECK(v.size() == 1);
        CHECK(v[0].version == "3.0.0");
        CHECK(v[0].size == 1431680);
        CHECK(v[0].date == "2026-11-06");
        CHECK(v[0].file.find("Launcher-m5stack-cardputer.bin") != std::string::npos);
    }
    CHECK(listing_url("cardputer", 1, "") ==
          "https://api.launcherhub.net/firmwares?category=cardputer&order_by=downloads");
    CHECK(listing_url("cardputer-adv", 3, "doom & co") ==
          "https://api.launcherhub.net/firmwares?category=cardputer-adv&order_by=downloads&page=3&q=doom%20%26%20co");
    CHECK(versions_url("1897200000000002864") == "https://api.launcherhub.net/firmwares?fid=1897200000000002864");
    CHECK(launcher_url("m5stack-cardputer") ==
          "https://github.com/bmorcelli/Launcher/releases/latest/download/Launcher-m5stack-cardputer.bin");

    // Download names: safe, readable, never hidden or a path.
    CHECK(file_name("Bruce for Cardputer & ADV", "1.16") == "Bruce-for-Cardputer-ADV-1.16.bin");
    CHECK(file_name("../../etc/passwd", "") == "etc-passwd.bin");
    CHECK(file_name("", "") == "firmware.bin");
    CHECK(file_name("UIFlow2.0", "v2.5.5") == "UIFlow2.0-v2.5.5.bin");
    CHECK(file_name(std::string(100, 'a'), "1").size() == 60 + 2 + 4);

    CHECK(human_size(1431680) == "1.4 MB");
    CHECK(human_size(2048) == "2 KB");
    CHECK(human_size(10) == "10 bytes");

    // Every board has a catalog category; the Cardputer is the default.
    CHECK(devices().size() >= 10);
    CHECK(std::string(devices()[0].hub) == "cardputer");
    CHECK(device_index("stickc-plus2") == 2);
    CHECK(device_index("no-such-board") == 0);

    if (failures) {
        std::printf("%d failed\n", failures);
        return 1;
    }
    std::printf("ok   flasher_test\n");
    return 0;
}
