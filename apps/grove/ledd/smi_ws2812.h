// WS2812 / SK6812 ("NeoPixel") output on the Grove port through the
// BCM2837's SMI parallel bus and DMA (apps/grove/README.md, "How it works").
//
// The Grove port's pins are GPIO 14 and 15 (in its default UART mode). The
// usual Raspberry Pi NeoPixel library needs a PWM, PCM or SPI pin, and none
// of those reach the port. But GPIO 14 and 15 are also SMI data lines SD6
// and SD7 (ALT1), and SMI clocks bytes out at a fixed rate from DMA, so the
// timing is exact whatever Linux is doing: each LED bit is four SMI cycles of
// 312.5 ns, high-low-low-low for a 0 and high-high-low-low for a 1.
//
// Needs root: it maps the SMI, DMA, clock and GPIO registers through
// /dev/mem and takes uncached memory from the VideoCore through /dev/vcio.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zs::ledd {

// Which DMA channel to use, from the DMA registers (`regs`: the 4 KB page,
// channel n at word n * 0x40: CS, CONBLK_AD, TI, SOURCE_AD, DEST_AD, ...),
// the channels Linux may hand out (`kernel_mask`; the rest are the
// firmware's) and our SMI data register's bus address. From 14 down: first
// an idle channel we used last (its destination is ours), then an idle one
// nobody has used since boot (TI and both addresses still 0). -1 if none;
// `busy` then lists the channels that were running.
inline int choose_dma_channel(const uint32_t* regs, uint32_t kernel_mask, uint32_t smi_d, std::string* busy) {
    for (int pass = 0; pass < 2; ++pass) {
        for (int n = 14; n >= 0; --n) {
            if (!(kernel_mask & (1u << n))) continue;
            const uint32_t* c = regs + n * 0x40;
            bool idle = !(c[0] & 1u);
            bool ours = c[4] == smi_d;
            bool untouched = c[2] == 0 && c[3] == 0 && c[4] == 0;
            if (idle && (pass == 0 ? ours : untouched)) return n;
            if (pass == 1 && !idle && busy) *busy += (busy->empty() ? "" : ",") + std::to_string(n);
        }
    }
    return -1;
}

struct SmiOptions {
    std::vector<int> pins{14, 15};   // GPIO 14 and/or 15: both by default, so either Grove signal wire works
    int dma_channel = -1;            // -1: pick a free one (pick_channel); else that one
    int max_leds = 144;
};

class SmiStrip {
public:
    SmiStrip() = default;
    ~SmiStrip() { close(); }
    SmiStrip(const SmiStrip&) = delete;
    SmiStrip& operator=(const SmiStrip&) = delete;

    // Map the registers, take the pins and the DMA memory. False with
    // error() set if something is missing (not a Raspberry Pi, not root).
    bool open(const SmiOptions& o);
    bool is_open() const { return open_; }
    // Send GRB bytes, three per LED, and wait for them to go out (under 5 ms
    // for 144 LEDs). False with error() set if the transfer didn't finish.
    bool show(const std::vector<uint8_t>& grb);
    // Give the pins back to the UART (as they were before open), free the
    // memory and stop the bus.
    void close();
    const std::string& error() const { return error_; }
    int dma_channel() const { return chan_; }

private:
    bool fail(const std::string& e);
    bool alloc_vc(size_t size);
    void free_vc();
    bool setup_clock();
    bool pick_channel();
    int chan_ = -1;   // the DMA channel in use

    bool open_ = false;
    std::string error_;
    SmiOptions opt_;
    int mem_fd_ = -1, mbox_fd_ = -1;
    volatile uint32_t *gpio_ = nullptr, *smi_ = nullptr, *clk_ = nullptr, *dma_ = nullptr;
    uint32_t saved_fsel_[2] = {0, 0};   // GPIO 14, 15 functions before we took them
    // VideoCore memory: one DMA control block, then the bytes to send.
    uint32_t vc_handle_ = 0, vc_bus_ = 0;
    size_t vc_size_ = 0;
    void* vc_virt_ = nullptr;
    std::vector<uint8_t> frame_;   // the next frame, built here and copied in by words
};

}  // namespace zs::ledd
