// DigiCam's picture, movie and processing code, without a screen:
// JPEG out and back in (and, where Python's Pillow is installed, read by it
// too), Exif, decoding at 1/2 to 1/8, a movie with sound written and read
// back, and the looks (exposure, B&W, sepia, the date stamp).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "apps/camera/avi.h"
#include "apps/camera/develop.h"
#include "apps/camera/jpeg.h"

using namespace zs::digicam;

static int failures = 0;
#define CHECK(c)                                                    \
    do {                                                            \
        if (!(c)) {                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++failures;                                             \
        }                                                           \
    } while (0)

// A test card: colour ramps and a checkerboard.
static std::vector<uint8_t> card(int w, int h) {
    std::vector<uint8_t> px(size_t(w) * h * 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[(size_t(y) * w + x) * 3];
            p[0] = uint8_t(x * 255 / (w - 1));
            p[1] = uint8_t(y * 255 / (h - 1));
            p[2] = ((x / 16 + y / 16) & 1) ? 210 : 40;
        }
    return px;
}

static double mean_error(const Rgb& a, const std::vector<uint8_t>& ref, int w, int h, int scale) {
    double e = 0;
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) {
            int sx = std::min(w - 1, x * scale + scale / 2), sy = std::min(h - 1, y * scale + scale / 2);
            for (int c = 0; c < 3; ++c) e += std::abs(a.px[(size_t(y) * a.w + x) * 3 + c] - ref[(size_t(sy) * w + sx) * 3 + c]);
        }
    return e / (double(a.w) * a.h * 3);
}

// Planar YUV from RGB, as the camera gives it.
static std::vector<uint8_t> to_yuv(const std::vector<uint8_t>& rgb, int w, int h) {
    std::vector<uint8_t> o(size_t(w) * h * 3 / 2);
    uint8_t *Y = o.data(), *U = Y + w * h, *V = U + w * h / 4;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = &rgb[(size_t(y) * w + x) * 3];
            Y[y * w + x] = uint8_t(std::lround(0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]));
            if (y % 2 == 0 && x % 2 == 0) {
                U[(y / 2) * (w / 2) + x / 2] = uint8_t(std::lround(128 - 0.168736 * p[0] - 0.331264 * p[1] + 0.5 * p[2]));
                V[(y / 2) * (w / 2) + x / 2] = uint8_t(std::lround(128 + 0.5 * p[0] - 0.418688 * p[1] - 0.081312 * p[2]));
            }
        }
    return o;
}

static void test_jpeg() {
    const int w = 333, h = 250;   // not a multiple of 16: the edges are padded
    std::vector<uint8_t> px = card(w, h);
    std::vector<uint8_t> exif = exif_block("ZeroOS", "DigiCam", "2026:11:29 14:05:00", w, h);
    std::vector<uint8_t> j = jpeg_encode(px.data(), w, h, 90, exif);
    CHECK(j.size() > 1000 && j[0] == 0xFF && j[1] == 0xD8 && j[j.size() - 2] == 0xFF && j[j.size() - 1] == 0xD9);
    CHECK(std::string(j.begin() + 6, j.begin() + 10) == "Exif");
    int sw = 0, sh = 0;
    CHECK(jpeg_size(j.data(), j.size(), sw, sh) && sw == w && sh == h);

    Rgb full;
    CHECK(jpeg_decode(j.data(), j.size(), 0, 0, full) && full.w == w && full.h == h);
    CHECK(mean_error(full, px, w, h, 1) < 4.0);
    Rgb half;
    CHECK(jpeg_decode(j.data(), j.size(), w / 2, h / 2, half) && half.w == (w + 1) / 2);
    CHECK(mean_error(half, px, w, h, 2) < 6.0);
    Rgb eighth;   // DC values only
    CHECK(jpeg_decode(j.data(), j.size(), 1, 1, eighth) && eighth.w == (w + 7) / 8 && eighth.h == (h + 7) / 8);

    // Lower quality: a smaller file.
    CHECK(jpeg_encode(px.data(), w, h, 60).size() < j.size());
    // Not a JPEG, or cut short: refused, no crash.
    std::vector<uint8_t> junk(100, 0x55);
    Rgb none;
    CHECK(!jpeg_decode(junk.data(), junk.size(), 0, 0, none));
    std::vector<uint8_t> cut(j.begin(), j.begin() + 400);
    jpeg_decode(cut.data(), cut.size(), 0, 0, none);

    // Pillow reads it too, and its Exif (only where it is installed).
    if (std::system("python3 -c 'import PIL' 2>/dev/null") == 0) {
        const char* path = "camera_test.jpg";
        FILE* f = std::fopen(path, "wb");
        std::fwrite(j.data(), 1, j.size(), f);
        std::fclose(f);
        int r = std::system(
            "python3 -c \"from PIL import Image; im=Image.open('camera_test.jpg'); im.load(); e=im.getexif(); "
            "assert im.size==(333,250) and e[0x110]=='DigiCam' and e[0x132]=='2026:11:29 14:05:00'\"");
        CHECK(r == 0);
        std::remove(path);
    }
}

