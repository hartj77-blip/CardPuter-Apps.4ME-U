// ESP Flasher's logic without a board or a network: what a .bin file is, the
// LauncherHub catalog's, Meshtastic's and RNode's answers, and reading
// esptool's and curl's output.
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
        // The first ESP32 goes by its package: it is still an "ESP32" image's chip.
        Board d;
        CHECK(read_board_line("Chip is ESP32-D0WD-V3 (revision v3.1)", d));
        CHECK(d.chip == "ESP32");
        CHECK(chip_matches(inspect(std::string("\xE9", 1) + std::string(0xFF, '\0')), d.chip));
    }
    CHECK(chip_family("ESP32-PICO-D4") == "ESP32");
    CHECK(chip_family("ESP32-S2FH4") == "ESP32-S2");
    CHECK(chip_family("ESP8685") == "ESP32-C3");
    CHECK(chip_family("ESP32-C61") == "ESP32-C61");
    CHECK(chip_family("ESP32-C6") == "ESP32-C6");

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

    // The boards: each has a catalog category or a Launcher (or both); names
    // are unique (settings keep the name); the Cardputer is the default.
    CHECK(devices().size() >= 30);
    CHECK(std::string(devices()[0].hub) == "cardputer");
    for (size_t i = 0; i < devices().size(); ++i) {
        CHECK(*devices()[i].hub || *devices()[i].launcher);
        CHECK(device_index(devices()[i].name) == int(i));
    }
    CHECK(device_index("stickc-plus2") == 2);          // what older settings kept
    CHECK(device_index("LilyGO T-Deck Plus") > 0);
    CHECK(device_index("") == 0);                      // never matches a board with no category
    CHECK(device_index("no-such-board") == 0);

    // Meshtastic's hardware list (a trimmed answer from api.meshtastic.org):
    // ESP32s only, supported ones first, by name.
    {
        std::vector<MeshBoard> b;
        bool parsed = parse_mesh_boards(
            R"J([{"hwModel":43,"hwModelSlug":"HELTEC_V3","platformioTarget":"heltec-v3","architecture":"esp32-s3","activelySupported":true,"displayName":"Heltec V3","tags":["Heltec"]},)J"
            R"J({"hwModel":9,"hwModelSlug":"RAK4631","platformioTarget":"rak4631","architecture":"nrf52840","activelySupported":true,"displayName":"RAK WisBlock 4631","tags":["RAK"]},)J"
            R"J({"hwModel":3,"hwModelSlug":"TLORA_V1","platformioTarget":"tlora-v1","architecture":"esp32","activelySupported":false,"displayName":"LILYGO T-LoRa V1","tags":["LilyGo"]},)J"
            R"J({"hwModel":4,"hwModelSlug":"TBEAM","platformioTarget":"tbeam","architecture":"esp32","activelySupported":true,"displayName":"LILYGO T-Beam","tags":["LilyGo"]},)J"
            R"J({"hwModel":95,"hwModelSlug":"TRACKSENGER","platformioTarget":"tracksenger","architecture":"esp32-s3","activelySupported":true,"displayName":"TrackSenger (small TFT)"},)J"
            R"J({"hwModel":71,"hwModelSlug":"TLORA_C6","platformioTarget":"tlora-c6","architecture":"esp32-c6","activelySupported":true,"displayName":"LilyGo T-Lora C6","tags":["LilyGo"]},)J"
            R"J({"platformioTarget":"../../etc","architecture":"esp32","displayName":"A path"},)J"
            R"J({"platformioTarget":"CDEBYTE_EoRa-S3","architecture":"esp32-s3","activelySupported":false,"displayName":"EBYTE EoRa-S3"}])J",
            b);
        CHECK(parsed);
        CHECK(b.size() == 6);
        CHECK(b[0].target == "heltec-v3");
        CHECK(b[0].vendor == "Heltec");
        CHECK(b[1].name == "LILYGO T-Beam");
        CHECK(b[2].target == "tlora-c6");
        CHECK(b[3].vendor.empty());
        CHECK(b[4].target == "CDEBYTE_EoRa-S3");
        CHECK(b[5].target == "tlora-v1");
        CHECK(!b[5].supported);
        CHECK(!parse_mesh_boards(R"J({"error":"x"})J", b));
    }
    // Its releases: stable first, then alpha; the "v" goes.
    {
        std::vector<MeshRelease> r;
        bool parsed = parse_mesh_releases(
            R"J({"releases":{"stable":[{"id":"v2.7.26.54e0d8d","title":"Meshtastic Firmware 2.7.26.54e0d8d Beta","release_notes":"line\r\nline"},)J"
            R"J({"id":"v2.7.15.567b8ea"}],"alpha":[{"id":"v2.8.3.65961e2"},{"id":"v../../x"}]},"pullRequests":[{"id":"10665"}]})J",
            r);
        CHECK(parsed);
        CHECK(r.size() == 3);
        CHECK(r[0].version == "2.7.26.54e0d8d");
        CHECK(!r[0].alpha);
        CHECK(r[2].version == "2.8.3.65961e2");
        CHECK(r[2].alpha);
    }
    // A board's manifest, as release.meshtastic.org has them: an ESP32-S3
    // (app1 and spiffs by name), and the first ESP32's (app1 is "flashApp").
    {
        std::vector<Part> p;
        std::vector<std::string> md5;
        std::string mcu;
        bool parsed = parse_mesh_manifest(
            R"J({"version":"2.7.26.54e0d8d","platformioTarget":"heltec-v3","mcu":"esp32s3","files":[)J"
            R"J({"name":"firmware-heltec-v3-2.7.26.54e0d8d.elf","md5":"3b44","bytes":22268396},)J"
            R"J({"name":"firmware-heltec-v3-2.7.26.54e0d8d.bin","md5":"d7e2","bytes":2109248,"part_name":"app0"},)J"
            R"J({"name":"firmware-heltec-v3-2.7.26.54e0d8d.factory.bin","md5":"3c65","bytes":2174784},)J"
            R"J({"name":"littlefs-heltec-v3-2.7.26.54e0d8d.bin","md5":"1a35","bytes":1572864,"part_name":"spiffs"},)J"
            R"J({"name":"mt-esp32s3-ota.bin","md5":"497d","bytes":636544,"part_name":"app1"}],)J"
            R"J("part":[{"name":"nvs","type":"data","subtype":"nvs","offset":"0x9000","size":"0x5000","flags":""},)J"
            R"J({"name":"app0","type":"app","subtype":"ota_0","offset":"0x10000","size":"0x330000","flags":""},)J"
            R"J({"name":"app1","type":"app","subtype":"ota_1","offset":"0x340000","size":"0x0A0000","flags":""},)J"
            R"J({"name":"spiffs","type":"data","subtype":"spiffs","offset":"0x670000","size":"0x180000","flags":""}]})J",
            p, mcu, md5);
        CHECK(parsed);
        CHECK(mcu == "esp32s3");
        CHECK(mcu_chip(mcu) == "ESP32-S3");
        CHECK(p.size() == 3);
        CHECK(p[0].offset == 0 && p[0].file == "firmware-heltec-v3-2.7.26.54e0d8d.factory.bin");
        CHECK(md5[0] == "3c65");
        CHECK(p[1].offset == 0x340000 && p[1].file == "mt-esp32s3-ota.bin");
        CHECK(p[2].offset == 0x670000 && p[2].file == "littlefs-heltec-v3-2.7.26.54e0d8d.bin");
        parsed = parse_mesh_manifest(
            R"J({"mcu":"esp32","files":[{"name":"firmware-tbeam-2.7.26.54e0d8d.factory.bin","md5":"a"},)J"
            R"J({"name":"littlefs-tbeam-2.7.26.54e0d8d.bin","md5":"b","part_name":"spiffs"},)J"
            R"J({"name":"mt-esp32-ota.bin","md5":"c","part_name":"app1"}],)J"
            R"J("part":[{"name":"app","subtype":"ota_0","offset":"0x010000"},{"name":"flashApp","subtype":"ota_1","offset":"0x260000"},)J"
            R"J({"name":"spiffs","subtype":"spiffs","offset":"0x300000"}]})J",
            p, mcu, md5);
        CHECK(parsed);
        CHECK(mcu_chip(mcu) == "ESP32");
        CHECK(p.size() == 3);
        CHECK(p[1].offset == 0x260000);
        CHECK(p[2].offset == 0x300000);
        // No factory image: nothing to install. A name that is a path: left out.
        CHECK(!parse_mesh_manifest(R"J({"mcu":"esp32","files":[{"name":"firmware-x.bin"}],"part":[]})J", p, mcu, md5));
        CHECK(!parse_mesh_manifest(R"J({"mcu":"esp32","files":[{"name":"../x.factory.bin"}],"part":[]})J", p, mcu, md5));
    }
    CHECK(mcu_chip("esp32-c6") == "ESP32-C6");
    CHECK(mcu_chip("nrf52840").empty());
    CHECK(mesh_file_url("2.7.26.54e0d8d", mesh_manifest_name("heltec-v3", "2.7.26.54e0d8d")) ==
          "https://release.meshtastic.org/2.7.26.54e0d8d/firmware-heltec-v3-2.7.26.54e0d8d.mt.json");

    // RNode: the boards, their firmware and what rnodeconf writes for them.
    {
        CHECK(rnode_boards().size() >= 10);
        for (auto& b : rnode_boards()) {
            CHECK(!b.bands.empty());
            CHECK(b.chip == 0 || b.chip == 9);
            CHECK(std::string(b.product).size() == 2);
            for (auto& band : b.bands) CHECK(std::string(band.model).size() == 2);
        }
        const RNodeBoard& h3 = rnode_boards()[0];
        CHECK(std::string(h3.name) == "Heltec LoRa32 v3");
        CHECK(rnode_zip(rnode_stem(h3, h3.bands[1])) == "rnode_firmware_heltec32v3.zip");
        auto p = rnode_parts(h3, "heltec32v3", "/f");
        CHECK(p.size() == 5);
        CHECK(p[1].offset == 0x0 && p[1].file == "/f/rnode_firmware_heltec32v3.bootloader");
        CHECK(p[2].offset == 0x10000 && p[2].file == "/f/rnode_firmware_heltec32v3.bin");
        CHECK(p[3].offset == 0x210000 && p[3].file == "/f/console_image.bin");
        // The first ESP32 boots from 0x1000; a band can bring its own firmware.
        for (auto& b : rnode_boards()) {
            if (std::string(b.stem) != "lora32v21") continue;
            CHECK(rnode_parts(b, b.stem, "/f")[1].offset == 0x1000);
            CHECK(rnode_stem(b, b.bands[2]) == "lora32v21_tcxo");
            CHECK(std::string(b.bands[2].model) == "b4");
        }
        CHECK(rnode_url("1.86", "rnode_firmware_tdeck.zip") ==
              "https://github.com/markqvist/RNode_Firmware/releases/download/1.86/rnode_firmware_tdeck.zip");
    }
    {
        std::string v, h;
        const char* rel =
            R"J({"rnode_firmware_heltec32v3.zip": {"hash": "3d3c8c3e8f8b4f5e1c0a3c3a6c4f7e2b9d8a1f0e5c6b7a8d9e0f1a2b3c4d5e6f", "version": "1.86"},)J"
            R"J( "rnode_firmware_bad.zip": {"hash": "zz", "version": "1.86"},)J"
            R"J( "rnode_firmware_path.zip": {"hash": "3d3c8c3e8f8b4f5e1c0a3c3a6c4f7e2b9d8a1f0e5c6b7a8d9e0f1a2b3c4d5e6f", "version": "../1"}})J";
        CHECK(parse_rnode_release(rel, "rnode_firmware_heltec32v3.zip", v, h));
        CHECK(v == "1.86");
        CHECK(h.size() == 64);
        CHECK(!parse_rnode_release(rel, "rnode_firmware_tdeck.zip", v, h));
        CHECK(!parse_rnode_release(rel, "rnode_firmware_bad.zip", v, h));
        CHECK(!parse_rnode_release(rel, "rnode_firmware_path.zip", v, h));
    }
    // What rnodeconf says when it fails.
    CHECK(rnode_hint({"[2026-12-12 10:00:00] Opening serial port /dev/ttyACM0...", "[2026-12-12 10:00:03] No answer from device"})
              .find("didn't answer") != std::string::npos);
    CHECK(rnode_hint({"This device has not been provisioned yet, cannot set firmware hash"}).find("Erase") != std::string::npos);
    CHECK(rnode_hint({"[19:16:28] Serial port opened, but RNode did not respond. Is a valid firmware installed?"})
              .find("didn't answer") != std::string::npos);
    CHECK(rnode_hint({"[19:16:24] Could not open the specified serial port. The contained exception was:"})
              .find("port") != std::string::npos);
    CHECK(rnode_hint({"EEPROM written! Validating..."}).empty());

    // The SHA-256 at the end of an app image (hash_appended, byte 23).
    {
        std::string s(0x100, char(0));
        header(s, 0, 9, 2);
        CHECK(appended_hash(s).empty());
        s[23] = 1;
        for (int i = 0; i < 32; ++i) s[s.size() - 32 + size_t(i)] = char(i == 0 ? 0xAB : i);
        std::string h = appended_hash(s);
        CHECK(h.size() == 64);
        CHECK(h.rfind("ab0102", 0) == 0);
        CHECK(h.substr(62) == "1f");
        CHECK(appended_hash("").empty());
    }

    if (failures) {
        std::printf("%d failed\n", failures);
        return 1;
    }
    std::printf("ok   flasher_test\n");
    return 0;
}
