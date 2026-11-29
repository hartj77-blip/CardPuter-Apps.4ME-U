// DigiCam's JPEG: a baseline encoder for its photos and movie frames, and a
// decoder for showing them again (README.md, "How it works").
//
// The encoder writes what every camera of the 2000s wrote: baseline JPEG,
// 4:2:0 colour, the example tables from the JPEG standard (ITU-T T.81
// Annex K) scaled by a quality, and an Exif block with the date.
//
// The decoder reads baseline (and extended Huffman) files: ours, and those
// most other cameras and phones make. Progressive and arithmetic-coded files
// are refused. It can scale down while it decodes (1/2, 1/4, 1/8: an 8
// megapixel photo comes out at 408 x 306 from its DC values alone), which is
// how playback stays quick on the Cardputer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zs::digicam {

struct Rgb {
    int w = 0, h = 0;
    std::vector<uint8_t> px;   // w * h * 3, R G B
};

// rgb is w * h * 3 bytes. quality 1..100. app1, if not empty, is written as
// an APP1 segment (exif_block()); otherwise the file gets a JFIF header.
std::vector<uint8_t> jpeg_encode(const uint8_t* rgb, int w, int h, int quality,
                                 const std::vector<uint8_t>& app1 = {});

// The Exif block for jpeg_encode(): camera make and model, the date and time
// ("2026:11:29 14:05:00") and the picture's size.
std::vector<uint8_t> exif_block(const std::string& make, const std::string& model, const std::string& when,
                                int w, int h);

// The picture's size without decoding it. False if it isn't a JPEG we read.
bool jpeg_size(const uint8_t* data, size_t n, int& w, int& h);

// Decode, shrunk by 1, 2, 4 or 8: the most it can be while still at least
// min_w x min_h (0, 0 = full size). False for files it can't read.
bool jpeg_decode(const uint8_t* data, size_t n, int min_w, int min_h, Rgb& out);

}  // namespace zs::digicam