static void test_avi() {
    const char* path = "camera_test.avi";
    std::vector<uint8_t> px = card(320, 240);
    std::vector<uint8_t> frame = jpeg_encode(px.data(), 320, 240, 80);
    AviWriter a;
    CHECK(a.open(path, 320, 240, 16000));
    std::vector<uint8_t> pcm(3200);   // a tenth of a second of 16 kHz mono
    for (size_t i = 0; i < pcm.size(); i += 2) pcm[i] = uint8_t(i);
    for (int i = 0; i < 25; ++i) {
        CHECK(a.add_frame(frame));
        CHECK(a.add_sound(pcm.data(), pcm.size()));
    }
    CHECK(a.frames() == 25);
    CHECK(a.close(2.5));

    AviInfo in;
    CHECK(avi_read(path, in));
    CHECK(in.w == 320 && in.h == 240);
    CHECK(in.frames.size() == 25);
    CHECK(std::abs(in.fps - 10.0) < 0.01);
    CHECK(std::abs(in.seconds() - 2.5) < 0.01);
    CHECK(in.sound_rate == 16000 && in.sound_channels == 1 && in.sound_bits == 16 && in.sound.size() == 25);
    std::vector<uint8_t> back;
    CHECK(avi_frame(path, in, 24, back) && back == frame);
    CHECK(avi_sound_to_wav(path, in, "camera_test.wav"));
    FILE* f = std::fopen("camera_test.wav", "rb");
    CHECK(f != nullptr);
    if (f) {
        std::fseek(f, 0, SEEK_END);
        CHECK(std::ftell(f) == long(44 + 25 * pcm.size()));
        std::fclose(f);
    }
    // ffprobe agrees, where it is installed.
    if (std::system("command -v ffprobe >/dev/null 2>&1") == 0)
        CHECK(std::system("ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames "
                          "-of csv=p=0 camera_test.avi | grep -qx 25") == 0);
    std::remove("camera_test.wav");
    std::remove(path);

    // No sound track.
    AviWriter b;
    CHECK(b.open(path, 320, 240, 0));
    CHECK(b.add_frame(frame));
    CHECK(b.close(0.1));
    AviInfo in2;
    CHECK(avi_read(path, in2) && in2.frames.size() == 1 && in2.sound_rate == 0);
    CHECK(!avi_sound_to_wav(path, in2, "camera_test.wav"));
    std::remove(path);
}

