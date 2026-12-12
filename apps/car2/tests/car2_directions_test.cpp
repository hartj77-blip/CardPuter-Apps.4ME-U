// Spoken directions (voice/directions.h): which of what the recognizer heard
// are directions, and how they are written. The "heard" lines are what the
// recognizer (Vosk's small English model) made of a navigation voice, with
// and without music under it.
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>
#include <string>

#include "apps/car2/voice/directions.h"

using namespace car2_directions;

static int fails = 0;

static void is(const char* what, const std::string& got, const std::string& want) {
    if (got == want) {
        std::printf("ok   %s\n", what);
    } else {
        std::printf("FAIL %s: got \"%s\", wanted \"%s\"\n", what, got.c_str(), want.c_str());
        ++fails;
    }
}

static void yes(const char* heard) { is(heard, is_direction(heard) ? "a direction" : "not", "a direction"); }
static void no(const char* heard) { is(heard, is_direction(heard) ? "a direction" : "not", "not"); }

int main() {
    // Directions, as heard.
    yes("in five hundred feet turn left onto main street");
    yes("turn right onto oak avenue");
    yes("in a quarter mile keep left to stay on interstate ninety five north");
    yes("at the roundabout take the second exit onto elm road");
    yes("continue straight for two miles");
    yes("take exit forty two towards springfield");
    yes("in three hundred meters make a u turn");
    yes("your destination is on the right");
    yes("head north on washington boulevard");
    yes("police reported ahead");
    yes("hazard reported ahead");
    yes("then turn left");
    yes("keep right at the fork");
    yes("merge onto the freeway");
    // Heard with music under it: still directions.
    yes("turn right onto okada you");
    yes("and a quarter mile he left to stay on interstate ninety five north");
    yes("continue street for two miles");

    // Not directions: song lines, talk, and what music turns into.
    no("take me home country roads");
    no("i'm on the highway to hell");
    no("keep on loving you");
    no("turn around bright eyes");
    no("left right left right");
    no("the long and winding road");
    no("police");
    no("ahead of the game");
    no("");
    no("the");
    no("please report it to him");
    no("and i will always love you and i will always love you and i will always love you and turn left and right");

    // Written for the Cardputer.
    is("tidy: distance and street", tidy("in five hundred feet turn left onto main street"),
       "In 500 feet, turn left onto Main Street");
    is("tidy: an interstate", tidy("in a quarter mile keep left to stay on interstate ninety five north"),
       "In a quarter mile, keep left to stay on Interstate 95 North");
    is("tidy: an exit", tidy("take exit forty two towards springfield"), "Take exit 42 towards Springfield");
    is("tidy: a U-turn", tidy("in three hundred meters make a u turn"), "In 300 meters, make a U-turn");
    is("tidy: the destination", tidy("your destination is on the right"), "Your destination is on the right");
    is("tidy: miles", tidy("continue straight for two miles"), "Continue straight for 2 miles");
    is("tidy: one point five", tidy("in one point five miles take the exit"), "In 1.5 miles, take the exit");
    is("tidy: thousand", tidy("in one thousand two hundred feet turn right"), "In 1200 feet, turn right");
    is("tidy: hundred and", tidy("in three hundred and fifty meters turn right"), "In 350 meters, turn right");
    is("tidy: a warning", tidy("police reported ahead"), "Police reported ahead");
    is("tidy: I-95", tidy("merge onto i ninety five south"), "Merge onto I-95 South");

    // Written short, for a car stereo's screen.
    is("brief: distance and street", brief("in five hundred feet turn left onto main street"),
       "500ft: turn left onto Main St");
    is("brief: an interstate", brief("keep left to stay on interstate ninety five north"),
       "Keep left to stay on Interstate 95 N");
    is("brief: kilometres", brief("in two kilometers turn right onto park road"), "2km: turn right onto Park Rd");
    is("brief: no distance", brief("turn right onto oak avenue"), "Turn right onto Oak Ave");

    // Loudness.
    short quiet[4] = {0, 0, 0, 0}, loud[4] = {1000, -1000, 1000, -1000};
    is("silence", std::to_string(loudness(quiet, 4)), "0");
    is("a steady tone", std::to_string(loudness(loud, 4)), "1000");

    // 44.1 kHz stereo to 16 kHz mono: a second is 16000 samples, a voice's
    // 1 kHz comes through whole, 12 kHz (above what 16 kHz can hold) doesn't.
    auto tone = [](double hz, double seconds) {
        std::vector<short> v;
        for (int i = 0; i < int(44100 * seconds); ++i) {
            short x = short(10000 * std::sin(2 * 3.14159265358979 * hz * i / 44100));
            v.push_back(x);
            v.push_back(x);
        }
        return v;
    };
    auto through = [](const std::vector<short>& in, size_t piece) {
        Resampler r(44100, 2);
        std::vector<short> out;
        for (size_t at = 0; at < in.size() / 2; at += piece)
            r.feed(in.data() + at * 2, std::min(piece, in.size() / 2 - at), out);
        return out;
    };
    std::vector<short> low = through(tone(1000, 1), 4410), high = through(tone(12000, 1), 4410);
    is("a second makes 16000 samples", std::to_string(low.size() / 10 * 10), "16000");
    int l = loudness(low.data() + 1000, low.size() - 1000), h = loudness(high.data() + 1000, high.size() - 1000);
    is("1 kHz comes through", l > 6800 && l < 7300 ? "yes" : "no (" + std::to_string(l) + ")", "yes");
    is("12 kHz is filtered out", h < 300 ? "yes" : "no (" + std::to_string(h) + ")", "yes");
    is("any piece size gives the same", through(tone(1000, 0.5), 7) == through(tone(1000, 0.5), 4410) ? "yes" : "no",
       "yes");

    // When the recognizer is loaded (Wake): pieces of 0.1 s, as the listener
    // feeds them; 3 loud ones in a row needed, over a loudness of 250.
    {
        std::vector<short> quiet(1600, 0), loud(1600);
        for (size_t i = 0; i < loud.size(); ++i) loud[i] = short(i % 2 ? 2000 : -2000);
        auto wakes = [&](std::initializer_list<int> pieces) {   // 1 loud, 0 quiet
            Wake w(3, 250);
            std::string got;
            for (int p : pieces) got += w.feed((p ? loud : quiet).data(), 1600) ? "W" : ".";
            return got;
        };
        is("silence doesn't load it", wakes({0, 0, 0, 0, 0}), ".....");
        is("a click (one piece) doesn't", wakes({0, 1, 0, 0, 0}), ".....");
        is("a beep (two pieces) doesn't", wakes({1, 1, 0, 0, 0}), ".....");
        is("sound that keeps on does, at its third piece", wakes({0, 1, 1, 1, 1}), "...WW");
        is("a gap starts the count again", wakes({1, 1, 0, 1, 1, 1}), ".....W");
        Wake w(3, 250);
        w.feed(quiet.data(), 1600);
        for (int i = 0; i < 3; ++i) w.feed(loud.data(), 1600);
        is("what woke it is kept, to be heard first", std::to_string(w.kept().size()), "4800");
        w.reset();
        is("and let go of after", std::to_string(w.kept().size()), "0");
    }

    if (fails) return 1;
    std::printf("car2-directions-test: all passed\n");
    return 0;
}
