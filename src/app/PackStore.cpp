#include "PackStore.h"

#include <algorithm>
#include <random>

namespace guitar_dsp::app {

namespace {
constexpr const char* kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
constexpr int kIdChars = 16;

std::string base62From(std::uint64_t a, std::uint64_t b) {
    std::string s = "gs_";
    for (int i = 0; i < kIdChars; ++i) {
        auto& src = i < 8 ? a : b;
        s += kAlphabet[src % 62];
        src /= 62;
    }
    return s;
}

juce::String safeFileName(const std::string& name) {
    auto s = juce::File::createLegalFileName(juce::String(name)).trim();
    return s.isEmpty() ? juce::String("Untitled") : s;
}
} // namespace

// ---- Pack -----------------------------------------------------------------
std::string Pack::newId() {
    std::random_device rd;
    std::mt19937_64 g((static_cast<std::uint64_t>(rd()) << 32) ^ rd()
                      ^ static_cast<std::uint64_t>(juce::Time::getHighResolutionTicks()));
    return base62From(g(), g());
}

std::string Pack::idFromSeed(const std::string& seed) {
    const juce::String s(seed);
    return base62From(static_cast<std::uint64_t>(s.hashCode64()),
                      static_cast<std::uint64_t>((s + "#gs").hashCode64()));
}

bool Pack::isValidId(const std::string& id) {
    if (id.size() != 3 + kIdChars || id.rfind("gs_", 0) != 0) return false;
    return std::all_of(id.begin() + 3, id.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; });
}

const char* Pack::modeName(Mode m) {
    switch (m) { case Mode::Sing: return "sing"; case Mode::Talk: return "talk"; case Mode::Synth: return "synth"; }
    return "sing";
}

std::optional<Pack::Mode> Pack::modeFromName(const juce::String& s) {
    if (s == "sing") return Mode::Sing;
    if (s == "talk") return Mode::Talk;
    if (s == "synth") return Mode::Synth;
    return std::nullopt;
}

juce::var Pack::toVar() const {
    auto* o = new juce::DynamicObject();
    o->setProperty("id", juce::String(id));
    o->setProperty("name", juce::String(name));
    o->setProperty("mode", modeName(mode));
    o->setProperty("mix", mix);
    o->setProperty("sensitivityDb", sensitivityDb);
    o->setProperty("author", juce::String(author));
    o->setProperty("licence", juce::String(licence));
    o->setProperty("version", version);
    if (mode == Mode::Sing) {
        o->setProperty("voiceIndex", voiceIndex);
        o->setProperty("voiceLabel", juce::String(voiceLabel));
        o->setProperty("vowelMask", static_cast<int>(vowelMask));
    } else if (mode == Mode::Talk) {
        o->setProperty("text", juce::String(text));
    } else {
        auto* sy = new juce::DynamicObject();
        static const char* sounds[4] = {"saw", "square", "soft", "vocal"};
        sy->setProperty("sound", sounds[static_cast<int>(synth.sound) & 3]);
        sy->setProperty("tone", synth.tone);   sy->setProperty("drive", synth.drive);
        sy->setProperty("glide", synth.glide); sy->setProperty("space", synth.space);
        sy->setProperty("wah", synth.wah);     sy->setProperty("talk", synth.talk);
        sy->setProperty("sub", synth.sub);
        o->setProperty("synth", juce::var(sy));
    }
    return juce::var(o);
}

