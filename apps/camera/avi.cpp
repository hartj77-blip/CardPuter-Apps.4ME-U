// AVI (RIFF) with a Motion JPEG video stream and an optional PCM sound
// stream, laid out as Microsoft's AVI file format reference describes:
// RIFF 'AVI ' { LIST 'hdrl' { avih, LIST 'strl' {strh, strf}... },
//               LIST 'movi' { 00dc, 01wb... }, idx1 }.
// The header has a fixed size, so close() can write it again in place with
// the real counts once recording stops.
#include "apps/camera/avi.h"

#include <cstring>
#include <functional>

namespace zs::digicam {
namespace {

void le16(std::vector<uint8_t>& o, uint32_t v) {
    o.push_back(uint8_t(v));
    o.push_back(uint8_t(v >> 8));
}
void le32(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; ++i) o.push_back(uint8_t(v >> (8 * i)));
}
void fourcc(std::vector<uint8_t>& o, const char* id) { o.insert(o.end(), id, id + 4); }
uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

struct HeaderValues {
    int w, h, rate, frames;
    uint32_t usec_per_frame, fps_rate, fps_scale, max_frame, sound_samples;
    uint64_t riff_size, movi_size;
};

// The whole header up to and including "LIST <size> movi".
std::vector<uint8_t> header(const HeaderValues& v) {
    std::vector<uint8_t> strl_v, strl_a, hdrl, o;
    // Video stream.
    fourcc(strl_v, "strh");
    le32(strl_v, 56);
    fourcc(strl_v, "vids");
    fourcc(strl_v, "MJPG");
    le32(strl_v, 0);                         // flags
    le32(strl_v, 0);                         // priority, language
    le32(strl_v, 0);                         // initial frames
    le32(strl_v, v.fps_scale);
    le32(strl_v, v.fps_rate);
    le32(strl_v, 0);                         // start
    le32(strl_v, uint32_t(v.frames));        // length
    le32(strl_v, v.max_frame);               // suggested buffer
    le32(strl_v, 0xFFFFFFFF);                // quality
    le32(strl_v, 0);                         // sample size
    le16(strl_v, 0);
    le16(strl_v, 0);
    le16(strl_v, uint32_t(v.w));
    le16(strl_v, uint32_t(v.h));
    fourcc(strl_v, "strf");
    le32(strl_v, 40);
    le32(strl_v, 40);
    le32(strl_v, uint32_t(v.w));
    le32(strl_v, uint32_t(v.h));
    le16(strl_v, 1);
    le16(strl_v, 24);
    fourcc(strl_v, "MJPG");
    le32(strl_v, uint32_t(v.w * v.h * 3));
    le32(strl_v, 0);
    le32(strl_v, 0);
    le32(strl_v, 0);
    le32(strl_v, 0);
    if (v.rate) {
        fourcc(strl_a, "strh");
        le32(strl_a, 56);
        fourcc(strl_a, "auds");
        le32(strl_a, 0);
        le32(strl_a, 0);
        le32(strl_a, 0);
        le32(strl_a, 0);
        le32(strl_a, 2);                       // scale: one block (a 16-bit sample)
        le32(strl_a, uint32_t(v.rate * 2));   // rate: bytes a second
        le32(strl_a, 0);
        le32(strl_a, v.sound_samples);
        le32(strl_a, uint32_t(v.rate * 2));
        le32(strl_a, 0xFFFFFFFF);
        le32(strl_a, 2);
        le32(strl_a, 0);
        le32(strl_a, 0);
        fourcc(strl_a, "strf");
        le32(strl_a, 18);
        le16(strl_a, 1);                       // PCM
        le16(strl_a, 1);                       // mono
        le32(strl_a, uint32_t(v.rate));
        le32(strl_a, uint32_t(v.rate * 2));
        le16(strl_a, 2);
        le16(strl_a, 16);
        le16(strl_a, 0);
    }
    fourcc(hdrl, "avih");
    le32(hdrl, 56);
    le32(hdrl, v.usec_per_frame);
    le32(hdrl, 0);                           // max bytes a second
    le32(hdrl, 0);
    le32(hdrl, 0x10);                        // AVIF_HASINDEX
    le32(hdrl, uint32_t(v.frames));
    le32(hdrl, 0);
    le32(hdrl, v.rate ? 2 : 1);
    le32(hdrl, v.max_frame);
    le32(hdrl, uint32_t(v.w));
    le32(hdrl, uint32_t(v.h));
    for (int i = 0; i < 4; ++i) le32(hdrl, 0);
    for (auto* s : {&strl_v, &strl_a}) {
        if (s->empty()) continue;
        fourcc(hdrl, "LIST");
        le32(hdrl, uint32_t(s->size() + 4));
        fourcc(hdrl, "strl");
        hdrl.insert(hdrl.end(), s->begin(), s->end());
    }
    fourcc(o, "RIFF");
    le32(o, uint32_t(v.riff_size));
    fourcc(o, "AVI ");
    fourcc(o, "LIST");
    le32(o, uint32_t(hdrl.size() + 4));
    fourcc(o, "hdrl");
    o.insert(o.end(), hdrl.begin(), hdrl.end());
    fourcc(o, "LIST");
    le32(o, uint32_t(v.movi_size));
    fourcc(o, "movi");
    return o;
}

}  // namespace

