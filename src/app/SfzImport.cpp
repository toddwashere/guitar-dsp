#include "SfzImport.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <map>

namespace guitar_dsp::app {

namespace {
using Opcodes = std::map<std::string, std::string>;

// Splits "a=1 b=some file.wav c=3" into opcodes. Values can contain spaces
// (sample paths): a value runs until the next " name=" token.
void parseOpcodes(const juce::String& body, Opcodes& out) {
    int i = 0;
    const int n = body.length();
    while (i < n) {
        while (i < n && juce::CharacterFunctions::isWhitespace(body[i])) ++i;
        const int ks = i;
        while (i < n && body[i] != '=' && !juce::CharacterFunctions::isWhitespace(body[i])) ++i;
        if (i >= n || body[i] != '=') { while (i < n && !juce::CharacterFunctions::isWhitespace(body[i])) ++i; continue; }
        const auto key = body.substring(ks, i).toLowerCase().toStdString();
        ++i;
        const int vs = i;
        int end = n;
        // Find the next " word=" after vs.
        for (int j = vs; j < n; ++j) {
            if (!juce::CharacterFunctions::isWhitespace(body[j])) continue;
            int k = j;
            while (k < n && juce::CharacterFunctions::isWhitespace(body[k])) ++k;
            int m = k;
            while (m < n && (juce::CharacterFunctions::isLetterOrDigit(body[m]) || body[m] == '_')) ++m;
            if (m > k && m < n && body[m] == '=') { end = j; break; }
        }
        out[key] = body.substring(vs, end).trim().toStdString();
        i = end;
    }
}
}

int SfzImport::noteNumber(const juce::String& raw) {
    const auto s = raw.trim().toLowerCase();
    if (s.isEmpty()) return -1;
    if (s.containsOnly("0123456789-")) return juce::jlimit(-1, 127, s.getIntValue());
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};   // a b c d e f g
    const auto c = s[0];
    if (c < 'a' || c > 'g') return -1;
    int note = base[c - 'a'];
    int i = 1;
    if (i < s.length() && (s[i] == '#' || s[i] == 's')) { ++note; ++i; }
    else if (i < s.length() && s[i] == 'b' && i + 1 < s.length() && (s[i + 1] == '-' || juce::CharacterFunctions::isDigit(s[i + 1]))) { --note; ++i; }
    const auto oct = s.substring(i);
    if (oct.isEmpty() || !oct.containsOnly("0123456789-")) return -1;
    return juce::jlimit(0, 127, (oct.getIntValue() + 1) * 12 + note);
}

