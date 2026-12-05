// DigiCam's picture processing: what a 2000s camera's "engine" did between
// the sensor and the card. White balance, exposure compensation, the scene
// modes, colour effects (Vivid, Sepia, B&W...), fill flash, digital zoom and
// the orange date stamp. The live view and the saved photo go through the
// same code, so what the screen shows is what gets saved.
#pragma once

#include <cstdint>
#include <string>

namespace zs::digicam {

enum class Scene { Auto, Portrait, Landscape, Night, Sports };
enum class Wb { Auto, Daylight, Cloudy, Tungsten, Fluorescent };
enum class Effect { Off, Vivid, Neutral, Sepia, BW, Retro };

struct Look {
    Scene scene = Scene::Auto;
    Wb wb = Wb::Auto;
    Effect effect = Effect::Off;
    int ev = 0;          // exposure compensation in thirds of a stop, -6..+6
    bool flash = false;  // fill flash: lifts the shadows
};

// A picture as the camera gives it: planar YUV 4:2:0 (I420).
struct Yuv {
    int w = 0, h = 0;
    const uint8_t* y = nullptr;
    const uint8_t* u = nullptr;
    const uint8_t* v = nullptr;
    bool turned = false;   // the sensor is mounted upside down: turn it 180 degrees
};

// The tables one Look needs, made once and used for every pixel.
class Developer {
public:
    explicit Developer(const Look& look);
    // The centre 1/zoom of src, scaled to out_w x out_h, into RGB888
    // (stride in bytes). Bilinear: for photos and movie frames.
    void develop(const Yuv& src, double zoom, int out_w, int out_h, uint8_t* rgb, int stride) const;
    // The same, nearest pixel, into RGB565: the live view.
    void preview(const Yuv& src, double zoom, int out_w, int out_h, uint16_t* rgb565, int stride_px) const;
    // How much brighter or darker than middle grey the centre of src is, in
    // stops (for the flash's Auto: it fires below about -1.5).
    static double brightness(const Yuv& src);
    // The part of a sw x sh picture that an out_w x out_h output at this
    // zoom shows: centred, 1/zoom of the picture, cut to the output's shape
    // (a 16:9 output from the 4:3 sensor loses a strip at top and bottom).
    struct Crop {
        double x0, y0, w, h;
    };
    static Crop crop(int sw, int sh, double zoom, int out_w, int out_h);

private:
    void pixel(int y, int u, int v, uint8_t* out) const;
    // The scene's work on the whole picture: Portrait softens the edges,
    // Landscape and Sports sharpen, Night smooths the noise.
    void finish(uint8_t* rgb, int w, int h, int stride) const;
    Scene scene_ = Scene::Auto;
    uint8_t tone_[256];
    int sat_ = 256;            // chroma gain, x256
    int cb_shift_ = 0, cr_shift_ = 0;
    int gain_[3][256];         // per channel: white balance and the effect's curve
    bool mono_ = false;
};

// Burns "'26 11 29" (and the time with with_time) into the bottom right
// corner of an RGB888 picture, in the orange seven-segment digits of the
// cameras of the time. Its height follows the picture's.
void stamp_date(uint8_t* rgb, int w, int h, int stride, long unix_time, bool with_time);
std::string stamp_text(long unix_time, bool with_time);

}  // namespace zs::digicam