std::optional<Pack> Pack::fromVar(const juce::var& v) {
    auto* o = v.getDynamicObject();
    if (o == nullptr) return std::nullopt;
    const auto mode = modeFromName(o->getProperty("mode").toString());
    if (!mode) return std::nullopt;
    Pack p;
    p.mode = *mode;
    p.id = o->getProperty("id").toString().toStdString();
    p.name = o->getProperty("name").toString().toStdString();
    auto num = [o](const char* k, double def) { return o->hasProperty(k) ? static_cast<double>(o->getProperty(k)) : def; };
    p.mix = juce::jlimit(0.0f, 1.0f, static_cast<float>(num("mix", 0.6)));
    p.sensitivityDb = juce::jlimit(-60.0f, 0.0f, static_cast<float>(num("sensitivityDb", -32.0)));
    p.author = o->getProperty("author").toString().toStdString();
    if (o->hasProperty("licence")) p.licence = o->getProperty("licence").toString().toStdString();
    p.version = static_cast<int>(num("version", 1));
    p.voiceIndex = static_cast<int>(num("voiceIndex", 0));
    p.voiceLabel = o->getProperty("voiceLabel").toString().toStdString();
    p.vowelMask = static_cast<std::uint32_t>(num("vowelMask", 31));
    p.text = o->getProperty("text").toString().toStdString();
    if (auto* sy = o->getProperty("synth").getDynamicObject()) {
        const auto snd = sy->getProperty("sound").toString();
        p.synth.sound = snd == "square" ? audio::GuitarSynth::Sound::Square
                      : snd == "soft"   ? audio::GuitarSynth::Sound::Soft
                      : snd == "vocal"  ? audio::GuitarSynth::Sound::Vocal
                                        : audio::GuitarSynth::Sound::Saw;
        auto f = [sy](const char* k, float def) {
            return sy->hasProperty(k) ? juce::jlimit(0.0f, 1.0f, static_cast<float>(static_cast<double>(sy->getProperty(k)))) : def;
        };
        const audio::GuitarSynth::Settings d;
        p.synth.tone = f("tone", d.tone);   p.synth.drive = f("drive", d.drive);
        p.synth.glide = f("glide", d.glide); p.synth.space = f("space", d.space);
        p.synth.wah = f("wah", d.wah);       p.synth.talk = f("talk", d.talk);
        p.synth.sub = f("sub", d.sub);
    }
    if (!isValidId(p.id)) p.id = newId();
    if (p.name.empty()) p.name = "Untitled";
    return p;
}

bool Pack::sameSettings(const Pack& o) const {
    auto near = [](float a, float b) { return std::abs(a - b) < 0.006f; };
    if (mode != o.mode || !near(mix, o.mix) || std::abs(sensitivityDb - o.sensitivityDb) > 0.26f) return false;
    switch (mode) {
        case Mode::Sing:  return voiceIndex == o.voiceIndex && vowelMask == o.vowelMask;
        case Mode::Talk:  return juce::String(text).trim() == juce::String(o.text).trim();
        case Mode::Synth: {
            const auto& a = synth; const auto& b = o.synth;
            return a.sound == b.sound && near(a.tone, b.tone) && near(a.drive, b.drive) && near(a.glide, b.glide)
                && near(a.space, b.space) && near(a.wah, b.wah) && near(a.talk, b.talk) && near(a.sub, b.sub);
        }
    }
    return false;
}

// ---- PackStore -------------------------------------------------------------
PackStore::PackStore(juce::File folder) : folder_(std::move(folder)) {
    folder_.createDirectory();
}

juce::File PackStore::defaultFolder() {
#if JUCE_IOS
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Sounds");
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Guitar Speak").getChildFile("Sounds");
#endif
}

std::optional<Pack> PackStore::read(const juce::File& f) {
    juce::ZipFile zip(f);
    const auto* entry = zip.getEntry("manifest.json");
    if (entry == nullptr) return std::nullopt;
    std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(*entry));
    if (in == nullptr) return std::nullopt;
    const auto json = juce::JSON::parse(in->readEntireStreamAsString());
    auto p = Pack::fromVar(json.getProperty("pack", {}));
    if (p) p->file = f;
    return p;
}

std::vector<Pack> PackStore::listAll() const {
    std::vector<Pack> out;
    for (const auto& f : folder_.findChildFiles(juce::File::findFiles, false, "*.gspeak"))
        if (auto p = read(f)) out.push_back(std::move(*p));
    std::sort(out.begin(), out.end(), [](const Pack& a, const Pack& b) {
        return juce::String(a.name).compareNatural(juce::String(b.name)) < 0;
    });
    return out;
}