std::vector<SfzImport::Region> SfzImport::parse(const juce::String& textIn, std::string& defaultPathOut) {
    // Strip comments.
    juce::String text;
    for (auto line : juce::StringArray::fromLines(textIn)) {
        const int c = line.indexOf("//");
        text << (c >= 0 ? line.substring(0, c) : line) << "\n";
    }
    std::vector<Region> out;
    Opcodes control, global, master, group, region;
    juce::String current;   // header name
    int noteOffset = 0;

    auto flushRegion = [&] {
        Opcodes all = global;
        for (auto& [k, v] : master) all[k] = v;
        for (auto& [k, v] : group)  all[k] = v;
        for (auto& [k, v] : region) all[k] = v;
        if (all.count("sample") == 0) return;
        Region r;
        r.sample = all["sample"];
        auto num = [&](const char* k, int def) {
            if (!all.count(k)) return def;
            const int n = noteNumber(all[k]);
            return n >= 0 ? n : def;
        };
        if (all.count("key")) r.lo = r.hi = r.root = num("key", 60);
        r.lo = num("lokey", r.lo);
        r.hi = num("hikey", r.hi);
        r.root = num("pitch_keycenter", all.count("key") ? r.root : 60);   // SFZ default keycenter is 60
        r.lo = juce::jlimit(0, 127, r.lo + noteOffset); r.hi = juce::jlimit(0, 127, r.hi + noteOffset);
        r.root = juce::jlimit(0, 127, r.root + noteOffset);
        if (r.hi < r.lo) std::swap(r.lo, r.hi);
        r.lovel = all.count("lovel") ? juce::String(all["lovel"]).getIntValue() : 1;
        r.hivel = all.count("hivel") ? juce::String(all["hivel"]).getIntValue() : 127;
        r.seq = all.count("seq_position") ? juce::String(all["seq_position"]).getIntValue() : 1;
        out.push_back(r);
    };
    auto closeHeader = [&] {
        if (current == "region") flushRegion();
        if (current == "control") {
            if (control.count("note_offset")) noteOffset += juce::String(control["note_offset"]).getIntValue();
            if (control.count("octave_offset")) noteOffset += 12 * juce::String(control["octave_offset"]).getIntValue();
            if (control.count("default_path")) defaultPathOut = control["default_path"];
        }
    };

    int i = 0;
    const int n = text.length();
    while (i < n) {
        const int lt = text.indexOfChar(i, '<');
        const int body_end = lt < 0 ? n : lt;
        // Opcodes for the current header.
        const auto body = text.substring(i, body_end);
        if (current == "control") parseOpcodes(body, control);
        else if (current == "global") parseOpcodes(body, global);
        else if (current == "master") parseOpcodes(body, master);
        else if (current == "group") parseOpcodes(body, group);
        else if (current == "region") parseOpcodes(body, region);
        if (lt < 0) break;
        const int gt = text.indexOfChar(lt, '>');
        if (gt < 0) break;
        closeHeader();
        current = text.substring(lt + 1, gt).trim().toLowerCase();
        if (current == "control") control.clear();
        else if (current == "global") { global.clear(); master.clear(); group.clear(); }
        else if (current == "master") { master.clear(); group.clear(); }
        else if (current == "group") group.clear();
        if (current == "region") region.clear();
        i = gt + 1;
    }
    closeHeader();
    return out;
}

std::vector<SfzImport::Region> SfzImport::pickLayer(std::vector<Region> regions) {
    std::map<std::pair<int, int>, Region> best;
    auto score = [](const Region& r) {
        int s = 0;
        if (r.lovel <= 100 && r.hivel >= 100) s += 1000;
        s -= std::abs((r.lovel + r.hivel) / 2 - 100);
        if (r.seq <= 1) s += 500;
        return s;
    };
    for (const auto& r : regions) {
        const auto key = std::make_pair(r.lo, r.hi);
        auto it = best.find(key);
        if (it == best.end() || score(r) > score(it->second)) best[key] = r;
    }
    std::vector<Region> out;
    for (auto& [k, r] : best) out.push_back(r);
    std::sort(out.begin(), out.end(), [](const Region& a, const Region& b) { return a.lo < b.lo; });
    // Overlapping ranges (different layers that weren't caught by velocity):
    // drop any region fully inside an earlier kept one.
    std::vector<Region> clean;
    for (const auto& r : out) {
        bool inside = false;
        for (const auto& c : clean) if (r.lo >= c.lo && r.hi <= c.hi) { inside = true; break; }
        if (!inside) clean.push_back(r);
    }
    return clean;
}

std::string SfzImport::detectLicence(const juce::File& sfz) {
    for (auto dir : {sfz.getParentDirectory(), sfz.getParentDirectory().getParentDirectory()}) {
        for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*")) {
            const auto name = f.getFileName().toLowerCase();
            if (!(name.contains("licen") || name.contains("readme") || name.contains("copying"))) continue;
            if (f.getSize() > 512 * 1024) continue;
            const auto t = f.loadFileAsString().toLowerCase();
            if (t.contains("cc0") || t.contains("creative commons zero") || t.contains("public domain")) return "CC0";
            if (t.contains("cc-by-sa") || t.contains("sharealike") || t.contains("share-alike")) return "CC-BY-SA";
            if (t.contains("cc-by-nc") || t.contains("noncommercial") || t.contains("non-commercial")) return "CC-BY-NC";
            if (t.contains("cc-by") || t.contains("creative commons attribution")) return "CC-BY";
        }
    }
    return "unknown";
}

