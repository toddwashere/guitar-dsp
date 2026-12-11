#include "PackStore.h"
#include "util/ProductName.h"

#include <cmath>

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <random>

namespace guitar_dsp::app {
namespace {
// Kit audio files are named for people: the root note when the sound follows
// pitch or sits on one note (A3.wav), otherwise a cleaned-up sound name
// (hey.wav). Clashes get -2, -3... Everything lives under sounds/.
juce::String noteName(int midi) {
    static const char* names[] = { "C","Cs","D","Ds","E","F","Fs","G","Gs","A","As","B" };
    return juce::String(names[((midi % 12) + 12) % 12]) + juce::String(midi / 12 - 1);
}
std::vector<juce::String> kitFileNames(const std::vector<Pack::KitSound>& sounds) {
    std::vector<juce::String> out;
    juce::StringArray used;
    std::vector<std::pair<const void*, juce::String>> shared;   // one file per recording
    for (const auto& k : sounds) {
        if (k.samples != nullptr) {
            auto it = std::find_if(shared.begin(), shared.end(), [&](const auto& e) { return e.first == k.samples.get(); });
            if (it != shared.end()) { out.push_back(it->second); continue; }
        }
        juce::String base;
        if (k.followPitch || k.lo == k.hi) base = noteName(k.root);
        if (base.isEmpty()) {
            base = juce::File::createLegalFileName(juce::String(k.name)).replaceCharacter(' ', '_').toLowerCase();
            if (base.isEmpty()) base = "sound";
        }
        juce::String name = base; int n = 2;
        while (used.contains(name, true)) name = base + "-" + juce::String(n++);
        used.add(name);
        out.push_back("sounds/" + name + ".wav");
        if (k.samples != nullptr) shared.emplace_back(k.samples.get(), out.back());
    }
    return out;
}
}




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
    switch (m) { case Mode::Sing: return "sing"; case Mode::Talk: return "talk"; case Mode::Synth: return "synth"; case Mode::Kit: return "kit"; }
    return "sing";
}

std::optional<Pack::Mode> Pack::modeFromName(const juce::String& s) {
    if (s == "sing") return Mode::Sing;
    if (s == "talk") return Mode::Talk;
    if (s == "synth") return Mode::Synth;
    if (s == "kit") return Mode::Kit;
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
    } else if (mode == Mode::Kit) {
        juce::Array<juce::var> arr;
        const auto files = kitFileNames(sounds);
        for (std::size_t i = 0; i < sounds.size(); ++i) {
            const auto& k = sounds[i];
            auto* so = new juce::DynamicObject();
            so->setProperty("name", juce::String(k.name));
            so->setProperty("lo", k.lo); so->setProperty("hi", k.hi); so->setProperty("root", k.root);
            so->setProperty("followPitch", k.followPitch);
            so->setProperty("gain", k.gain);
            so->setProperty("source", juce::String(k.source));
            so->setProperty("file", files[i]);
            so->setProperty("note", noteName(k.root));   // for people reading the manifest
            if (k.hasLoop()) { so->setProperty("loopStart", k.loopStart); so->setProperty("loopEnd", k.loopEnd); }
            if (k.gm >= 0) so->setProperty("gm", k.gm);
            if (k.recordedRoot >= 0) so->setProperty("recordedRoot", k.recordedRoot);
            if (auto* x = k.extra.getDynamicObject())
                for (const auto& nv : x->getProperties())
                    if (!so->hasProperty(nv.name)) so->setProperty(nv.name, nv.value);
            arr.add(juce::var(so));
        }
        o->setProperty("sounds", arr);
        o->setProperty("unmapped", unmapped);
        o->setProperty("tone", tone);
        o->setProperty("wah", wah);
        o->setProperty("glide", glide);
        o->setProperty("glideMs", glideMs);
        o->setProperty("legato", legato);
        o->setProperty("followLevel", followLevel);
        o->setProperty("letRing", letRing);
        o->setProperty("sourceUrl", juce::String(sourceUrl));
    } else {
        auto* sy = new juce::DynamicObject();
        static const char* sounds[audio::GuitarSynth::kSoundCount] = {"saw", "square", "soft", "vocal", "talkbox"};
        sy->setProperty("sound", sounds[juce::jlimit(0, audio::GuitarSynth::kSoundCount - 1, static_cast<int>(synth.sound))]);
        sy->setProperty("tone", synth.tone);   sy->setProperty("drive", synth.drive);
        sy->setProperty("glide", synth.glide); sy->setProperty("space", synth.space);
        sy->setProperty("wah", synth.wah);     sy->setProperty("talk", synth.talk);
        sy->setProperty("sub", synth.sub);
        o->setProperty("synth", juce::var(sy));
    }
    if (!previewFile.empty()) {
        auto* pv = new juce::DynamicObject();
        pv->setProperty("file", juce::String(previewFile));
        pv->setProperty("seconds", std::round(previewSeconds * 10.0) / 10.0);
        pv->setProperty("format", "mp3");
        o->setProperty("preview", juce::var(pv));
    }
    // Fields this app doesn't edit (kit format v2 and later): back as they were.
    if (auto* x = extra.getDynamicObject())
        for (const auto& nv : x->getProperties())
            if (!o->hasProperty(nv.name)) o->setProperty(nv.name, nv.value);
    return juce::var(o);
}

