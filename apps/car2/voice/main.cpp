// zeroos-car2-voice: listens to the sound the Cardputer plays and writes
// down the spoken directions in it (Car v2's README.md, "Directions as
// text"). A navigation app on a phone (Waze, Google Maps, Apple Maps) speaks
// them into the phone's music, which the Cardputer passes on; this hears
// them with Vosk, an offline speech recognizer, and keeps the ones that are
// directions (directions.h).
//
//   pw-record ... --rate 16000 --channels 1 --format s16 - |
//       zeroos-car2-voice --lib libvosk.so --model DIR --out FILE
//
// stdin: the sound, 16-bit, 16 kHz mono unless --rate and --channels say
// otherwise (iPod mode's is 44.1 kHz stereo). --tee: see tee() below. FILE, when a direction is heard,
// replaced whole: the time (ms since 1970), the direction for the
// Cardputer, and a short one for a car stereo's screen, a line each.
//
// The recognizer takes about 130 MB, so it is only loaded while there is
// sound (kWakeAfter pieces of it in a row: a click or a beep doesn't count),
// and let go after --forget-after seconds without any (300). Loading
// takes a few seconds; the sound meanwhile waits in the pipe (made big
// enough for 30 s) and is heard after, so the direction that woke it isn't
// lost. Otherwise, if the Cardputer can't keep up, the sound waiting is
// skipped: a direction late is worse than one missed. Only directions go to the journal, never
// anything else that was said.
#include <dlfcn.h>
#include <fcntl.h>
#include <malloc.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

#include "directions.h"

namespace {

using namespace car2_directions;
using Clock = std::chrono::steady_clock;

constexpr int kRate = 16000;                  // what the recognizer hears
constexpr size_t kChunk = kRate / 10;         // 0.1 s of it, in samples
constexpr int kLoud = 250;                    // root mean square above which there is sound
constexpr int kWakeAfter = 3;                 // loud pieces in a row (0.3 s) that load the recognizer
constexpr int kBehind = 3;                    // seconds waiting: skip them
constexpr int kCatchUp = 20;                  // ... but just after loading, this many
constexpr int kCaughtUp = 1;                  // under this many: caught up

// Vosk's C functions (vosk_api.h), found in its library when it runs.
struct Vosk {
    void* lib = nullptr;
    void* (*model_new)(const char*) = nullptr;
    void (*model_free)(void*) = nullptr;
    void* (*recognizer_new)(void*, float) = nullptr;
    void (*recognizer_free)(void*) = nullptr;
    int (*accept)(void*, const char*, int) = nullptr;
    const char* (*result)(void*) = nullptr;
    const char* (*partial)(void*) = nullptr;
    void (*reset)(void*) = nullptr;
    void (*log_level)(int) = nullptr;

    bool open(const char* path) {
        lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!lib) {
            std::fprintf(stderr, "zeroos-car2-voice: can't load %s: %s\n", path, dlerror());
            return false;
        }
        bool ok = true;
        auto get = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(dlsym(lib, name));
            if (!fn) {
                std::fprintf(stderr, "zeroos-car2-voice: %s has no %s\n", path, name);
                ok = false;
            }
        };
        get(model_new, "vosk_model_new");
        get(model_free, "vosk_model_free");
        get(recognizer_new, "vosk_recognizer_new");
        get(recognizer_free, "vosk_recognizer_free");
        get(accept, "vosk_recognizer_accept_waveform");
        get(result, "vosk_recognizer_result");
        get(partial, "vosk_recognizer_partial_result");
        get(reset, "vosk_recognizer_reset");
        get(log_level, "vosk_set_log_level");
        return ok;
    }
};

// The text of {"text" : "..."} or {"partial" : "..."}: Vosk writes only
// lower-case words there, with no quotes inside.
std::string field(const char* json, const char* key) {
    if (!json) return "";
    std::string j(json), k = std::string("\"") + key + "\"";
    size_t at = j.find(k);
    if (at == std::string::npos) return "";
    at = j.find('"', j.find(':', at + k.size()));
    if (at == std::string::npos) return "";
    size_t end = j.find('"', at + 1);
    return end == std::string::npos ? "" : j.substr(at + 1, end - at - 1);
}