std::optional<Pack> SfzImport::load(const juce::File& sfz, double sampleRate, juce::String& error,
                                    double maxSeconds, int maxSounds) {
    std::string defaultPath;
    auto regions = pickLayer(parse(sfz.loadFileAsString(), defaultPath));
    if (regions.empty()) { error = "No playable regions in that SFZ file."; return std::nullopt; }
    if (static_cast<int>(regions.size()) > maxSounds) {
        // Keep an even spread across the range.
        std::vector<Region> thin;
        for (int i = 0; i < maxSounds; ++i)
            thin.push_back(regions[static_cast<std::size_t>(i) * regions.size() / static_cast<std::size_t>(maxSounds)]);
        regions = thin;
    }
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    Pack p;
    p.mode = Pack::Mode::Kit;
    p.name = sfz.getFileNameWithoutExtension().toStdString();
    p.unmapped = 1;   // nearest sound, pitched
    p.mix = 1.0f;
    p.licence = detectLicence(sfz);
    p.sourceUrl = sfz.getFullPathName().toStdString();
    int missing = 0;
    for (const auto& r : regions) {
        auto rel = juce::String(defaultPath + r.sample).replaceCharacter('\\', '/');
        const auto f = sfz.getParentDirectory().getChildFile(rel);
        std::unique_ptr<juce::AudioFormatReader> rd(fm.createReaderFor(f));
        if (rd == nullptr || rd->lengthInSamples <= 0) { ++missing; continue; }
        const int len = static_cast<int>(std::min<juce::int64>(rd->lengthInSamples, static_cast<juce::int64>(rd->sampleRate * maxSeconds)));
        juce::AudioBuffer<float> buf(static_cast<int>(rd->numChannels), len);
        rd->read(&buf, 0, len, 0, true, true);
        auto mono = std::make_shared<std::vector<float>>(static_cast<std::size_t>(len), 0.0f);
        for (int c = 0; c < buf.getNumChannels(); ++c)
            for (int i = 0; i < len; ++i)
                (*mono)[static_cast<std::size_t>(i)] += buf.getSample(c, i) / static_cast<float>(buf.getNumChannels());
        // Short fade at a cut end.
        if (len < rd->lengthInSamples) {
            const int fade = std::min(len, static_cast<int>(rd->sampleRate * 0.05));
            for (int i = 0; i < fade; ++i) (*mono)[static_cast<std::size_t>(len - 1 - i)] *= static_cast<float>(i) / static_cast<float>(fade);
        }
        Pack::KitSound k;
        k.name = f.getFileNameWithoutExtension().toStdString();
        k.lo = r.lo; k.hi = r.hi; k.root = r.root;
        k.followPitch = true;
        k.sampleRate = rd->sampleRate;
        if (sampleRate > 0.0 && std::abs(rd->sampleRate - sampleRate) >= 1.0) {
            const double step = rd->sampleRate / sampleRate;
            const auto n = static_cast<std::size_t>(static_cast<double>(mono->size() - 1) / step);
            auto y = std::make_shared<std::vector<float>>(n);
            for (std::size_t i = 0; i < n; ++i) {
                const double pos = static_cast<double>(i) * step;
                const auto j = static_cast<std::size_t>(pos);
                const float fr = static_cast<float>(pos - static_cast<double>(j));
                (*y)[i] = (*mono)[j] + fr * ((*mono)[std::min(j + 1, mono->size() - 1)] - (*mono)[j]);
            }
            mono = y;
            k.sampleRate = sampleRate;
        }
        k.samples = mono;
        k.source = rel.toStdString();
        p.sounds.push_back(std::move(k));
    }
    if (p.sounds.empty()) {
        error = "Couldn't read the samples it points to (" + juce::String(missing) + " missing).";
        return std::nullopt;
    }
    if (missing > 0) error = juce::String(missing) + " samples couldn't be read and were skipped.";
    return p;
}

} // namespace guitar_dsp::app