static void test_develop() {
    const int w = 64, h = 48;
    std::vector<uint8_t> rgb = card(w, h);
    std::vector<uint8_t> yuv = to_yuv(rgb, w, h);
    Yuv src{w, h, yuv.data(), yuv.data() + w * h, yuv.data() + w * h * 5 / 4};

    auto mean = [&](const Look& l, int c) {
        std::vector<uint8_t> o(size_t(w) * h * 3);
        Developer(l).develop(src, 1.0, w, h, o.data(), w * 3);
        double s = 0;
        for (size_t i = size_t(c); i < o.size(); i += 3) s += o[i];
        return s / (w * h);
    };
    Look plain;
    // The plain look keeps the picture as it was.
    std::vector<uint8_t> o(size_t(w) * h * 3);
    Developer(plain).develop(src, 1.0, w, h, o.data(), w * 3);
    Rgb out{w, h, o};
    CHECK(mean_error(out, rgb, w, h, 1) < 8.0);

    Look bright = plain, dark = plain;
    bright.ev = 3;
    dark.ev = -3;
    CHECK(mean(bright, 1) > mean(plain, 1) + 10);
    CHECK(mean(dark, 1) < mean(plain, 1) - 10);
    Look flash = plain;
    flash.flash = true;
    CHECK(mean(flash, 1) > mean(plain, 1));

    Look bw = plain;
    bw.effect = Effect::BW;
    Developer(bw).develop(src, 1.0, w, h, o.data(), w * 3);
    bool grey = true;
    for (size_t i = 0; i < o.size(); i += 3) grey = grey && std::abs(o[i] - o[i + 2]) <= 1 && std::abs(o[i] - o[i + 1]) <= 1;
    CHECK(grey);
    Look sepia = plain;
    sepia.effect = Effect::Sepia;
    CHECK(mean(sepia, 0) > mean(sepia, 2) + 15);   // warm brown
    Look tungsten = plain;
    tungsten.wb = Wb::Tungsten;
    CHECK(mean(tungsten, 2) > mean(plain, 2) && mean(tungsten, 0) < mean(plain, 0));

    // Digital zoom 2x: the middle of the card fills the picture.
    Developer(plain).develop(src, 2.0, w, h, o.data(), w * 3);
    {
        // On ramps only (no checkerboard edges), the middle half fills the picture.
        std::vector<uint8_t> ramp = card(w, h);
        for (size_t i = 2; i < ramp.size(); i += 3) ramp[i] = 128;
        std::vector<uint8_t> ry = to_yuv(ramp, w, h);
        Yuv rs{w, h, ry.data(), ry.data() + w * h, ry.data() + w * h * 5 / 4};
        Developer(plain).develop(rs, 2.0, w, h, o.data(), w * 3);
        const uint8_t* want = &ramp[(size_t(h / 4) * w + w / 4) * 3];
        CHECK(std::abs(o[0] - want[0]) < 12 && std::abs(o[1] - want[1]) < 12);
    }

    // Preview: RGB565, same picture.
    std::vector<uint16_t> p(size_t(w) * h);
    Developer(plain).preview(src, 1.0, w, h, p.data(), w);
    CHECK(std::abs(int(p[size_t(h - 1) * w + (w - 1)] >> 11) * 255 / 31 - 255) < 24);

    // Turned (the Cardputer Zero's camera is upside down): the top-left
    // pixel of the result is the source's bottom-right.
    {
        Yuv t = src;
        t.turned = true;
        std::vector<uint8_t> a(size_t(w) * h * 3), b(size_t(w) * h * 3);
        Developer(plain).develop(src, 1.0, w, h, a.data(), w * 3);
        Developer(plain).develop(t, 1.0, w, h, b.data(), w * 3);
        bool same = true;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (int c = 0; c < 3; ++c)
                    same = same && a[(size_t(y) * w + x) * 3 + c] == b[(size_t(h - 1 - y) * w + (w - 1 - x)) * 3 + c];
        CHECK(same);
        std::vector<uint16_t> pa(size_t(w) * h), pb(size_t(w) * h);
        Developer(plain).preview(src, 1.0, w, h, pa.data(), w);
        Developer(plain).preview(t, 1.0, w, h, pb.data(), w);
        CHECK(pa[0] == pb[size_t(w) * h - 1]);
    }

    // The scenes change the picture itself, not only its colours. Detail is
    // measured as the mean step between neighbouring pixels, in the middle
    // and at the edge of a fine checkerboard.
    {
        const int W = 160, H = 120;
        std::vector<uint8_t> fine(size_t(W) * H * 3);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                for (int c = 0; c < 3; ++c) fine[(size_t(y) * W + x) * 3 + c] = ((x / 3 + y / 3) & 1) ? 190 : 70;
        std::vector<uint8_t> fy = to_yuv(fine, W, H);
        Yuv fs{W, H, fy.data(), fy.data() + W * H, fy.data() + W * H * 5 / 4};
        auto detail = [&](Scene sc, int x0, int x1) {
            Look l;
            l.scene = sc;
            std::vector<uint8_t> o2(size_t(W) * H * 3);
            Developer(l).develop(fs, 1.0, W, H, o2.data(), W * 3);
            double d = 0;
            int n = 0;
            for (int y = H / 2 - 10; y < H / 2 + 10; ++y)
                for (int x = x0; x < x1; ++x, ++n) d += std::abs(o2[(size_t(y) * W + x) * 3 + 1] - o2[(size_t(y) * W + x + 1) * 3 + 1]);
            return d / n;
        };
        double auto_mid = detail(Scene::Auto, W / 2 - 10, W / 2 + 10), auto_edge = detail(Scene::Auto, 2, 22);
        CHECK(detail(Scene::Portrait, 2, 22) < auto_edge * 0.5);                // the edges go soft
        CHECK(detail(Scene::Portrait, W / 2 - 10, W / 2 + 10) > auto_mid * 0.6);  // the middle stays sharp-ish
        CHECK(detail(Scene::Landscape, W / 2 - 10, W / 2 + 10) > auto_mid * 1.1);  // sharper
        CHECK(detail(Scene::Night, W / 2 - 10, W / 2 + 10) < auto_mid);           // smoother
        Look night, day;
        night.scene = Scene::Night;
        CHECK(mean(night, 1) > mean(day, 1) + 15);   // and much brighter
    }

    // The date stamp: orange in the bottom right, nothing at the top left.
    std::vector<uint8_t> blank(size_t(640) * 480 * 3, 0);
    stamp_date(blank.data(), 640, 480, 640 * 3, 1796000000L, true);
    int orange = 0;
    for (int y = 400; y < 480; ++y)
        for (int x = 320; x < 640; ++x) {
            const uint8_t* q = &blank[(size_t(y) * 640 + x) * 3];
            orange += q[0] == 255 && q[1] == 138 && q[2] == 28;
        }
    CHECK(orange > 200);
    CHECK(blank[0] == 0 && blank[1] == 0);
    CHECK(stamp_text(0, false).size() == 9);   // 'YY MM DD
}

int main() {
    test_jpeg();
    test_avi();
    test_develop();
    if (failures) {
        std::printf("%d failed\n", failures);
        return 1;
    }
    std::printf("ok   camera: jpeg, avi, develop\n");
    return 0;
}
