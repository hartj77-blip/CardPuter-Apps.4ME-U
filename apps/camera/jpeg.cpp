// DigiCam's JPEG encoder and decoder (jpeg.h). Written for this app from the
// JPEG standard, ITU-T T.81: the example quantisation and Huffman tables of
// its Annex K, and the AAN fast forward DCT (Arai, Agui and Nakajima, 1988)
// in the floating-point form the Independent JPEG Group's jfdctflt.c uses.
#include "apps/camera/jpeg.h"

#include <cmath>
#include <cstring>

namespace zs::digicam {
namespace {

// Natural (row by row) index of the k-th coefficient in zigzag order.
constexpr uint8_t kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,
                                 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
                                 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
                                 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// T.81 Annex K.1, natural order.
constexpr uint8_t kLumaQ[64] = {16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,
                                14, 13, 16, 24, 40,  57,  69,  56,  14, 17, 22, 29, 51,  87,  80,  62,
                                18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,
                                49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
constexpr uint8_t kChromaQ[64] = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99,
                                  24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
                                  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
                                  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

// T.81 Annex K.3: code counts for lengths 1..16, then the symbols.
constexpr uint8_t kDcLumaBits[16] = {0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0};
constexpr uint8_t kDcChromaBits[16] = {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0};
constexpr uint8_t kDcVals[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
constexpr uint8_t kAcLumaBits[16] = {0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d};
constexpr uint8_t kAcLumaVals[162] = {
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71,
    0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72,
    0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
    0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83,
    0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
    0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3,
    0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
    0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
constexpr uint8_t kAcChromaBits[16] = {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77};
constexpr uint8_t kAcChromaVals[162] = {
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22,
    0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1,
    0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36,
    0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
    0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a,
    0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a,
    0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba,
    0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
    0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};

inline int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// ---- Encoder -------------------------------------------------------------

struct HuffCodes {
    uint16_t code[256] = {};
    uint8_t size[256] = {};
};

HuffCodes make_codes(const uint8_t* bits, const uint8_t* vals) {
    HuffCodes h;
    int code = 0, k = 0;
    for (int len = 1; len <= 16; ++len) {
        for (int i = 0; i < bits[len - 1]; ++i, ++k) {
            h.code[vals[k]] = uint16_t(code++);
            h.size[vals[k]] = uint8_t(len);
        }
        code <<= 1;
    }
    return h;
}

class BitWriter {
public:
    explicit BitWriter(std::vector<uint8_t>& out) : out_(out) {}
    void put(uint32_t bits, int n) {
        acc_ = (acc_ << n) | (bits & ((1u << n) - 1));
        n_ += n;
        while (n_ >= 8) {
            uint8_t b = uint8_t(acc_ >> (n_ - 8));
            out_.push_back(b);
            if (b == 0xFF) out_.push_back(0);   // stuffing
            n_ -= 8;
        }
    }
    void flush() {
        if (n_ > 0) put(0x7F, 8 - n_);   // pad with 1s
    }

private:
    std::vector<uint8_t>& out_;
    uint32_t acc_ = 0;
    int n_ = 0;
};

void put16(std::vector<uint8_t>& o, int v) {
    o.push_back(uint8_t(v >> 8));
    o.push_back(uint8_t(v));
}

// AAN forward DCT, in place, rows then columns. The output is scaled by
// the AAN factors: the quantiser divides them out (fdct_divisors).
void fdct(float* d) {
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 8; ++i) {
            float* p = pass == 0 ? d + i * 8 : d + i;
            int s = pass == 0 ? 1 : 8;
            float t0 = p[0] + p[7 * s], t7 = p[0] - p[7 * s];
            float t1 = p[s] + p[6 * s], t6 = p[s] - p[6 * s];
            float t2 = p[2 * s] + p[5 * s], t5 = p[2 * s] - p[5 * s];
            float t3 = p[3 * s] + p[4 * s], t4 = p[3 * s] - p[4 * s];
            float t10 = t0 + t3, t13 = t0 - t3, t11 = t1 + t2, t12 = t1 - t2;
            p[0] = t10 + t11;
            p[4 * s] = t10 - t11;
            float z1 = (t12 + t13) * 0.707106781f;
            p[2 * s] = t13 + z1;
            p[6 * s] = t13 - z1;
            t10 = t4 + t5;
            t11 = t5 + t6;
            t12 = t6 + t7;
            float z5 = (t10 - t12) * 0.382683433f;
            float z2 = 0.541196100f * t10 + z5;
            float z4 = 1.306562965f * t12 + z5;
            float z3 = t11 * 0.707106781f;
            float z11 = t7 + z3, z13 = t7 - z3;
            p[5 * s] = z13 + z2;
            p[3 * s] = z13 - z2;
            p[s] = z11 + z4;
            p[7 * s] = z11 - z4;
        }
    }
}

void scaled_table(const uint8_t* base, int quality, uint8_t* out) {
    quality = quality < 1 ? 1 : quality > 100 ? 100 : quality;
    int scale = quality < 50 ? 5000 / quality : 200 - quality * 2;   // the IJG scaling
    for (int i = 0; i < 64; ++i) {
        int q = (base[i] * scale + 50) / 100;
        out[i] = uint8_t(q < 1 ? 1 : q > 255 ? 255 : q);
    }
}

void fdct_divisors(const uint8_t* q, float* out) {
    static const float aan[8] = {1.0f, 1.387039845f, 1.306562965f, 1.175875602f,
                                 1.0f, 0.785694958f, 0.541196100f, 0.275899379f};
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c) out[r * 8 + c] = 1.0f / (float(q[r * 8 + c]) * aan[r] * aan[c] * 8.0f);
}

int bit_length(int v) {
    v = v < 0 ? -v : v;
    int n = 0;
    while (v) {
        ++n;
        v >>= 1;
    }
    return n;
}

void encode_block(BitWriter& bw, float* blk, const float* div, int& pred, const HuffCodes& dc, const HuffCodes& ac) {
    fdct(blk);
    int q[64];
    for (int k = 0; k < 64; ++k) {
        float v = blk[kZigzag[k]] * div[kZigzag[k]];
        int iv = int(v < 0 ? v - 0.5f : v + 0.5f);
        q[k] = iv < -1023 ? -1023 : iv > 1023 ? 1023 : iv;   // baseline's range
    }
    int diff = q[0] - pred;
    pred = q[0];
    int n = bit_length(diff);
    bw.put(dc.code[n], dc.size[n]);
    if (n) bw.put(uint32_t(diff < 0 ? diff - 1 : diff), n);
    int run = 0;
    for (int k = 1; k < 64; ++k) {
        if (q[k] == 0) {
            ++run;
            continue;
        }
        while (run > 15) {
            bw.put(ac.code[0xF0], ac.size[0xF0]);
            run -= 16;
        }
        int s = bit_length(q[k]);
        int sym = (run << 4) | s;
        bw.put(ac.code[sym], ac.size[sym]);
        bw.put(uint32_t(q[k] < 0 ? q[k] - 1 : q[k]), s);
        run = 0;
    }
    if (run) bw.put(ac.code[0x00], ac.size[0x00]);
}

void write_dht(std::vector<uint8_t>& o, int cls_id, const uint8_t* bits, const uint8_t* vals) {
    int n = 0;
    for (int i = 0; i < 16; ++i) n += bits[i];
    o.push_back(0xFF);
    o.push_back(0xC4);
    put16(o, 2 + 1 + 16 + n);
    o.push_back(uint8_t(cls_id));
    o.insert(o.end(), bits, bits + 16);
    o.insert(o.end(), vals, vals + n);
}

// ---- Decoder -------------------------------------------------------------

struct Huff {
    bool ok = false;
    uint8_t fast_len[512] = {};   // 9-bit lookup: length 0 = longer code
    uint8_t fast_val[512] = {};
    int maxcode[18] = {};
    int valptr[17] = {}, mincode[17] = {};
    uint8_t vals[256] = {};
};

bool build_huff(Huff& h, const uint8_t* bits, const uint8_t* vals, int nvals) {
    h = Huff{};
    if (nvals > 256) return false;
    std::memcpy(h.vals, vals, size_t(nvals));
    int code = 0, k = 0;
    for (int len = 1; len <= 16; ++len) {
        h.valptr[len] = k;
        h.mincode[len] = code;
        for (int i = 0; i < bits[len - 1]; ++i, ++k, ++code) {
            if (len <= 9) {
                int first = code << (9 - len), count = 1 << (9 - len);
                for (int j = 0; j < count; ++j) {
                    h.fast_len[first + j] = uint8_t(len);
                    h.fast_val[first + j] = vals[k];
                }
            }
        }
        h.maxcode[len] = bits[len - 1] ? code - 1 : -1;
        if (code > (1 << len)) return false;   // not a prefix code
        code <<= 1;
    }
    h.maxcode[17] = 0x7fffffff;
    h.ok = true;
    return true;
}

struct BitReader {
    const uint8_t* p;
    const uint8_t* end;
    uint32_t acc = 0;
    int n = 0;
    bool marker = false;