namespace {
// Manifest keys Pack reads itself; everything else goes to `extra`.
bool isKnownPackKey(const juce::Identifier& k) {
    static const char* known[] = { "id", "name", "mode", "mix", "sensitivityDb", "author", "licence", "version",
                                   "voiceIndex", "voiceLabel", "vowelMask", "text", "sounds", "unmapped", "tone",
                                   "wah", "glide", "glideMs", "legato", "followLevel", "letRing", "sourceUrl",
                                   "synth", "preview" };
    for (auto* s : known) if (k.toString() == s) return true;
    return false;
}
bool isKnownSoundKey(const juce::Identifier& k) {
    static const char* known[] = { "name", "lo", "hi", "root", "followPitch", "gain", "source", "file", "note",
                                   "loopStart", "loopEnd", "gm", "recordedRoot" };
    for (auto* s : known) if (k.toString() == s) return true;
    return false;
}
juce::var unknownProps(juce::DynamicObject& o, bool (*known)(const juce::Identifier&)) {
    juce::DynamicObject::Ptr x;
    for (const auto& nv : o.getProperties())
        if (!known(nv.name)) {
            if (x == nullptr) x = new juce::DynamicObject();
            x->setProperty(nv.name, nv.value);
        }
    return x != nullptr ? juce::var(x.get()) : juce::var();
}
// Untrusted number -> int in [lo, hi], or def.
int intIn(const juce::var& v, int lo, int hi, int def) {
    if (v.isVoid() || v.isString()) return def;
    const double x = static_cast<double>(v);
    return std::isfinite(x) && x >= lo && x <= hi ? static_cast<int>(x) : def;
}
juce::var playObj(const juce::var& extra) { return extra.getProperty("play", {}); }
} // namespace

void Pack::carryLicenceFrom(const Pack& o) {
    licence = o.licence;
    const auto src = o.extra.getProperty("sourceLicence", {});
    if (src.isVoid()) return;
    // Clone: the object may be shared with the pack this one was copied from.
    extra = extra.getDynamicObject() != nullptr ? extra.clone() : juce::var(new juce::DynamicObject());
    extra.getDynamicObject()->setProperty("sourceLicence", src);
}

void Pack::setShippedLicence(const std::string& specLicence, const std::string& sourceLicence) {
    licence = kGuitarSpeechContentLicence;
    const std::string src = !sourceLicence.empty() ? sourceLicence
                          : specLicence != kGuitarSpeechContentLicence ? specLicence : std::string();
    if (src.empty()) return;
    // Clone: the object may be shared with the pack this one was copied from.
    extra = extra.getDynamicObject() != nullptr ? extra.clone() : juce::var(new juce::DynamicObject());
    extra.getDynamicObject()->setProperty("sourceLicence", juce::String(src));
}

