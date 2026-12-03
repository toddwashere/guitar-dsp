// Quick checks for PackStore (ids, save/load round trip, unique names, rename, import).
#include "app/PackStore.h"
#include <cstdio>
#include <cstdlib>
#undef assert
#define assert(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)
#include <iostream>
using namespace guitar_dsp::app;
int main() {
    auto dir = juce::File::createTempFile("packs"); dir.createDirectory();
    PackStore store(dir);
    const auto id = Pack::newId();
    assert(Pack::isValidId(id)); assert(id.size() == 19);
    assert(Pack::idFromSeed("Male 1") == Pack::idFromSeed("Male 1"));
    assert(Pack::idFromSeed("Male 1") != Pack::idFromSeed("Female 2"));
    assert(Pack::isValidId(Pack::idFromSeed("x")));

    Pack s; s.name = "Wah test"; s.mode = Pack::Mode::Synth; s.synth.wah = 0.9f; s.synth.sound = guitar_dsp::audio::GuitarSynth::Sound::Square; s.mix = 0.4f;
    assert(store.save(s)); assert(Pack::isValidId(s.id));
    auto back = PackStore::read(s.file); assert(back && back->sameSettings(s) && back->id == s.id && back->name == "Wah test");

    Pack s2 = s; s2.id.clear(); s2.file = juce::File(); assert(store.save(s2)); assert(s2.name == "Wah test 2" && s2.id != s.id);
    Pack s3 = s; s3.id.clear(); s3.file = juce::File(); store.save(s3); assert(s3.name == "Wah test 3");

    Pack t; t.name = "Hello"; t.mode = Pack::Mode::Talk; t.text = "Hello everybody,\nmy guitar can talk"; store.save(t);
    Pack g; g.name = "Bright"; g.mode = Pack::Mode::Sing; g.vowelMask = 0b10111; g.voiceIndex = 2; store.save(g);
    assert(store.list(Pack::Mode::Synth).size() == 3);
    assert(store.list(Pack::Mode::Talk).size() == 1 && store.list(Pack::Mode::Talk)[0].text == t.text);
    assert(store.list(Pack::Mode::Sing)[0].vowelMask == 0b10111);

    const auto oldId = t.id;
    assert(store.rename(t, "Wah test")); assert(t.name == "Wah test 4" && t.id == oldId);
    assert(store.list(Pack::Mode::Talk)[0].name == "Wah test 4");

    auto imported = store.import(s.file); assert(imported && imported->id != s.id && imported->name == "Wah test 5");
    assert(store.remove(*imported)); assert(store.list(Pack::Mode::Synth).size() == 3);

    Pack edited = s; edited.synth.tone += 0.2f; assert(!edited.sameSettings(s));
    for (auto& p : store.listAll()) std::cout << p.id << "  " << p.name << "  " << Pack::modeName(p.mode) << "\n";
    dir.deleteRecursively();
    std::cout << "pack tests OK\n";
}
