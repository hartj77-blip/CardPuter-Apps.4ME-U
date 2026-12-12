// Reading PNG and JPEG pictures (border pictures, covers) with stb_image:
// ZeroOS's LVGL is built without an image decoder.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zs::games {

// Decode a PNG or JPEG file's bytes into RGBA (4 bytes a pixel, row by row).
// At most 4096 x 4096. On failure, error says why.
bool decode_picture(const std::vector<uint8_t>& file, int& w, int& h, std::vector<uint8_t>& rgba,
                    std::string& error);

// A file's bytes (at most max); false if it can't be read or is bigger.
bool read_bytes(const std::string& path, std::vector<uint8_t>& out, size_t max);

}  // namespace zs::games