    void fill() {
        while (n <= 24) {
            uint32_t b = 0;
            if (!marker && p < end) {
                b = *p;
                if (b == 0xFF) {
                    uint8_t nx = p + 1 < end ? p[1] : 0xD9;
                    if (nx == 0) {
                        p += 2;
                    } else {
                        marker = true;   // stays on the FF; zeros from here
                        b = 0;
                    }
                } else {
                    ++p;
                }
            }
            acc |= b << (24 - n);
            n += 8;
        }
    }
    uint32_t get(int k) {
        if (k == 0) return 0;
        fill();
        uint32_t v = acc >> (32 - k);
        acc <<= k;
        n -= k;
        return v;
    }
    int extend(int s) {
        if (s == 0) return 0;
        int v = int(get(s));
        return v < (1 << (s - 1)) ? v - (1 << s) + 1 : v;
    }
    int decode(const Huff& h) {
        fill();
        uint32_t look = acc >> 23;
        if (int len = h.fast_len[look]) {
            acc <<= len;
            n -= len;
            return h.fast_val[look];
        }
        int code = 0;
        for (int len = 1; len <= 16; ++len) {
            code = (code << 1) | int(get(1));
            if (code <= h.maxcode[len]) return h.vals[h.valptr[len] + code - h.mincode[len]];
        }
        return -1;   // corrupt
    }
    // After a restart interval: drop to the byte, then step over RSTn.
    void restart() {
        acc = 0;
        n = 0;
        marker = false;
        while (p + 1 < end && !(p[0] == 0xFF && p[1] >= 0xD0 && p[1] <= 0xD7)) ++p;
        if (p + 1 < end) p += 2;
    }
};

struct Comp {
    int id = 0, h = 1, v = 1, tq = 0, td = 0, ta = 0;
    int pw = 0, ph = 0;   // plane size, already scaled
    std::vector<uint8_t> plane;
    int pred = 0;
};

// cos table for the inverse DCT: kIdct[x][u] = C(u)/2 * cos((2x+1) u pi / 16).
struct IdctTable {
    float t[8][8];
    IdctTable() {
        for (int x = 0; x < 8; ++x)
            for (int u = 0; u < 8; ++u)
                t[x][u] = float((u == 0 ? std::sqrt(0.5) : 1.0) * 0.5 * std::cos((2 * x + 1) * u * M_PI / 16));
    }
};

// coef in natural order, dequantised. Writes bs x bs pixels (bs = 8/scale).
void idct_block(const int* coef, int scale, uint8_t* out, int stride) {
    int bs = 8 / scale;
    bool flat = true;
    for (int i = 1; i < 64 && flat; ++i) flat = coef[i] == 0;
    if (flat || scale == 8) {
        uint8_t v = uint8_t(clamp255(int(std::lround(coef[0] / 8.0)) + 128));
        for (int y = 0; y < bs; ++y) std::memset(out + y * stride, v, size_t(bs));
        return;
    }
    static const IdctTable tab;
    float tmp[64], px[64];
    for (int r = 0; r < 8; ++r)   // rows: over u
        for (int x = 0; x < 8; ++x) {
            float s = 0;
            for (int u = 0; u < 8; ++u) s += tab.t[x][u] * float(coef[r * 8 + u]);
            tmp[r * 8 + x] = s;
        }
    for (int x = 0; x < 8; ++x)   // columns: over v
        for (int y = 0; y < 8; ++y) {
            float s = 0;
            for (int v = 0; v < 8; ++v) s += tab.t[y][v] * tmp[v * 8 + x];
            px[y * 8 + x] = s + 128.0f;
        }
    for (int y = 0; y < bs; ++y)
        for (int x = 0; x < bs; ++x) {
            float s = 0;
            for (int dy = 0; dy < scale; ++dy)
                for (int dx = 0; dx < scale; ++dx) s += px[(y * scale + dy) * 8 + x * scale + dx];
            out[y * stride + x] = uint8_t(clamp255(int(std::lround(s / float(scale * scale)))));
        }
}

struct Frame {
    int w = 0, h = 0, ncomp = 0, hmax = 1, vmax = 1;
    Comp comp[3];
};

// Walks the markers up to the first scan. sos points just past the SOS header.
bool parse(const uint8_t* d, size_t n, Frame& f, uint16_t (*qt)[64], Huff* dc, Huff* ac, int& dri,
           const uint8_t** sos) {
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return false;
    size_t i = 2;
    bool have_frame = false;
    while (i + 4 <= n) {
        if (d[i] != 0xFF) return false;
        uint8_t m = d[i + 1];
        if (m == 0xFF) {   // fill byte
            ++i;
            continue;
        }
        size_t len = size_t(d[i + 2]) << 8 | d[i + 3];
        const uint8_t* s = d + i + 4;
        if (len < 2 || i + 2 + len > n) return false;
        size_t body = len - 2;
        if (m == 0xC0 || m == 0xC1) {
            if (body < 6 || s[0] != 8) return false;
            f.h = s[1] << 8 | s[2];
            f.w = s[3] << 8 | s[4];
            f.ncomp = s[5];
            if (f.w <= 0 || f.h <= 0 || (f.ncomp != 1 && f.ncomp != 3) || body < size_t(6 + 3 * f.ncomp))
                return false;
            for (int c = 0; c < f.ncomp; ++c) {
                f.comp[c].id = s[6 + c * 3];
                f.comp[c].h = s[7 + c * 3] >> 4;
                f.comp[c].v = s[7 + c * 3] & 15;
                f.comp[c].tq = s[8 + c * 3] & 3;
                if (f.comp[c].h < 1 || f.comp[c].h > 4 || f.comp[c].v < 1 || f.comp[c].v > 4) return false;
            }
            if (f.ncomp == 1) f.comp[0].h = f.comp[0].v = 1;
            have_frame = true;
        } else if ((m >= 0xC2 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC)) {
            return false;   // progressive, lossless or arithmetic
        } else if (m == 0xDB) {
            size_t k = 0;
            while (k < body) {
                int pq = s[k] >> 4, tq = s[k] & 3;
                ++k;
                size_t need = pq ? 128 : 64;
                if (k + need > body) return false;
                for (int j = 0; j < 64; ++j) qt[tq][j] = pq ? uint16_t(s[k + j * 2] << 8 | s[k + j * 2 + 1]) : s[k + j];
                k += need;
            }
        } else if (m == 0xC4) {
            size_t k = 0;
            while (k + 17 <= body) {
                int tc = s[k] >> 4, th = s[k] & 3;
                const uint8_t* bits = s + k + 1;
                int count = 0;
                for (int j = 0; j < 16; ++j) count += bits[j];
                if (k + 17 + size_t(count) > body || tc > 1) return false;
                if (!build_huff(tc ? ac[th] : dc[th], bits, s + k + 17, count)) return false;
                k += 17 + size_t(count);
            }
        } else if (m == 0xDD) {
            if (body < 2) return false;
            dri = s[0] << 8 | s[1];
        } else if (m == 0xDA) {
            if (!have_frame || body < 1) return false;
            int ns = s[0];
            if (ns != f.ncomp || body < size_t(1 + ns * 2 + 3)) return false;   // one interleaved scan only
            for (int j = 0; j < ns; ++j) {
                int cid = s[1 + j * 2], tables = s[2 + j * 2];
                bool found = false;
                for (int c = 0; c < f.ncomp; ++c)
                    if (f.comp[c].id == cid) {
                        f.comp[c].td = tables >> 4 & 3;
                        f.comp[c].ta = tables & 3;
                        found = true;
                    }
                if (!found) return false;
            }
            *sos = s + body;
            return true;
        } else if (m == 0xD9) {
            return false;
        }
        i += 2 + len;
    }
    return false;
}

}  // namespace

std::vector<uint8_t> jpeg_encode(const uint8_t* rgb, int w, int h, int quality, const std::vector<uint8_t>& app1) {
    std::vector<uint8_t> o;
    o.reserve(size_t(w) * h / 4 + 1024);
    o.push_back(0xFF);
    o.push_back(0xD8);
    if (!app1.empty()) {
        o.push_back(0xFF);
        o.push_back(0xE1);
        put16(o, int(app1.size()) + 2);
        o.insert(o.end(), app1.begin(), app1.end());
    } else {
        static const uint8_t jfif[] = {0xFF, 0xE0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0};
        o.insert(o.end(), jfif, jfif + sizeof jfif);
    }
    uint8_t ql[64], qc[64];
    scaled_table(kLumaQ, quality, ql);
    scaled_table(kChromaQ, quality, qc);
    for (int t = 0; t < 2; ++t) {
        o.push_back(0xFF);
        o.push_back(0xDB);
        put16(o, 67);
        o.push_back(uint8_t(t));
        for (int k = 0; k < 64; ++k) o.push_back((t ? qc : ql)[kZigzag[k]]);
    }
    // SOF0: 3 components, Y at 2x2, Cb and Cr at 1x1.
    static const uint8_t sof_tail[] = {3, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1};
    o.push_back(0xFF);
    o.push_back(0xC0);
    put16(o, 17);
    o.push_back(8);
    put16(o, h);
    put16(o, w);
    o.insert(o.end(), sof_tail, sof_tail + sizeof sof_tail);
    write_dht(o, 0x00, kDcLumaBits, kDcVals);
    write_dht(o, 0x10, kAcLumaBits, kAcLumaVals);
    write_dht(o, 0x01, kDcChromaBits, kDcVals);
    write_dht(o, 0x11, kAcChromaBits, kAcChromaVals);
    static const uint8_t sos[] = {0xFF, 0xDA, 0, 12, 3, 1, 0x00, 2, 0x11, 3, 0x11, 0, 63, 0};
    o.insert(o.end(), sos, sos + sizeof sos);

    static const HuffCodes dcl = make_codes(kDcLumaBits, kDcVals), acl = make_codes(kAcLumaBits, kAcLumaVals);
    static const HuffCodes dcc = make_codes(kDcChromaBits, kDcVals), acc = make_codes(kAcChromaBits, kAcChromaVals);
    float dl[64], dc[64];
    fdct_divisors(ql, dl);
    fdct_divisors(qc, dc);

    BitWriter bw(o);
    int py = 0, pcb = 0, pcr = 0;
    float Y[256], Cb[256], Cr[256], blk[64];
    for (int my = 0; my < h; my += 16) {
        for (int mx = 0; mx < w; mx += 16) {
            for (int y = 0; y < 16; ++y) {
                int sy = my + y < h ? my + y : h - 1;
                const uint8_t* row = rgb + size_t(sy) * w * 3;
                for (int x = 0; x < 16; ++x) {
                    int sx = mx + x < w ? mx + x : w - 1;
                    float r = row[sx * 3], g = row[sx * 3 + 1], b = row[sx * 3 + 2];
                    Y[y * 16 + x] = 0.299f * r + 0.587f * g + 0.114f * b - 128.0f;
                    Cb[y * 16 + x] = -0.168736f * r - 0.331264f * g + 0.5f * b;
                    Cr[y * 16 + x] = 0.5f * r - 0.418688f * g - 0.081312f * b;
                }
            }
            for (int by = 0; by < 2; ++by)
                for (int bx = 0; bx < 2; ++bx) {
                    for (int y = 0; y < 8; ++y)
                        for (int x = 0; x < 8; ++x) blk[y * 8 + x] = Y[(by * 8 + y) * 16 + bx * 8 + x];
                    encode_block(bw, blk, dl, py, dcl, acl);
                }
            for (int pass = 0; pass < 2; ++pass) {
                const float* src = pass ? Cr : Cb;
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x) {
                        const float* p = src + (y * 2) * 16 + x * 2;
                        blk[y * 8 + x] = (p[0] + p[1] + p[16] + p[17]) * 0.25f;
                    }
                encode_block(bw, blk, dc, pass ? pcr : pcb, dcc, acc);
            }
        }
    }
    bw.flush();
    o.push_back(0xFF);
    o.push_back(0xD9);
    return o;
}