long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// The whole file at once, so a reader never sees half of it.
void write_out(const std::string& path, const std::string& text, const std::string& short_text) {
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) {
        std::fprintf(stderr, "zeroos-car2-voice: can't write %s\n", tmp.c_str());
        return;
    }
    std::fprintf(f, "%lld\n%s\n%s\n", now_ms(), text.c_str(), short_text.c_str());
    std::fclose(f);
    std::rename(tmp.c_str(), path.c_str());
}

struct Listener {
    Listener(Vosk& v, std::string m, std::string o) : vosk(v), model_dir(std::move(m)), out(std::move(o)) {}
    Vosk& vosk;
    std::string model_dir, out;
    bool print = false;   // --print: directions to stdout too (tests)
    void* model = nullptr;
    void* rec = nullptr;
    std::string last;     // the direction last written, this utterance
    Clock::time_point last_partial;

    bool load() {
        if (rec) return true;
        auto t = Clock::now();
        model = vosk.model_new(model_dir.c_str());
        if (!model) {
            std::fprintf(stderr, "zeroos-car2-voice: can't load the model in %s\n", model_dir.c_str());
            return false;
        }
        rec = vosk.recognizer_new(model, float(kRate));
        if (!rec) {
            vosk.model_free(model);
            model = nullptr;
            return false;
        }
        std::fprintf(stderr, "zeroos-car2-voice: sound: listening (ready in %.1f s)\n",
                     std::chrono::duration<double>(Clock::now() - t).count());
        return true;
    }

    void unload() {
        if (!rec) return;
        vosk.recognizer_free(rec);
        vosk.model_free(model);
        rec = model = nullptr;
        malloc_trim(0);   // the memory back to the system, not kept for later
        std::fprintf(stderr, "zeroos-car2-voice: quiet for a while: stopped listening\n");
    }

    void heard(const std::string& words, bool final) {
        if (is_direction(words)) {
            std::string text = tidy(words);
            if (text != last) {
                last = text;
                write_out(out, text, brief(words));
                std::fprintf(stderr, "zeroos-car2-voice: direction: %s\n", text.c_str());
                if (print && final) std::printf("%s\n", text.c_str());
            } else if (print && final) {
                std::printf("%s\n", text.c_str());
            }
        }
        if (final) last.clear();
        if (print) std::fflush(stdout);
    }

    void feed(const short* data, size_t n) {
        if (vosk.accept(rec, reinterpret_cast<const char*>(data), int(n * 2)) == 1) {
            heard(field(vosk.result(rec), "text"), true);
        } else if (Clock::now() - last_partial > std::chrono::milliseconds(400)) {
            // While it is still being said: shown as soon as it is a direction.
            last_partial = Clock::now();
            heard(field(vosk.partial(rec), "partial"), false);
        }
    }

    void finish() {
        if (rec) heard(field(vosk.result(rec), "text"), true);
    }
};



// --tee FIFO: stdin to stdout as it comes, and a copy to FIFO when there is
// room. iPod mode's sound goes through this on its way to the car: the car
// is never kept waiting for the listener, which only misses some sound if
// it is slow or isn't there. Writes of up to 4096 bytes (PIPE_BUF) go
// whole or not at all, so the copy never splits a sample.
int tee(const char* fifo) {
    signal(SIGPIPE, SIG_IGN);
    int fd = -1;
    auto tried = Clock::now() - std::chrono::seconds(10);
    std::vector<char> buf(4096);
    size_t have = 0;
    for (;;) {
        ssize_t k = read(0, buf.data() + have, buf.size() - have);
        if (k <= 0) break;
        // On to the car first.
        for (ssize_t done = 0; done < k;) {
            ssize_t w = write(1, buf.data() + have + size_t(done), size_t(k - done));
            if (w < 0) {
                if (errno == EINTR) continue;
                return 0;   // the player has gone: so has the point
            }
            done += w;
        }
        have += size_t(k);
        size_t whole = have / 4 * 4;   // whole stereo samples
        if (fd < 0 && Clock::now() - tried > std::chrono::seconds(1)) {
            tried = Clock::now();
            fd = open(fifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC);   // fails while nobody listens
        }
        if (fd >= 0 && whole > 0 && write(fd, buf.data(), whole) < 0 && errno != EAGAIN) {
            close(fd);   // the listener stopped
            fd = -1;
        }
        std::memmove(buf.data(), buf.data() + whole, have - whole);
        have -= whole;
    }
    if (fd >= 0) close(fd);
    return 0;
}

const char* const kUsage =
    "usage: zeroos-car2-voice --lib LIBVOSK --model DIR --out FILE [--rate HZ] [--channels N]\n"
    "                         [--forget-after S] [--print]\n"
    "       zeroos-car2-voice --tee FIFO\n";

}  // namespace