AviWriter::~AviWriter() {
    if (f_) close(0);
}

bool AviWriter::open(const std::string& path, int w, int h, int sound_rate) {
    if (f_) return false;
    f_ = std::fopen(path.c_str(), "wb");
    if (!f_) return false;
    w_ = w;
    h_ = h;
    rate_ = sound_rate;
    frames_ = 0;
    sound_bytes_ = 0;
    max_frame_ = 0;
    index_.clear();
    failed_ = false;
    std::vector<uint8_t> hd = header({w, h, sound_rate, 0, 100000, 10, 1, 0, 0, 0, 4});
    failed_ = std::fwrite(hd.data(), 1, hd.size(), f_) != hd.size();
    pos_ = hd.size();
    movi_ = long(hd.size()) - 4;   // the 'movi' fourcc
    return !failed_;
}

bool AviWriter::chunk(const char* id, const uint8_t* data, size_t n) {
    if (!f_ || failed_) return false;
    Entry e;
    std::memcpy(e.id, id, 4);
    e.offset = uint32_t(pos_ - uint64_t(movi_));
    e.size = uint32_t(n);
    uint8_t hd[8];
    std::memcpy(hd, id, 4);
    for (int i = 0; i < 4; ++i) hd[4 + i] = uint8_t(n >> (8 * i));
    bool ok = std::fwrite(hd, 1, 8, f_) == 8 && std::fwrite(data, 1, n, f_) == n;
    if (ok && (n & 1)) ok = std::fputc(0, f_) != EOF;
    if (!ok) {
        failed_ = true;
        return false;
    }
    pos_ += 8 + n + (n & 1);
    index_.push_back(e);
    return true;
}

bool AviWriter::add_frame(const std::vector<uint8_t>& jpeg) {
    if (!chunk("00dc", jpeg.data(), jpeg.size())) return false;
    ++frames_;
    if (jpeg.size() > max_frame_) max_frame_ = uint32_t(jpeg.size());
    return true;
}

bool AviWriter::add_sound(const uint8_t* pcm, size_t bytes) {
    if (!rate_ || bytes == 0) return true;
    bytes &= ~size_t(1);
    if (!chunk("01wb", pcm, bytes)) return false;
    sound_bytes_ += bytes;
    return true;
}

