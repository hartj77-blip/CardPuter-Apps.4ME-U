#include "apps/games/image.h"

#include <fstream>
#include <iterator>

// stb_image (public domain, third_party/stb_image.h), for PNG and JPEG only.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 4096
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "apps/games/third_party/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace zs::games {

bool decode_picture(const std::vector<uint8_t>& file, int& w, int& h, std::vector<uint8_t>& rgba,
                    std::string& error) {
    w = h = 0;
    rgba.clear();
    if (file.empty() || file.size() > size_t(1) << 30) {
        error = "The picture is empty or too big";
        return false;
    }
    int n = 0;
    uint8_t* px = stbi_load_from_memory(file.data(), int(file.size()), &w, &h, &n, 4);
    if (!px) {
        const char* why = stbi_failure_reason();
        error = std::string("Not a PNG or JPEG this app can read") + (why ? std::string(" (") + why + ")" : "");
        w = h = 0;
        return false;
    }
    rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}

bool read_bytes(const std::string& path, std::vector<uint8_t>& out, size_t max) {
    out.clear();
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamoff size = f.tellg();
    if (size < 0 || size_t(size) > max) return false;
    f.seekg(0);
    out.resize(size_t(size));
    return size == 0 || bool(f.read(reinterpret_cast<char*>(out.data()), size));
}

}  // namespace zs::games