int main(int argc, char** argv) {
    const char *lib = nullptr, *model = nullptr, *out = nullptr;
    int forget_after = 300, rate = kRate, channels = 1;
    bool print = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tee" && i + 1 < argc) return tee(argv[i + 1]);
        if (a == "--lib" && i + 1 < argc) lib = argv[++i];
        else if (a == "--model" && i + 1 < argc) model = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--rate" && i + 1 < argc) rate = std::atoi(argv[++i]);
        else if (a == "--channels" && i + 1 < argc) channels = std::atoi(argv[++i]);
        else if (a == "--forget-after" && i + 1 < argc) forget_after = std::atoi(argv[++i]);
        else if (a == "--print") print = true;
        else {
            std::fputs(kUsage, stderr);
            return 2;
        }
    }
    if (!lib || !model || !out || rate < 8000 || rate > 192000 || channels < 1 || channels > 8) {
        std::fputs(kUsage, stderr);
        return 2;
    }
    Vosk vosk;
    if (!vosk.open(lib)) return 1;
    vosk.log_level(-1);
    Listener l{vosk, model, out};
    l.print = print;

    // The sound as it comes in: 0.1 s pieces, made 16 kHz mono if they aren't.
    const int per_second = rate * channels * 2;   // bytes
    const size_t piece = size_t(rate / 10) * size_t(channels) * 2;
    Resampler resample(rate, channels);
    std::vector<char> buf(piece);
    std::vector<short> heard;   // 16 kHz mono, not yet given to the recognizer
    size_t have = 0;

    fcntl(0, F_SETPIPE_SZ, 1 << 20);   // seconds of sound; the pipe's own is 64 KB
    bool catching_up = false;          // just loaded: hearing what came meanwhile
    auto loud_at = Clock::now();
    Wake wake(kWakeAfter, kLoud);
    for (;;) {
        pollfd p{0, POLLIN, 0};
        int r = poll(&p, 1, 1000);
        if (r < 0) continue;
        if (r == 0) {   // nothing plays
            wake.reset();   // a second of nothing: what came before doesn't add up with what comes after
            if (l.rec && Clock::now() - loud_at > std::chrono::seconds(forget_after)) l.unload();
            continue;
        }
        // Behind by more than a few seconds: skip to now.
        int waiting = 0;
        if (l.rec && ioctl(0, FIONREAD, &waiting) == 0 && waiting < kCaughtUp * per_second) catching_up = false;
        if (l.rec && waiting > (catching_up ? kCatchUp : kBehind) * per_second) {
            size_t skip = (size_t(waiting) - piece) / piece * piece, got = 0;
            std::vector<char> junk(piece);
            while (got < skip) {
                ssize_t k = read(0, junk.data(), std::min(piece, skip - got));
                if (k <= 0) break;
                got += size_t(k);
            }
            l.vosk.reset(l.rec);
            l.last.clear();
            catching_up = false;
            std::fprintf(stderr, "zeroos-car2-voice: behind: skipped %.1f s\n", double(got) / per_second);
            have = 0;
            heard.clear();
            continue;
        }
        ssize_t k = read(0, buf.data() + have, piece - have);
        if (k <= 0) break;   // the sound has ended
        have += size_t(k);
        if (have < piece) continue;
        have = 0;
        const short* samples = reinterpret_cast<const short*>(buf.data());
        if (rate == kRate && channels == 1) heard.insert(heard.end(), samples, samples + piece / 2);
        else resample.feed(samples, piece / 2 / size_t(channels), heard);
        if (heard.size() < kChunk) continue;
        if (!l.rec) {
            // Not loaded: only sound that keeps on loads it, and then the
            // pieces that woke it are heard first.
            if (wake.feed(heard.data(), heard.size())) {
                loud_at = Clock::now();
                if (!l.load()) return 1;
                catching_up = true;
                std::vector<short> first = wake.kept();
                wake.reset();
                l.feed(first.data(), first.size());
            }
            heard.clear();
            continue;
        }
        if (loudness(heard.data(), heard.size()) > kLoud) loud_at = Clock::now();
        l.feed(heard.data(), heard.size());
        heard.clear();
        if (l.rec && Clock::now() - loud_at > std::chrono::seconds(forget_after)) l.unload();
    }
    l.finish();
    return 0;
}
