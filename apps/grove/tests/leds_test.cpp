// Tests for the Grove app's LED effects and settings line (grove/leds.h):
// cmake ... && ctest, or run build/<dir>/leds_test.
#include <cstdio>
#include <string>
#include <vector>

#include "../leds.h"
#include "../ledd/smi_ws2812.h"

using namespace zs::leds;

static int fails = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            ++fails;                                                      \
        }                                                                 \
    } while (0)

int main() {
    // The settings line goes there and back.
    Settings s;
    s.effect = Effect::Rainbow;
    s.color = {1, 2, 255};
    s.brightness = 40;
    s.speed = 7;
    s.count = 20;
    Settings t;
    CHECK(apply_line(to_line(s), &t).empty());
    CHECK(t.effect == Effect::Rainbow && t.color == s.color && t.brightness == 40 && t.speed == 7 && t.count == 20);
    CHECK(to_line(s) == "effect=rainbow color=0102ff color2=0000ff brightness=40 speed=7 count=20");

    // Only the keys given change; a bad line changes nothing.
    CHECK(apply_line("speed=2", &t).empty() && t.speed == 2 && t.count == 20);
    CHECK(apply_line("colour=#00ff00", &t).empty() && t.color == (Rgb{0, 255, 0}));
    CHECK(!apply_line("speed=3 count=0", &t).empty() && t.speed == 2 && t.count == 20);
    CHECK(!apply_line("effect=disco", &t).empty());
    CHECK(!apply_line("brightness=101", &t).empty());
    CHECK(!apply_line("color=12345", &t).empty());
    CHECK(!apply_line("bogus=1", &t).empty());
    CHECK(!apply_line("speed", &t).empty());
    CHECK(apply_line("", &t).empty());

    // Pixels, one by one.
    CHECK(apply_line("effect=pixels count=4 pixels=ff0000,00ff00,0000ff", &t).empty());
    CHECK(t.pixels.size() == 3);
    std::vector<Rgb> px;
    t.brightness = 100;
    render(t, 0, &px);
    CHECK(px.size() == 4 && px[0] == (Rgb{255, 0, 0}) && px[2] == (Rgb{0, 0, 255}) && px[3] == Rgb{});
    CHECK(to_line(t).find("pixels=ff0000,00ff00,0000ff") != std::string::npos);
    CHECK(!apply_line("pixels=ff0000,zz", &t).empty());

    // Off is dark; Solid is the colour at the brightness.
    s = Settings{};
    s.count = 10;
    render(s, 1234, &px);
    CHECK(px.size() == 10);
    for (auto& p : px) CHECK(p == Rgb{});
    s.effect = Effect::Solid;
    s.color = {200, 100, 0};
    s.brightness = 50;
    render(s, 0, &px);
    for (auto& p : px) CHECK(p == (Rgb{100, 50, 0}));

    // The current budget holds a full-white strip down: 60 LEDs at full
    // white would be 3.6 A.
    s.color = {255, 255, 255};
    s.brightness = 100;
    s.count = 60;
    render(s, 0, &px, 500);
    float ma = 0;
    for (auto& p : px) ma += float(p.r + p.g + p.b) / 255.0f * 20.0f;
    CHECK(ma <= 505.0f && ma > 400.0f);

    // Animations move, and stay in range.
    s.color2 = {0, 0, 255};
    for (Effect e : {Effect::Breathe, Effect::Rainbow, Effect::Chase, Effect::Sparkle, Effect::Wipe,
                     Effect::Theater, Effect::Fire, Effect::Police}) {
        s.effect = e;
        s.count = 15;
        s.speed = 5;
        std::vector<Rgb> a, b;
        bool moved = false;
        render(s, 0, &a);
        for (uint32_t ms = 50; ms < 4000; ms += 50) {
            render(s, ms, &b);
            CHECK(b.size() == 15);
            if (b != a) moved = true;
        }
        CHECK(moved);
        CHECK(animated(e));
    }
    CHECK(!animated(Effect::Solid) && !animated(Effect::Off) && !animated(Effect::Gradient));

    // Every effect has a name that reads back.
    for (Effect e : kAllEffects) {
        Effect back = Effect::Off;
        CHECK(effect_from_name(effect_name(e), &back) && back == e);
    }

    // The second colour.
    CHECK(apply_line("color2=00ff80", &t).empty() && t.color2 == (Rgb{0, 255, 128}));
    CHECK(!apply_line("color2=xyz", &t).empty());

    // Gradient: the colour at one end, the second colour at the other.
    s = Settings{};
    s.effect = Effect::Gradient;
    s.color = {255, 0, 0};
    s.color2 = {0, 0, 255};
    s.brightness = 100;
    s.count = 5;
    render(s, 0, &px);
    CHECK(px[0] == (Rgb{255, 0, 0}) && px[4] == (Rgb{0, 0, 255}) && px[2] == (Rgb{128, 0, 128}));

    // Colour wipe: part way through the first pass, the start has the colour
    // and the rest the second colour.
    s.effect = Effect::Wipe;
    s.count = 10;
    s.speed = 5;
    render(s, 100, &px);   // 2 LEDs along
    CHECK(px[0] == (Rgb{255, 0, 0}) && px[2] == (Rgb{255, 0, 0}) && px[9] == (Rgb{0, 0, 255}));

    // Theatre chase: every third LED.
    s.effect = Effect::Theater;
    render(s, 0, &px);
    CHECK(px[0] == (Rgb{255, 0, 0}) && px[1] == Rgb{} && px[2] == Rgb{} && px[3] == (Rgb{255, 0, 0}));

    // Police lights: the colour on the first half, then the second colour on the other.
    s.effect = Effect::Police;
    render(s, 0, &px);
    CHECK(px[0] == (Rgb{255, 0, 0}) && px[9] == Rgb{});
    render(s, 410, &px);   // just past half of the 800 ms period
    CHECK(px[0] == Rgb{} && px[9] == (Rgb{0, 0, 255}));

    // Fire: warm, never blue-only, and not dark.
    s.effect = Effect::Fire;
    render(s, 1000, &px);
    for (auto& p : px) CHECK(p.r >= 80 && p.r >= p.g && p.r >= p.b);

    // Timers: durations, times of day, and their own line.
    int v = -2;
    CHECK(parse_duration("90s", &v) && v == 90);
    CHECK(parse_duration("15", &v) && v == 900);
    CHECK(parse_duration("2h", &v) && v == 7200);
    CHECK(parse_duration("off", &v) && v == 0);
    CHECK(!parse_duration("25h", &v) && !parse_duration("abc", &v) && !parse_duration("5x", &v));
    CHECK(parse_hhmm("7:05", &v) && v == 425 && hhmm(425) == "07:05");
    CHECK(parse_hhmm("off", &v) && v == -1);
    CHECK(!parse_hhmm("24:00", &v) && !parse_hhmm("12:60", &v) && !parse_hhmm("noon", &v));
    t = Settings{};
    CHECK(apply_line("timer=10m on_at=19:30 off_at=23:00", &t).empty());
    CHECK(t.timer == 600 && t.on_at == 19 * 60 + 30 && t.off_at == 23 * 60);
    CHECK(timers_line(t) == "timer=600s on_at=19:30 off_at=23:00");
    CHECK(to_line(t).find("timer") == std::string::npos);   // a look never carries the timers
    CHECK(!apply_line("on_at=25:00", &t).empty() && t.on_at == 19 * 60 + 30);

    // The colour wheel goes all the way round.
    CHECK(wheel(0) == (Rgb{255, 0, 0}));
    CHECK(wheel(85).g > 200 && wheel(170).b > 200);

    // The strip service's choice of DMA channel, on made-up registers.
    {
        using zs::ledd::choose_dma_channel;
        const uint32_t smi_d = 0x7e60000c, mask = 0x7f35;   // Linux: 0, 2, 4, 5, 8 to 14
        std::vector<uint32_t> r(15 * 0x40, 0);
        auto used = [&](int n, bool active, uint32_t dest) {
            r[size_t(n) * 0x40 + 0] = active ? 1 : 0;
            r[size_t(n) * 0x40 + 2] = 0x48;
            r[size_t(n) * 0x40 + 3] = 0xc0001000;
            r[size_t(n) * 0x40 + 4] = dest;
        };
        std::string busy;
        CHECK(choose_dma_channel(r.data(), mask, smi_d, &busy) == 14);   // all unused: the top one
        used(14, false, 0x7e204000);   // the screen's SPI used 14 and 13, and is on 13 now
        used(13, true, 0x7e204000);
        CHECK(choose_dma_channel(r.data(), mask, smi_d, &busy) == 12);
        used(10, false, smi_d);   // we had 10 before: that one again
        CHECK(choose_dma_channel(r.data(), mask, smi_d, &busy) == 10);
        used(10, true, smi_d);   // ...unless it is running for someone now
        CHECK(choose_dma_channel(r.data(), mask, smi_d, &busy) == 12);
        for (int n : {0, 2, 4, 5, 8, 9, 10, 11, 12}) used(n, n == 9, 0x7e203000);
        busy.clear();
        CHECK(choose_dma_channel(r.data(), mask, smi_d, &busy) == -1);   // 1, 3, 6, 7: the firmware's
        CHECK(busy == "13,9");
    }

    if (fails) {
        std::printf("%d failures\n", fails);
        return 1;
    }
    std::printf("ok   leds_test\n");
    return 0;
}