bool Pack::licenceAllowsSharing(const std::string& l) {
    return l != kGuitarSpeechContentLicence && l != "unknown" && l.find("NC") == std::string::npos;
}

std::string Pack::kitType() const     { return extra.getProperty("kitType", "").toString().toStdString(); }
std::string Pack::category() const    { return extra.getProperty("category", "").toString().toStdString(); }
std::string Pack::description() const { return extra.getProperty("description", "").toString().toStdString(); }
bool Pack::sustainHold() const        { return playObj(extra).getProperty("sustain", "").toString() == "hold"; }
float Pack::releaseMs() const {
    const auto v = playObj(extra).getProperty("releaseMs", {});
    const double x = v.isVoid() || v.isString() ? 150.0 : static_cast<double>(v);
    return std::isfinite(x) ? static_cast<float>(juce::jlimit(10.0, 3000.0, x)) : 150.0f;
}
std::vector<std::vector<int>> Pack::chokeGroups() const {
    std::vector<std::vector<int>> out;
    if (auto* groups = playObj(extra).getProperty("chokeGroups", {}).getArray())
        for (const auto& g : *groups) {
            if (out.size() >= 16) break;
            std::vector<int> keys;
            if (auto* a = g.getArray())
                for (const auto& k : *a) {
                    const int key = intIn(k, 0, 127, -1);
                    if (key >= 0 && keys.size() < 16) keys.push_back(key);
                }
            if (keys.size() >= 2) out.push_back(std::move(keys));
        }
    return out;
}
int Pack::soundForGm(int gmKey) const {
    if (gmKey < 0) return -1;
    for (std::size_t i = 0; i < sounds.size(); ++i)
        if (sounds[i].gm == gmKey) return static_cast<int>(i);
    return -1;
}
juce::int64 Pack::soundsFingerprint() const {
    juce::String s;
    for (const auto& k : sounds)
        s << k.lo << ',' << k.hi << ',' << k.root << ',' << (int) k.followPitch << ',' << juce::String(k.gain, 3) << ','
          << juce::String::toHexString((juce::pointer_sized_int) k.samples.get()) << ';';
    return s.hashCode64();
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
    p.unmapped = juce::jlimit(0, 3, static_cast<int>(num("unmapped", 0)));
    p.tone = static_cast<float>(juce::jlimit(0.0, 1.0, num("tone", 1.0)));
    p.wah  = static_cast<float>(juce::jlimit(0.0, 1.0, num("wah", 0.0)));
    p.glide = o->hasProperty("glide") && static_cast<bool>(o->getProperty("glide"));
    p.glideMs = static_cast<float>(juce::jlimit(1.0, 500.0, num("glideMs", 12.0)));
    p.legato = o->hasProperty("legato") && static_cast<bool>(o->getProperty("legato"));
    p.followLevel = o->hasProperty("followLevel") && static_cast<bool>(o->getProperty("followLevel"));
    p.letRing = o->hasProperty("letRing") && static_cast<bool>(o->getProperty("letRing"));
    p.sourceUrl = o->getProperty("sourceUrl").toString().toStdString();
    if (auto* arr = o->getProperty("sounds").getArray()) {
        for (const auto& sv : *arr) {
            auto* so = sv.getDynamicObject();
            if (so == nullptr) continue;
            KitSound k;
            k.name = so->getProperty("name").toString().toStdString();
            auto n = [so](const char* key, double def) { return so->hasProperty(key) ? static_cast<double>(so->getProperty(key)) : def; };
            // Untrusted numbers: clamp before converting (huge or NaN doubles don't fit an int).
            auto note = [&n](const char* field, int def) {
                const double x = n(field, def);
                return std::isfinite(x) ? juce::jlimit(0, 127, static_cast<int>(juce::jlimit(-1.0, 200.0, x))) : def;
            };
            k.lo = note("lo", 40);
            k.hi = juce::jmax(k.lo, note("hi", k.lo));
            k.root = note("root", k.lo);
            k.followPitch = so->hasProperty("followPitch") ? static_cast<bool>(so->getProperty("followPitch")) : true;
            k.gain = static_cast<float>(n("gain", 1.0));
            k.source = so->getProperty("source").toString().toStdString();
            {   // v2: loop frames (checked against the audio once it is read), GM key, recorded pitch
                const auto ls = so->getProperty("loopStart"), le = so->getProperty("loopEnd");
                const double a = ls.isVoid() || ls.isString() ? -1.0 : static_cast<double>(ls);
                const double b = le.isVoid() || le.isString() ? -1.0 : static_cast<double>(le);
                if (std::isfinite(a) && std::isfinite(b) && a >= 0.0 && b > a && b < 1.0e9) {
                    k.loopStart = static_cast<juce::int64>(a);
                    k.loopEnd = static_cast<juce::int64>(b);
                }
            }
            k.gm = intIn(so->getProperty("gm"), 0, 127, -1);
            k.recordedRoot = intIn(so->getProperty("recordedRoot"), 0, 127, -1);
            k.extra = unknownProps(*so, isKnownSoundKey);
            p.sounds.push_back(std::move(k));
        }
    }
    if (auto* sy = o->getProperty("synth").getDynamicObject()) {
        const auto snd = sy->getProperty("sound").toString();
        p.synth.sound = snd == "square" ? audio::GuitarSynth::Sound::Square
                      : snd == "soft"   ? audio::GuitarSynth::Sound::Soft
                      : snd == "vocal"  ? audio::GuitarSynth::Sound::Vocal
                      : snd == "talkbox" ? audio::GuitarSynth::Sound::TalkBox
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
    if (auto* pv = o->getProperty("preview").getDynamicObject()) {
        // A plain file name inside the zip, nothing else (no folders, no "..").
        const auto file = pv->getProperty("file").toString();
        const auto secs = pv->getProperty("seconds");
        const double s = secs.isVoid() || secs.isString() ? 0.0 : static_cast<double>(secs);
        if (file.isNotEmpty() && file.length() <= 100 && file.containsOnly("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")
            && !file.startsWith(".") && file.endsWithIgnoreCase(".mp3") && std::isfinite(s) && s > 0.0
            && s <= PackStore::kMaxPreviewSeconds) {
            p.previewFile = file.toStdString();
            p.previewSeconds = s;
        }
    }
    p.extra = unknownProps(*o, isKnownPackKey);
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
        case Mode::Kit: {
            if (unmapped != o.unmapped || sounds.size() != o.sounds.size()) return false;
            if (std::abs(tone - o.tone) > 0.01f || std::abs(wah - o.wah) > 0.01f || glide != o.glide
                || legato != o.legato || followLevel != o.followLevel || letRing != o.letRing || std::abs(glideMs - o.glideMs) > 0.5f) return false;
            for (std::size_t i = 0; i < sounds.size(); ++i) {
                const auto& a = sounds[i]; const auto& b = o.sounds[i];
                if (a.name != b.name || a.lo != b.lo || a.hi != b.hi || a.root != b.root
                    || a.followPitch != b.followPitch || std::abs(a.gain - b.gain) > 0.01f || a.samples != b.samples)
                    return false;
            }
            return true;
        }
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
        .getChildFile(guitar_dsp::kProductName).getChildFile("Sounds");
#endif
}

// Kits can now arrive from anyone (AirDrop, Messages, downloads: design doc
// D23.2), so a file is treated as untrusted: size caps before anything is
// unpacked (no zip bombs), sounds are read by the names in the manifest into
// memory only (nothing is written out, so no path tricks), and every value is
// clamped to a sane range.
namespace {
constexpr juce::int64 kMaxKitFileBytes   = 300LL * 1024 * 1024;   // whole .gspeak
constexpr juce::int64 kMaxManifestBytes  = 2LL * 1024 * 1024;
constexpr juce::int64 kMaxSoundBytes     = 64LL * 1024 * 1024;    // one WAV, unpacked
constexpr std::size_t kMaxSounds         = 256;
constexpr juce::int64 kMaxTotalSamples   = 48000LL * 60 * 20;     // 20 min of audio in all

void sanitise(Pack& p) {
    if (p.sounds.size() > kMaxSounds) p.sounds.resize(kMaxSounds);
    auto note = [](int n) { return juce::jlimit(0, 127, n); };
    for (auto& s : p.sounds) {
        s.lo = note(s.lo); s.hi = note(s.hi); s.root = note(s.root);
        if (s.hi < s.lo) std::swap(s.lo, s.hi);
        if (!std::isfinite(s.gain)) s.gain = 1.0f;
        s.gain = juce::jlimit(0.0f, 8.0f, s.gain);
        if (s.name.size() > 200) s.name.resize(200);
    }
    if (p.name.size() > 200) p.name.resize(200);
    if (!std::isfinite(p.tone)) p.tone = 1.0f;
    if (!std::isfinite(p.wah)) p.wah = 0.0f;
    p.tone = juce::jlimit(0.0f, 1.0f, p.tone);
    p.wah = juce::jlimit(0.0f, 1.0f, p.wah);
    if (!std::isfinite(p.glideMs)) p.glideMs = 12.0f;
    p.glideMs = juce::jlimit(0.0f, 2000.0f, p.glideMs);
}
} // namespace

std::optional<Pack> PackStore::read(const juce::File& f, bool withAudio) {
    if (!f.existsAsFile() || f.getSize() > kMaxKitFileBytes) return std::nullopt;
    juce::ZipFile zip(f);
    const auto* entry = zip.getEntry("manifest.json");
    if (entry == nullptr || entry->uncompressedSize > kMaxManifestBytes) return std::nullopt;
    std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(*entry));
    if (in == nullptr) return std::nullopt;
    const auto json = juce::JSON::parse(in->readEntireStreamAsString());
    auto p = Pack::fromVar(json.getProperty("pack", {}));
    if (!p) return p;
    p->file = f;
    sanitise(*p);
    if (!p->previewFile.empty()) {   // the size comes from the zip directory: no reading
        const auto* pe = zip.getEntry(juce::String(p->previewFile));
        if (pe == nullptr || pe->uncompressedSize <= 0 || pe->uncompressedSize > kMaxPreviewBytes) p->previewFile.clear();
        else p->previewBytes = pe->uncompressedSize;
    }
    juce::int64 totalSamples = 0;
    if (p->mode == Pack::Mode::Kit && withAudio) {
        const auto* arr = json.getProperty("pack", {}).getProperty("sounds", {}).getArray();
        juce::WavAudioFormat wav;
        struct Decoded { juce::String name; std::shared_ptr<const std::vector<float>> mono; double sr; int bits; int len; };
        std::vector<Decoded> decoded;   // entries sharing a file share its samples
        for (std::size_t i = 0; i < p->sounds.size(); ++i) {
            juce::String name = "sounds/" + juce::String(static_cast<int>(i)) + ".wav";
            if (arr != nullptr && static_cast<int>(i) < arr->size())
                name = (*arr)[static_cast<int>(i)].getProperty("file", name).toString();
            if (auto it = std::find_if(decoded.begin(), decoded.end(), [&](const Decoded& d) { return d.name == name; });
                it != decoded.end()) {
                auto& k = p->sounds[i];
                k.samples = it->mono; k.loadedSamples = it->mono.get(); k.sampleRate = it->sr; k.bitsPerSample = it->bits;
                if (k.hasLoop() && (k.loopEnd > it->len || k.loopStart >= k.loopEnd)) k.loopStart = k.loopEnd = -1;
                continue;
            }
            const auto* e = zip.getEntry(name);
            if (e == nullptr || e->uncompressedSize > kMaxSoundBytes) continue;
            std::unique_ptr<juce::InputStream> s(zip.createStreamForEntry(*e));
            if (s == nullptr) continue;
            juce::MemoryBlock mb; s->readIntoMemoryBlock(mb);
            std::unique_ptr<juce::AudioFormatReader> r(wav.createReaderFor(new juce::MemoryInputStream(mb, true), true));
            if (r == nullptr || r->lengthInSamples <= 0) continue;
            if (r->numChannels < 1 || r->numChannels > 8 || !(r->sampleRate >= 8000.0 && r->sampleRate <= 384000.0)) continue;
            const int len = static_cast<int>(std::min<juce::int64>({ r->lengthInSamples, 48000LL * 60,
                                                                    kMaxTotalSamples - totalSamples }));
            if (len <= 0) break;
            totalSamples += len;
            juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len);
            r->read(&buf, 0, len, 0, true, true);
            auto mono = std::make_shared<std::vector<float>>(static_cast<std::size_t>(len), 0.0f);
            for (int c = 0; c < buf.getNumChannels(); ++c)
                for (int j = 0; j < len; ++j) (*mono)[static_cast<std::size_t>(j)] += buf.getSample(c, j) / static_cast<float>(buf.getNumChannels());
            auto& k = p->sounds[i];
            k.samples = mono;
            k.loadedSamples = mono.get();
            k.sampleRate = r->sampleRate;
            k.bitsPerSample = static_cast<int>(r->bitsPerSample);
            // Loop points must sit inside the sound (D23.2: untrusted numbers).
            if (k.hasLoop() && (k.loopEnd > len || k.loopStart >= k.loopEnd)) k.loopStart = k.loopEnd = -1;
            decoded.push_back({name, mono, r->sampleRate, k.bitsPerSample, len});
        }
        if (p->hasPreview()) {
            if (const auto* pe = zip.getEntry(juce::String(p->previewFile))) {
                std::unique_ptr<juce::InputStream> s(zip.createStreamForEntry(*pe));
                if (s != nullptr) {
                    auto mb = std::make_shared<juce::MemoryBlock>();
                    s->readIntoMemoryBlock(*mb, kMaxPreviewBytes);
                    if (mb->getSize() > 0) p->preview = mb;
                }
            }
            p->previewFor = p->soundsFingerprint();
        }
    }
    return p;
}