bool AviWriter::close(double seconds) {
    if (!f_) return false;
    bool ok = !failed_;
    // idx1: every chunk, its offset from the 'movi' fourcc.
    std::vector<uint8_t> idx;
    fourcc(idx, "idx1");
    le32(idx, uint32_t(index_.size() * 16));
    for (const Entry& e : index_) {
        idx.insert(idx.end(), e.id, e.id + 4);
        le32(idx, 0x10);   // AVIIF_KEYFRAME: every MJPEG frame is one
        le32(idx, e.offset);
        le32(idx, e.size);
    }
    ok = ok && std::fwrite(idx.data(), 1, idx.size(), f_) == idx.size();
    uint64_t end = pos_ + idx.size();
    // The real rate, to the thousandth of a frame a second.
    double fps = seconds > 0.1 && frames_ > 0 ? frames_ / seconds : 10.0;
    if (fps < 1) fps = 1;
    if (fps > 60) fps = 60;
    HeaderValues v{w_, h_, rate_, frames_, uint32_t(1e6 / fps + 0.5), uint32_t(fps * 1000 + 0.5), 1000,
                   max_frame_, uint32_t(sound_bytes_ / 2), end - 8, pos_ - uint64_t(movi_)};
    std::vector<uint8_t> hd = header(v);
    ok = ok && std::fseek(f_, 0, SEEK_SET) == 0 && std::fwrite(hd.data(), 1, hd.size(), f_) == hd.size();
    ok = std::fclose(f_) == 0 && ok;
    f_ = nullptr;
    return ok;
}

bool avi_read(const std::string& path, AviInfo& out) {
    out = AviInfo{};
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    uint8_t hd[12];
    if (size < 12 || std::fread(hd, 1, 12, f) != 12 || std::memcmp(hd, "RIFF", 4) || std::memcmp(hd + 8, "AVI ", 4)) {
        std::fclose(f);
        return false;
    }
    char types[4][4] = {};   // fccType of each stream, in order
    int streams = 0;
    long movi = -1, movi_end = -1;
    std::vector<uint8_t> idx;
    long at = 12;
    // Top level: LIST hdrl, LIST movi, idx1 (anything else is skipped).
    while (at + 8 <= size) {
        std::fseek(f, at, SEEK_SET);
        if (std::fread(hd, 1, 12, f) < 8) break;
        uint32_t len = rd32(hd + 4);
        if (!std::memcmp(hd, "LIST", 4) && !std::memcmp(hd + 8, "hdrl", 4)) {
            std::vector<uint8_t> h(len >= 4 ? len - 4 : 0);
            if (std::fread(h.data(), 1, h.size(), f) != h.size()) break;
            // Walk avih and each strl's strh / strf, in order (stream numbers count up).
            std::function<void(size_t, size_t)> walk = [&](size_t p, size_t e) {
                while (p + 8 <= e) {
                    uint32_t l = rd32(&h[p + 4]);
                    if (p + 8 + l > e) break;
                    const uint8_t* b = &h[p + 8];
                    if (!std::memcmp(&h[p], "LIST", 4) && l >= 4) {
                        walk(p + 12, p + 8 + l);
                    } else if (!std::memcmp(&h[p], "avih", 4) && l >= 40) {
                        if (rd32(b) && out.fps == 0) out.fps = 1e6 / rd32(b);
                        out.w = int(rd32(b + 32));
                        out.h = int(rd32(b + 36));
                    } else if (!std::memcmp(&h[p], "strh", 4) && l >= 48 && streams < 4) {
                        std::memcpy(types[streams], b, 4);
                        if (!std::memcmp(b, "vids", 4) && rd32(b + 20) && rd32(b + 24))
                            out.fps = double(rd32(b + 24)) / rd32(b + 20);
                        ++streams;
                    } else if (!std::memcmp(&h[p], "strf", 4) && streams > 0 &&
                               !std::memcmp(types[streams - 1], "auds", 4) && l >= 16) {
                        if (rd16(b) == 1) {
                            out.sound_channels = rd16(b + 2);
                            out.sound_rate = int(rd32(b + 4));
                            out.sound_bits = rd16(b + 14);
                        }
                    }
                    p += 8 + l + (l & 1);
                }
            };
            walk(0, h.size());
        } else if (!std::memcmp(hd, "LIST", 4) && !std::memcmp(hd + 8, "movi", 4)) {
            movi = at + 8;
            movi_end = at + 8 + long(len);
        } else if (!std::memcmp(hd, "idx1", 4)) {
            idx.resize(len);
            std::fseek(f, at + 8, SEEK_SET);
            if (std::fread(idx.data(), 1, len, f) != len) idx.clear();
        }
        at += 8 + long(len) + long(len & 1);
    }
    auto stream_of = [&](const uint8_t* id) {
        if (id[0] < '0' || id[0] > '9' || id[1] < '0' || id[1] > '9') return -1;
        int s = (id[0] - '0') * 10 + (id[1] - '0');
        return s < streams ? s : -1;
    };
    auto add = [&](const uint8_t* id, uint32_t off, uint32_t len) {
        int s = stream_of(id);
        if (s < 0 || len == 0) return;
        if (!std::memcmp(types[s], "vids", 4)) out.frames.push_back({off, len});
        else if (!std::memcmp(types[s], "auds", 4)) out.sound.push_back({off, len});
    };
    if (movi >= 0 && idx.size() >= 16) {
        // Offsets count from the 'movi' fourcc, or (some writers) from the file's start.
        long base = rd32(&idx[8]) >= uint32_t(movi) ? 0 : movi;
        for (size_t i = 0; i + 16 <= idx.size(); i += 16) add(&idx[i], uint32_t(base + rd32(&idx[i + 8]) + 8), rd32(&idx[i + 12]));
    } else if (movi >= 0) {
        for (long p = movi + 4; p + 8 <= movi_end && p + 8 <= size;) {
            std::fseek(f, p, SEEK_SET);
            if (std::fread(hd, 1, 8, f) != 8) break;
            uint32_t l = rd32(hd + 4);
            if (!std::memcmp(hd, "LIST", 4)) {
                p += 12;   // a 'rec ' list: step inside
                continue;
            }
            add(hd, uint32_t(p + 8), l);
            p += 8 + long(l) + long(l & 1);
        }
    }
    std::fclose(f);
    for (auto& fr : out.frames)
        if (uint64_t(fr.first) + fr.second > uint64_t(size)) return false;
    if (out.fps <= 0) out.fps = 10;
    return !out.frames.empty() && out.w > 0 && out.h > 0;
}