std::vector<uint8_t> exif_block(const std::string& make, const std::string& model, const std::string& when, int w,
                                int h) {
    // Little-endian TIFF: IFD0 (Make, Model, Orientation, DateTime, the Exif
    // IFD), then the Exif IFD (version, DateTimeOriginal, pixel size), then
    // the strings they point to.
    std::vector<uint8_t> t;
    auto u16 = [&](size_t at, int v) {
        t[at] = uint8_t(v);
        t[at + 1] = uint8_t(v >> 8);
    };
    auto u32 = [&](size_t at, uint32_t v) {
        for (int i = 0; i < 4; ++i) t[at + i] = uint8_t(v >> (8 * i));
    };
    std::string mk = make + '\0', md = model + '\0', dt = when.substr(0, 19) + '\0';
    while (dt.size() < 20) dt.insert(dt.end() - 1, ' ');
    const int n0 = 5, n1 = 4;
    size_t ifd0 = 8, ifd1 = ifd0 + 2 + n0 * 12 + 4, data = ifd1 + 2 + n1 * 12 + 4;
    size_t at_make = data, at_model = at_make + mk.size(), at_dt = at_model + md.size(), at_dto = at_dt + dt.size();
    t.assign(at_dto + dt.size(), 0);
    t[0] = 'I';
    t[1] = 'I';
    u16(2, 42);
    u32(4, uint32_t(ifd0));
    auto entry = [&](size_t at, int tag, int type, uint32_t count, uint32_t value) {
        u16(at, tag);
        u16(at + 2, type);
        u32(at + 4, count);
        u32(at + 8, value);
    };
    u16(ifd0, n0);
    entry(ifd0 + 2, 0x010F, 2, uint32_t(mk.size()), uint32_t(at_make));
    entry(ifd0 + 14, 0x0110, 2, uint32_t(md.size()), uint32_t(at_model));
    entry(ifd0 + 26, 0x0112, 3, 1, 1);
    entry(ifd0 + 38, 0x0132, 2, 20, uint32_t(at_dt));
    entry(ifd0 + 50, 0x8769, 4, 1, uint32_t(ifd1));
    u32(ifd0 + 2 + n0 * 12, 0);
    u16(ifd1, n1);
    entry(ifd1 + 2, 0x9000, 7, 4, 0);
    std::memcpy(&t[ifd1 + 2 + 8], "0230", 4);
    entry(ifd1 + 14, 0x9003, 2, 20, uint32_t(at_dto));
    entry(ifd1 + 26, 0xA002, 4, 1, uint32_t(w));
    entry(ifd1 + 38, 0xA003, 4, 1, uint32_t(h));
    u32(ifd1 + 2 + n1 * 12, 0);
    std::memcpy(&t[at_make], mk.data(), mk.size());
    std::memcpy(&t[at_model], md.data(), md.size());
    std::memcpy(&t[at_dt], dt.data(), dt.size());
    std::memcpy(&t[at_dto], dt.data(), dt.size());
    std::vector<uint8_t> out = {'E', 'x', 'i', 'f', 0, 0};
    out.insert(out.end(), t.begin(), t.end());
    return out;
}