std::shared_ptr<const juce::MemoryBlock> PackStore::readPreview(const juce::File& f) {
    auto p = read(f, false);
    if (!p || !p->hasPreview()) return nullptr;
    juce::ZipFile zip(f);
    const auto* pe = zip.getEntry(juce::String(p->previewFile));
    if (pe == nullptr || pe->uncompressedSize > kMaxPreviewBytes) return nullptr;
    std::unique_ptr<juce::InputStream> s(zip.createStreamForEntry(*pe));
    if (s == nullptr) return nullptr;
    auto mb = std::make_shared<juce::MemoryBlock>();
    s->readIntoMemoryBlock(*mb, kMaxPreviewBytes);
    return mb->getSize() > 0 ? mb : nullptr;
}

std::shared_ptr<const std::vector<float>> PackStore::decodePreview(const juce::MemoryBlock& bytes, double sampleRate) {
    if (bytes.getSize() == 0 || static_cast<juce::int64>(bytes.getSize()) > kMaxPreviewBytes || !(sampleRate >= 8000.0)) return nullptr;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(std::make_unique<juce::MemoryInputStream>(bytes, false)));
    if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels < 1 || r->numChannels > 8
        || !(r->sampleRate >= 8000.0 && r->sampleRate <= 384000.0)) return nullptr;
    const int len = static_cast<int>(std::min<juce::int64>(r->lengthInSamples, static_cast<juce::int64>(r->sampleRate * kMaxPreviewSeconds)));
    juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len);
    if (!r->read(&buf, 0, len, 0, true, true)) return nullptr;
    std::vector<float> mono(static_cast<std::size_t>(len), 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
        for (int j = 0; j < len; ++j) mono[static_cast<std::size_t>(j)] += buf.getSample(c, j) / static_cast<float>(buf.getNumChannels());
    if (std::abs(r->sampleRate - sampleRate) < 0.5) return std::make_shared<const std::vector<float>>(std::move(mono));
    // Linear resample to the engine rate (a listening demo, not a kit sound).
    const double step = r->sampleRate / sampleRate;
    const auto n = static_cast<std::size_t>(static_cast<double>(mono.size() - 1) / step);
    auto out = std::make_shared<std::vector<float>>(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double pos = static_cast<double>(i) * step;
        const auto j = static_cast<std::size_t>(pos);
        const float f = static_cast<float>(pos - static_cast<double>(j));
        (*out)[i] = mono[j] + f * (mono[std::min(j + 1, mono.size() - 1)] - mono[j]);
    }
    return out;
}

