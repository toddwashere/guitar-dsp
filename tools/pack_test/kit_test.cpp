// Kit packs: sounds with audio survive save -> read.
#include "app/PackStore.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)
using namespace guitar_dsp::app;
int main() {
    auto dir = juce::File::createTempFile("kits"); dir.createDirectory();
    PackStore store(dir);
    Pack k; k.name = "Hey Kit"; k.mode = Pack::Mode::Kit; k.unmapped = 0;
    for (int s = 0; s < 3; ++s) {
        Pack::KitSound snd; snd.name = "s" + std::to_string(s); snd.lo = 40 + s * 2; snd.hi = snd.lo + 1; snd.root = snd.lo;
        snd.followPitch = s != 1; snd.sampleRate = 44100.0;
        auto v = std::make_shared<std::vector<float>>(4410);
        for (std::size_t i = 0; i < v->size(); ++i) (*v)[i] = 0.5f * std::sin(0.05f * static_cast<float>(i) * static_cast<float>(s + 1));
        snd.samples = v; k.sounds.push_back(snd);
    }
    CHECK(store.save(k));
    auto back = PackStore::read(k.file);
    CHECK(back && back->mode == Pack::Mode::Kit && back->sounds.size() == 3);
    for (std::size_t s = 0; s < 3; ++s) {
        const auto& a = k.sounds[s]; const auto& b = back->sounds[s];
        CHECK(a.name == b.name && a.lo == b.lo && a.hi == b.hi && a.root == b.root && a.followPitch == b.followPitch);
        CHECK(b.samples && b.samples->size() == a.samples->size() && b.sampleRate == 44100.0);
        double err = 0; for (std::size_t i = 0; i < a.samples->size(); ++i) err = std::max(err, (double) std::abs((*a.samples)[i] - (*b.samples)[i]));
        CHECK(err < 1e-5);   // 24-bit
    }
    {   // files are note-named: E2, Fs2, Gs2 (s1 is unpitched but one note -> still note-named)
        juce::ZipFile zip(k.file);
        CHECK(zip.getEntry("sounds/E2.wav") != nullptr);
        CHECK(zip.getEntry("sounds/Fs2.wav") == nullptr);   // s1: lo 42 hi 43, not following pitch -> name
        CHECK(zip.getEntry("sounds/s1.wav") != nullptr);
        CHECK(zip.getEntry("sounds/Gs2.wav") != nullptr);
    }
    std::printf("kit size on disk: %lld bytes\n", (long long) k.file.getSize());
    dir.deleteRecursively();
    std::printf("kit pack tests OK\n");
}