std::vector<Pack> PackStore::list(Pack::Mode mode) const {
    auto all = listAll();
    all.erase(std::remove_if(all.begin(), all.end(), [mode](const Pack& p) { return p.mode != mode; }), all.end());
    return all;
}

juce::File PackStore::fileFor(const std::string& name) const {
    return folder_.getChildFile(safeFileName(name) + ".gspeak");
}

std::string PackStore::uniqueName(const std::string& wanted, const std::string& exceptId) const {
    const auto all = listAll();
    auto taken = [&](const juce::String& n) {
        for (const auto& p : all)
            if (p.id != exceptId && juce::String(p.name).equalsIgnoreCase(n)) return true;
        return fileFor(n.toStdString()).existsAsFile() && [&] {
            auto existing = read(fileFor(n.toStdString()));
            return !existing || existing->id != exceptId;
        }();
    };
    juce::String base = juce::String(wanted).trim();
    if (base.isEmpty()) base = "Untitled";
    if (!taken(base)) return base.toStdString();
    // "Name 2" -> keep counting from 2
    juce::String stem = base;
    const auto lastWord = base.fromLastOccurrenceOf(" ", false, false);
    if (lastWord.containsOnly("0123456789") && lastWord.isNotEmpty()) stem = base.upToLastOccurrenceOf(" ", false, false);
    for (int n = 2; n < 1000; ++n) {
        const auto candidate = stem + " " + juce::String(n);
        if (!taken(candidate)) return candidate.toStdString();
    }
    return (base + " " + juce::String(juce::Random::getSystemRandom().nextInt(100000))).toStdString();
}

bool PackStore::save(Pack& p) {
    if (p.builtIn) return false;
    if (!Pack::isValidId(p.id)) p.id = Pack::newId();
    folder_.createDirectory();
    const bool isNew = !p.file.existsAsFile();
    if (isNew) {
        p.name = uniqueName(p.name, p.id);
        p.file = fileFor(p.name);
    }
    auto* root = new juce::DynamicObject();
    root->setProperty("version", 1);
    root->setProperty("kind", "pack");
    root->setProperty("savedBy", "guitar-speak pack/1");
    root->setProperty("pack", p.toVar());
    const auto text = juce::JSON::toString(juce::var(root), false);

    juce::ZipFile::Builder builder;
    juce::MemoryBlock bytes(text.toRawUTF8(), text.getNumBytesAsUTF8());
    builder.addEntry(std::make_unique<juce::MemoryInputStream>(bytes, true), 9, "manifest.json", juce::Time::getCurrentTime());
    juce::TemporaryFile tmp(p.file);
    {
        juce::FileOutputStream out(tmp.getFile());
        if (!out.openedOk()) return false;
        if (!builder.writeToStream(out, nullptr)) return false;
    }
    return tmp.overwriteTargetFileWithTemporary();
}

bool PackStore::remove(const Pack& p) {
    if (p.builtIn || !p.file.existsAsFile()) return false;
    return p.file.moveToTrash() || p.file.deleteFile();
}

bool PackStore::rename(Pack& p, const std::string& newName) {
    if (p.builtIn) return false;
    const auto name = uniqueName(newName, p.id);
    const auto target = fileFor(name);
    if (p.file.existsAsFile() && target != p.file && !p.file.moveFileTo(target)) return false;
    p.name = name;
    p.file = target;
    return save(p);
}

std::optional<Pack> PackStore::import(const juce::File& src) {
    auto p = read(src);
    if (!p) return std::nullopt;
    // Same id already here: keep both, the copy gets a new id.
    for (const auto& existing : listAll())
        if (existing.id == p->id) { p->id = Pack::newId(); break; }
    p->builtIn = false;
    p->file = juce::File();
    if (!save(*p)) return std::nullopt;
    return p;
}

} // namespace guitar_dsp::app
