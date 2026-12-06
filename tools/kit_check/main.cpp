// Loads every .gspeak through the app's own PackStore::read and reports what the app would see.
#include "app/PackStore.h"
#include <cstdio>
using namespace guitar_dsp::app;
int main(int argc, char** argv) {
    int bad = 0, n = 0;
    for (int a = 1; a < argc; ++a) {
        juce::File f(juce::String::fromUTF8(argv[a]));
        auto meta = PackStore::read(f, false);
        auto p = PackStore::read(f, true);
        ++n;
        if (!meta || !p) { std::printf("FAIL  %s (not readable)\n", argv[a]); ++bad; continue; }
        int loaded = 0; double secs = 0; int lo = 999, hi = -1;
        for (auto& s : p->sounds) {
            if (s.samples && !s.samples->empty()) { ++loaded; secs += s.samples->size() / s.sampleRate; }
            lo = std::min(lo, s.lo); hi = std::max(hi, s.hi);
        }
        const bool ok = p->mode == Pack::Mode::Kit && loaded == (int) p->sounds.size() && Pack::isValidId(p->id);
        if (!ok) ++bad;
        std::printf("%s  %-26s mode=%s sounds=%3zu loaded=%3d audio=%5.1fs notes %d-%d glide=%d level=%d unmapped=%d\n",
                    ok ? "ok  " : "FAIL", p->name.c_str(), Pack::modeName(p->mode), p->sounds.size(), loaded, secs, lo, hi,
                    (int) p->glide, (int) p->followLevel, p->unmapped);
    }
    std::printf("%d kits, %d failed\n", n, bad);
    return bad ? 1 : 0;
}
