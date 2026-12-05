// Tests for the Grove controls' settings line, keys, wheel and buttons
// (grove/controls.h): cmake ... && ctest, or run build/<dir>/controls_test.
#include <cstdio>
#include <string>

#include "../controls.h"

using namespace zs::controls;

static int fails = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            ++fails;                                                      \
        }                                                                 \
    } while (0)

// Feed a level for ms milliseconds, a reading every 5 ms; the last event.
static Button::Event hold(Button& b, bool level, uint32_t* t, uint32_t ms) {
    Button::Event last = Button::Event::None;
    for (uint32_t end = *t + ms; *t < end; *t += 5) {
        Button::Event e = b.feed(level, *t);
        if (e != Button::Event::None) last = e;
    }
    return last;
}

int main() {
    // The settings line: defaults, there and back, a bad line changes nothing.
    Settings s;
    CHECK(to_line(s) ==
          "scroll=off scroll_port=cap wheel=updown flip=off push=enter light=battery buttons=off red=esc blue=space");
    CHECK(apply_line("scroll=on wheel=volume blue=tab scroll_port=grove light=off", &s).empty());
    Settings t;
    CHECK(apply_line(to_line(s), &t).empty() && to_line(t) == to_line(s));
    CHECK(!apply_line("red=enter wheel=round", &t).empty() && t.red == Key::Esc);
    CHECK(!apply_line("buttons=maybe", &t).empty());
    CHECK(!apply_line("push", &t).empty());
    CHECK(!apply_line("speed=3", &t).empty());
    CHECK(apply_line("", &t).empty());

    // The wheel's keys: clockwise is Down, Right and volume up; flip turns them round.
    Settings w;
    CHECK(wheel_key(w, 1) == kDown && wheel_key(w, -1) == kUp);
    w.wheel = Wheel::LeftRight;
    CHECK(wheel_key(w, 1) == kRight && wheel_key(w, -1) == kLeft);
    w.wheel = Wheel::Volume;
    CHECK(wheel_key(w, 1) == kVolumeUp && wheel_key(w, -1) == kVolumeDown);
    w.flip = true;
    CHECK(wheel_key(w, 1) == kVolumeDown);
    CHECK(key_code(Key::Esc) == 1 && key_code(Key::Tab) == 15 && key_code(Key::Space) == 57 &&
          key_code(Key::Enter) == 28 && key_code(Key::None) == 0);

    // The wheel's count wraps at 16 bits.
    CHECK(encoder_delta(5, 8) == 3);
    CHECK(encoder_delta(8, 5) == -3);
    CHECK(encoder_delta(32766, -32767) == 3);
    CHECK(encoder_delta(-32767, 32766) == -3);

    // The battery's colour.
    CHECK(battery_color(80, false) == (Rgb{0, 40, 0}));
    CHECK(battery_color(30, false) == (Rgb{32, 24, 0}));
    CHECK(battery_color(5, false) == (Rgb{40, 0, 0}));
    CHECK(battery_color(5, true) == (Rgb{0, 0, 40}));
    CHECK(battery_color(-1, false) == Rgb{});

    // A button that idles high: learnt, then pressed (low) and let go.
    {
        Button b;
        uint32_t t = 0;
        CHECK(hold(b, true, &t, 150) == Button::Event::None && b.learned());
        CHECK(hold(b, false, &t, 10) == Button::Event::None);   // not yet: debounce
        CHECK(hold(b, false, &t, 30) == Button::Event::Down && b.pressed());
        CHECK(hold(b, true, &t, 40) == Button::Event::Up && !b.pressed());
    }
    // One that idles low is pressed high.
    {
        Button b;
        uint32_t t = 0;
        hold(b, false, &t, 150);
        CHECK(hold(b, true, &t, 40) == Button::Event::Down);
    }
    // A bounce shorter than 20 ms is no press.
    {
        Button b;
        uint32_t t = 0;
        hold(b, true, &t, 150);
        CHECK(hold(b, false, &t, 10) == Button::Event::None);
        CHECK(hold(b, true, &t, 50) == Button::Event::None && !b.pressed());
    }
    // A wire that keeps changing (a UART talking) is noisy, and types nothing;
    // quiet for two seconds, it is a button again.
    {
        Button b;
        uint32_t t = 0;
        hold(b, true, &t, 150);
        int downs = 0;
        for (int i = 0; i < 400; ++i) {
            if (b.feed(i % 2, t) == Button::Event::Down) ++downs;
            t += 5;
        }
        CHECK(b.noisy());
        hold(b, true, &t, 2200);
        CHECK(!b.noisy() && b.learned());
        CHECK(hold(b, false, &t, 40) == Button::Event::Down);
        CHECK(downs <= 1);   // at most one before it was seen to be noise
    }

    if (fails) return 1;
    std::printf("all controls tests passed\n");
    return 0;
}