std::vector<Pack> PackStore::listAll() const {
    std::vector<Pack> out;
    for (const auto& f : folder_.findChildFiles(juce::File::findFiles, false, "*.gspeak"))
        if (auto p = read(f, false)) out.push_back(std::move(*p));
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
    if (p.mode == Pack::Mode::Kit) {
        // Preview: kept only while the kit still sounds like it. Edited sounds
        // or note mapping (fingerprint changed since it was read) drop it.
        if (!p.previewFile.empty() && p.preview == nullptr && p.previewFor == 0 && p.file.existsAsFile())
            p.preview = readPreview(p.file);   // e.g. a kit read without audio, being renamed
        if (p.previewFor != 0 && p.previewFor != p.soundsFingerprint()) p.preview = nullptr;
        if (p.preview == nullptr || p.preview->getSize() == 0) { p.previewFile.clear(); p.previewBytes = 0; p.previewSeconds = 0.0; }
        else { p.previewBytes = static_cast<juce::int64>(p.preview->getSize()); p.previewFor = p.soundsFingerprint(); }
        for (auto& k : p.sounds) {
            // A replaced or trimmed recording no longer matches its loop points.
            const bool replaced = k.loadedSamples != nullptr && k.samples.get() != k.loadedSamples;
            const auto len = k.samples ? static_cast<juce::int64>(k.samples->size()) : 0;
            if (replaced || (k.hasLoop() && len > 0 && k.loopEnd > len)) k.loopStart = k.loopEnd = -1;
        }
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
    if (p.mode == Pack::Mode::Kit) {
        juce::WavAudioFormat wav;
        const auto files = kitFileNames(p.sounds);
        for (std::size_t i = 0; i < p.sounds.size(); ++i) {
            const auto& k = p.sounds[i];
            if (!k.samples || k.samples->empty()) continue;
            if (std::find(files.begin(), files.begin() + static_cast<std::ptrdiff_t>(i), files[i]) != files.begin() + static_cast<std::ptrdiff_t>(i))
                continue;   // same recording as an earlier zone: already written
            juce::MemoryBlock mb;
            {
                // Each sound keeps the bit depth it came with (16-bit kit samples
                // stay 16-bit, no bigger file); new recordings are 24-bit.
                const int bits = k.bitsPerSample == 16 || k.bitsPerSample == 32 ? k.bitsPerSample : 24;
                std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream>(mb, false);
                auto w = wav.createWriterFor(out, juce::AudioFormatWriterOptions{}
                                                      .withSampleRate(k.sampleRate).withNumChannels(1).withBitsPerSample(bits));
                if (w == nullptr) continue;
                const float* chans[1] = { k.samples->data() };
                w->writeFromFloatArrays(chans, 1, static_cast<int>(k.samples->size()));
            }
            builder.addEntry(std::make_unique<juce::MemoryInputStream>(mb, true), 0,
                             files[i], juce::Time::getCurrentTime());
        }
        if (p.preview != nullptr && !p.previewFile.empty())   // mp3 is already compressed: stored
            builder.addEntry(std::make_unique<juce::MemoryInputStream>(*p.preview, false), 0,
                             juce::String(p.previewFile), juce::Time::getCurrentTime());
    }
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