bool jpeg_size(const uint8_t* data, size_t n, int& w, int& h) {
    Frame f;
    uint16_t qt[4][64];
    std::vector<Huff> tables(8);   // only the size is wanted
    int dri = 0;
    const uint8_t* sos = nullptr;
    if (!parse(data, n, f, qt, tables.data(), tables.data() + 4, dri, &sos)) return false;
    w = f.w;
    h = f.h;
    return true;
}

bool jpeg_decode(const uint8_t* data, size_t n, int min_w, int min_h, Rgb& out) {
    Frame f;
    uint16_t qt[4][64] = {};
    std::vector<Huff> tables(8);
    Huff* dc = tables.data();
    Huff* ac = tables.data() + 4;
    int dri = 0;
    const uint8_t* sos = nullptr;
    if (!parse(data, n, f, qt, dc, ac, dri, &sos)) return false;

    int scale = 1;
    while ((min_w > 0 || min_h > 0) && scale < 8 && (f.w / (scale * 2)) >= min_w && (f.h / (scale * 2)) >= min_h) scale *= 2;
    const int bs = 8 / scale;

    for (int c = 0; c < f.ncomp; ++c) {
        f.hmax = f.comp[c].h > f.hmax ? f.comp[c].h : f.hmax;
        f.vmax = f.comp[c].v > f.vmax ? f.comp[c].v : f.vmax;
    }
    int mcuw = 8 * f.hmax, mcuh = 8 * f.vmax;
    int mcux = (f.w + mcuw - 1) / mcuw, mcuy = (f.h + mcuh - 1) / mcuh;
    for (int c = 0; c < f.ncomp; ++c) {
        Comp& cp = f.comp[c];
        if (!dc[cp.td].ok || !ac[cp.ta].ok) return false;
        cp.pw = mcux * cp.h * bs;
        cp.ph = mcuy * cp.v * bs;
        cp.plane.assign(size_t(cp.pw) * cp.ph, 128);
    }

    BitReader br{sos, data + n};
    int coef[64];
    int mcus = 0;
    for (int my = 0; my < mcuy; ++my) {
        for (int mx = 0; mx < mcux; ++mx) {
            if (dri && mcus && mcus % dri == 0) {
                br.restart();
                for (int c = 0; c < f.ncomp; ++c) f.comp[c].pred = 0;
            }
            ++mcus;
            for (int c = 0; c < f.ncomp; ++c) {
                Comp& cp = f.comp[c];
                const uint16_t* q = qt[cp.tq];
                for (int by = 0; by < cp.v; ++by)
                    for (int bx = 0; bx < cp.h; ++bx) {
                        std::memset(coef, 0, sizeof coef);
                        int s = br.decode(dc[cp.td]);
                        if (s < 0 || s > 11) return false;
                        cp.pred += br.extend(s);
                        coef[0] = cp.pred * q[0];
                        for (int k = 1; k < 64;) {
                            int rs = br.decode(ac[cp.ta]);
                            if (rs < 0) return false;
                            int r = rs >> 4, sz = rs & 15;
                            if (sz == 0) {
                                if (r != 15) break;   // EOB
                                k += 16;
                                continue;
                            }
                            k += r;
                            if (k > 63) return false;
                            int v = br.extend(sz);
                            if (scale < 8) coef[kZigzag[k]] = v * q[k];
                            ++k;
                        }
                        int px = (mx * cp.h + bx) * bs, py = (my * cp.v + by) * bs;
                        idct_block(coef, scale, &cp.plane[size_t(py) * cp.pw + px], cp.pw);
                    }
            }
        }
    }

    out.w = (f.w + scale - 1) / scale;
    out.h = (f.h + scale - 1) / scale;
    out.px.resize(size_t(out.w) * out.h * 3);
    for (int y = 0; y < out.h; ++y) {
        uint8_t* o = &out.px[size_t(y) * out.w * 3];
        if (f.ncomp == 1) {
            const uint8_t* row = &f.comp[0].plane[size_t(y) * f.comp[0].pw];
            for (int x = 0; x < out.w; ++x) o[x * 3] = o[x * 3 + 1] = o[x * 3 + 2] = row[x];
            continue;
        }
        const Comp &c0 = f.comp[0], &c1 = f.comp[1], &c2 = f.comp[2];
        const uint8_t* r0 = &c0.plane[size_t(y * c0.v / f.vmax) * c0.pw];
        const uint8_t* r1 = &c1.plane[size_t(y * c1.v / f.vmax) * c1.pw];
        const uint8_t* r2 = &c2.plane[size_t(y * c2.v / f.vmax) * c2.pw];
        for (int x = 0; x < out.w; ++x) {
            int Y = r0[x * c0.h / f.hmax] << 16;
            int cb = r1[x * c1.h / f.hmax] - 128, cr = r2[x * c2.h / f.hmax] - 128;
            o[x * 3] = uint8_t(clamp255((Y + 91881 * cr + 32768) >> 16));
            o[x * 3 + 1] = uint8_t(clamp255((Y - 22554 * cb - 46802 * cr + 32768) >> 16));
            o[x * 3 + 2] = uint8_t(clamp255((Y + 116130 * cb + 32768) >> 16));
        }
    }
    return true;
}

}  // namespace zs::digicam