bool avi_frame(const std::string& path, const AviInfo& info, size_t i, std::vector<uint8_t>& out) {
    if (i >= info.frames.size()) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.resize(info.frames[i].second);
    bool ok = std::fseek(f, long(info.frames[i].first), SEEK_SET) == 0 &&
              std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

bool avi_sound_to_wav(const std::string& path, const AviInfo& info, const std::string& wav) {
    if (info.sound.empty() || info.sound_rate <= 0 || info.sound_bits != 16 || info.sound_channels < 1) return false;
    FILE* in = std::fopen(path.c_str(), "rb");
    if (!in) return false;
    FILE* o = std::fopen(wav.c_str(), "wb");
    if (!o) {
        std::fclose(in);
        return false;
    }
    uint32_t total = 0;
    for (auto& s : info.sound) total += s.second;
    std::vector<uint8_t> h;
    fourcc(h, "RIFF");
    le32(h, 36 + total);
    fourcc(h, "WAVE");
    fourcc(h, "fmt ");
    le32(h, 16);
    le16(h, 1);
    le16(h, uint32_t(info.sound_channels));
    le32(h, uint32_t(info.sound_rate));
    le32(h, uint32_t(info.sound_rate * info.sound_channels * 2));
    le16(h, uint32_t(info.sound_channels * 2));
    le16(h, 16);
    fourcc(h, "data");
    le32(h, total);
    bool ok = std::fwrite(h.data(), 1, h.size(), o) == h.size();
    std::vector<uint8_t> buf;
    for (auto& s : info.sound) {
        buf.resize(s.second);
        ok = ok && std::fseek(in, long(s.first), SEEK_SET) == 0 && std::fread(buf.data(), 1, buf.size(), in) == buf.size() &&
             std::fwrite(buf.data(), 1, buf.size(), o) == buf.size();
    }
    std::fclose(in);
    ok = std::fclose(o) == 0 && ok;
    return ok;
}

}  // namespace zs::digicam
