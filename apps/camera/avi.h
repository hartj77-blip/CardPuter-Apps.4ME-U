// DigiCam's movies: Motion JPEG in an AVI file, with 16-bit PCM sound, the
// format the point-and-shoot cameras of the 2000s recorded. Every frame is a
// whole JPEG (jpeg.h), so the Cardputer can write it as it goes, and any
// computer, phone or player opens it (VLC, mpv, QuickTime, Windows).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace zs::digicam {

class AviWriter {
public:
    ~AviWriter();
    // sound_rate 0: no sound track. Otherwise mono 16-bit PCM at that rate.
    bool open(const std::string& path, int w, int h, int sound_rate);
    bool add_frame(const std::vector<uint8_t>& jpeg);
    bool add_sound(const uint8_t* pcm, size_t bytes);   // whole samples, little-endian
    // Writes the index and the real frame rate (frames over the time
    // recorded), and closes the file. False if anything failed.
    bool close(double seconds);
    bool is_open() const { return f_ != nullptr; }
    int frames() const { return frames_; }
    uint64_t bytes() const { return pos_; }

private:
    bool chunk(const char* id, const uint8_t* data, size_t n);
    struct Entry {
        char id[4];
        uint32_t offset, size;
    };
    FILE* f_ = nullptr;
    int w_ = 0, h_ = 0, rate_ = 0, frames_ = 0;
    uint64_t sound_bytes_ = 0, pos_ = 0;
    uint32_t max_frame_ = 0;
    long movi_ = 0;   // where the 'movi' list starts
    std::vector<Entry> index_;
    bool failed_ = false;
};

// A movie, opened for playing back: where its frames are and its sound.
struct AviInfo {
    int w = 0, h = 0;
    double fps = 0;
    std::vector<std::pair<uint32_t, uint32_t>> frames;   // file offset, size of each JPEG
    std::vector<std::pair<uint32_t, uint32_t>> sound;    // the PCM chunks
    int sound_rate = 0, sound_channels = 0, sound_bits = 0;
    double seconds() const { return fps > 0 ? double(frames.size()) / fps : 0; }
};

bool avi_read(const std::string& path, AviInfo& out);
// Frame i's JPEG bytes.
bool avi_frame(const std::string& path, const AviInfo& info, size_t i, std::vector<uint8_t>& out);
// The sound track as a WAV file (for the speaker). False if there is none.
bool avi_sound_to_wav(const std::string& path, const AviInfo& info, const std::string& wav);

}  // namespace zs::digicam
