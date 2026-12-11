#include "KitEditorView.h"
#include "TapGuard.h"

#include "KitUi.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>

namespace guitar_dsp::app {

using namespace kitui;

namespace {
constexpr int kBarLo = 40, kBarHi = 88;   // E2..E6
constexpr int kFrets = 12;
}

KitEditorView::KitEditorView(PluginProcessor& p, std::function<void(const Pack&)> onChange, std::function<void()> onClose)
    : processor_(p), onChange_(std::move(onChange)), onClose_(std::move(onClose)) {
    setWantsKeyboardFocus(true);
    recorder_ = std::make_unique<RecorderView>(p,
        [this](Pack::KitSound k) {
            if (pendingNote_ >= 0) {              // tapped "+" on a fret: it goes there
                k.lo = k.hi = pendingNote_;
                if (!k.followPitch) k.root = pendingNote_;
                pendingNote_ = -1;
                addSound_(std::move(k), false);
            } else {
                const bool assign = !k.followPitch;   // as-recorded sounds: pick their note now
                addSound_(std::move(k), assign);
            }
            grabKeyboardFocus();
        },
        [this] { pendingNote_ = -1; grabKeyboardFocus(); });
    recorder_->onImport = [this] { importFile_(); };
    addChildComponent(*recorder_);
}

KitEditorView::~KitEditorView() = default;

void KitEditorView::open(const Pack& kit, bool startByAdding) {
    kit_ = kit;
    selected_ = kit_.sounds.empty() ? -1 : 0;
    assigning_ = -1;
    listScroll_ = 0.0f;
    recorder_->setVisible(false);
    startTimerHz(30);
    resized();
    repaint();
    if (startByAdding && kit_.sounds.empty()) {
        juce::Component::SafePointer<KitEditorView> safe(this);
        juce::MessageManager::callAsync([safe] { if (safe != nullptr) safe->addSoundMenu_(); });
    }
}

void KitEditorView::changed_() {
    if (onChange_) onChange_(kit_);
    resized();
    repaint();
}

int KitEditorView::soundAt_(int midi) const {
    for (int i = static_cast<int>(kit_.sounds.size()) - 1; i >= 0; --i) {
        const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
        if (midi >= k.lo && midi <= k.hi) return i;
    }
    return -1;
}

void KitEditorView::play_(int i) {
    if (i < 0 || i >= static_cast<int>(kit_.sounds.size())) return;
    const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
    if (!k.samples || k.samples->empty()) return;
    processor_.previewSamples(toClip(k), 0, k.samples->size());
}

// ---------------------------------------------------------------------------
void KitEditorView::timerCallback() {
    if (assigning_ < 0) return;
    repaint(assignPanel_.withHeight(90));   // listening pulse
    const int midi = processor_.detectedNoteMidi();
    if (midi < 0) { sawGap_ = true; candidate_ = -1; candidateTicks_ = 0; return; }
    if (midi != candidate_) { candidate_ = midi; candidateTicks_ = 0; }
    if (++candidateTicks_ != 3) return;            // ~100 ms on the same note
    const bool newNote = sawGap_ || (midi != heardLo_ && midi != heardHi_);
    if (!newNote) return;
    sawGap_ = false;
    if (rangeMode_ && heardLo_ >= 0) heardHi_ = midi;
    else { heardLo_ = midi; heardHi_ = -1; }
    repaint();
}

void KitEditorView::startAssign_(int i) {
    if (i < 0 || i >= static_cast<int>(kit_.sounds.size())) return;
    assigning_ = i; selected_ = i;
    heardLo_ = heardHi_ = -1; rangeMode_ = false;
    candidate_ = -1; candidateTicks_ = 0; sawGap_ = true;
    resized(); repaint();
}

void KitEditorView::commitAssign_() {
    if (assigning_ < 0 || heardLo_ < 0) return;
    auto& k = kit_.sounds[static_cast<std::size_t>(assigning_)];
    const int a = heardHi_ >= 0 ? std::min(heardLo_, heardHi_) : heardLo_;
    const int b = heardHi_ >= 0 ? std::max(heardLo_, heardHi_) : heardLo_;
    k.lo = a; k.hi = b;
    // A sound played as recorded has no meaningful root; keep it on its note.
    if (!k.followPitch) k.root = a;
    assigning_ = -1;
    changed_();
}

void KitEditorView::cancelAssign_() { assigning_ = -1; resized(); repaint(); }

// ---------------------------------------------------------------------------
void KitEditorView::addSound_(Pack::KitSound k, bool assignAfter) {
    kit_.sounds.push_back(std::move(k));
    selected_ = static_cast<int>(kit_.sounds.size()) - 1;
    changed_();
    if (assignAfter) startAssign_(selected_);
}

void KitEditorView::startRecorder_(bool matchPitch) {
    int suggest = 57;
    if (!kit_.sounds.empty()) suggest = std::min(96, kit_.sounds.back().hi + 1);
    recorder_->open(suggest, {}, matchPitch);
    recorder_->setBounds(getLocalBounds());
    recorder_->setVisible(true);
    recorder_->toFront(true);
    recorder_->grabKeyboardFocus();
}

void KitEditorView::importFile_() {
    chooser_ = std::make_unique<juce::FileChooser>("Import a sound",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf");
    juce::Component::SafePointer<KitEditorView> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& fc) {
            if (safe == nullptr) return;
            const auto f = fc.getResult();
            if (!f.existsAsFile()) return;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
            if (r == nullptr || r->lengthInSamples <= 0) {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Can't open that file",
                    "It isn't an audio file this app can read.");
                return;
            }
            const int len = static_cast<int>(std::min<juce::int64>(r->lengthInSamples, static_cast<juce::int64>(r->sampleRate * 20.0)));
            juce::AudioBuffer<float> buf(static_cast<int>(r->numChannels), len);
            r->read(&buf, 0, len, 0, true, true);
            std::vector<float> mono(static_cast<std::size_t>(len), 0.0f);
            for (int c = 0; c < buf.getNumChannels(); ++c)
                for (int i = 0; i < len; ++i)
                    mono[static_cast<std::size_t>(i)] += buf.getSample(c, i) / static_cast<float>(buf.getNumChannels());
            const double sr = safe->processor_.recordingSampleRate();
            auto trimmed = trimTake(resample(mono, r->sampleRate, sr), sr);
            if (trimmed.empty()) return;
            Pack::KitSound k;
            k.name = f.getFileNameWithoutExtension().toStdString();
            k.followPitch = false;
            k.sampleRate = sr;
            k.samples = std::make_shared<std::vector<float>>(std::move(trimmed));
            k.source = f.getFileName().toStdString();
            int note = 40;
            for (const auto& s : safe->kit_.sounds) note = std::max(note, s.hi + 1);
            const bool placed = safe->pendingNote_ >= 0;
            k.lo = k.hi = k.root = placed ? safe->pendingNote_ : std::min(note, 96);
            safe->pendingNote_ = -1;
            safe->addSound_(std::move(k), !placed);
        });
}

void KitEditorView::renameSound_(int i) {
    dialog_ = std::make_unique<juce::AlertWindow>("Rename sound", "", juce::MessageBoxIconType::NoIcon, this);
    dialog_->addTextEditor("name", juce::String(kit_.sounds[static_cast<std::size_t>(i)].name), "Name");
    dialog_->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog_->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<KitEditorView> safe(this);
    dialog_->enterModalState(true, juce::ModalCallbackFunction::create([safe, i](int result) {
        if (safe == nullptr || safe->dialog_ == nullptr) return;
        const auto name = safe->dialog_->getTextEditorContents("name").trim();
        if (result == 1 && name.isNotEmpty() && i < static_cast<int>(safe->kit_.sounds.size())) {
            safe->kit_.sounds[static_cast<std::size_t>(i)].name = name.toStdString();
            safe->changed_();
        }
    }), false);
}

void KitEditorView::addAtNoteMenu_(int midi) {
    juce::PopupMenu m;
    m.addSectionHeader("Add a sound on " + noteName(midi));
    m.addItem(juce::String::fromUTF8("Record, matching ") + noteName(midi) + juce::String::fromUTF8("\xe2\x80\xa6"), [this, midi] {
        pendingNote_ = midi;
        recorder_->open(midi, {}, true);
        recorder_->setBounds(getLocalBounds()); recorder_->setVisible(true); recorder_->toFront(true); recorder_->grabKeyboardFocus();
    });
    m.addItem(juce::String::fromUTF8("Record any word or sound\xe2\x80\xa6"), [this, midi] {
        pendingNote_ = midi;
        recorder_->open(midi, {}, false);
        recorder_->setBounds(getLocalBounds()); recorder_->setVisible(true); recorder_->toFront(true); recorder_->grabKeyboardFocus();
    });
    m.addItem(juce::String::fromUTF8("Import a sound file\xe2\x80\xa6"), [this, midi] { pendingNote_ = midi; importFile_(); });
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

void KitEditorView::addSoundMenu_() {
    juce::PopupMenu m;
    m.addItem(juce::String::fromUTF8("Record, matching a pitch\xe2\x80\xa6"), [this] { startRecorder_(true); });
    m.addItem(juce::String::fromUTF8("Record any word or sound\xe2\x80\xa6"), [this] { startRecorder_(false); });
    m.addItem(juce::String::fromUTF8("Import a sound file\xe2\x80\xa6"), [this] { importFile_(); });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(bottomRight_)));
}

void KitEditorView::unmappedMenu_() {
    juce::PopupMenu m;
    m.addSectionHeader("Notes with no sound");
    for (int u = 0; u < 4; ++u)
        m.addItem(juce::String(unmappedLabel(u)) + juce::String::fromUTF8(" \xc2\xb7 ") + unmappedSub(u), true,
                  kit_.unmapped == u, [this, u] { kit_.unmapped = u; changed_(); });
    m.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(bottomLeft_)));
}

void KitEditorView::soundMenu_(int i) {
    if (i < 0 || i >= static_cast<int>(kit_.sounds.size())) return;
    selected_ = i;
    const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
    juce::PopupMenu m;
    m.addSectionHeader(juce::String(k.name) + juce::String::fromUTF8(" \xc2\xb7 ") + rangeName(k.lo, k.hi));
    m.addItem(juce::String::fromUTF8("\xe2\x96\xb6  Play"), [this, i] { play_(i); });
    m.addItem(juce::String::fromUTF8("Pluck to assign\xe2\x80\xa6"), [this, i] { startAssign_(i); });
    juce::PopupMenu notes;
    for (int n = kBarLo; n <= kBarHi; ++n)
        notes.addItem(noteName(n), true, n == k.lo && n == k.hi, [this, i, n] {
            auto& s = kit_.sounds[static_cast<std::size_t>(i)];
            s.lo = s.hi = n;
            if (!s.followPitch) s.root = n;
            changed_();
        });
    m.addSubMenu("Put on note", notes);
    if (k.lo != k.hi)
        m.addItem("Just its first note (" + noteName(k.lo) + ")", [this, i] {
            auto& s = kit_.sounds[static_cast<std::size_t>(i)]; s.hi = s.lo; changed_(); });
    m.addItem("Follow my pitch", true, k.followPitch, [this, i] {
        auto& s = kit_.sounds[static_cast<std::size_t>(i)];
        s.followPitch = !s.followPitch;
        if (!s.followPitch) s.root = s.lo;
        changed_();
    });
    m.addItem(juce::String::fromUTF8("Rename\xe2\x80\xa6"), [this, i] { renameSound_(i); });
    m.addSeparator();
    m.addItem("Remove from kit", [this, i] {
        kit_.sounds.erase(kit_.sounds.begin() + i);
        selected_ = std::min(selected_, static_cast<int>(kit_.sounds.size()) - 1);
        changed_();
    });
    m.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

// ---------------------------------------------------------------------------
void KitEditorView::resized() {
    if (recorder_ != nullptr) recorder_->setBounds(getLocalBounds());
    auto r = getLocalBounds();
    const int cw = std::min(r.getWidth() - 32, 560);
    r = r.withSizeKeepingCentre(cw, r.getHeight() - 24);
    top_ = r.removeFromTop(44);
    back_ = top_.withWidth(90);
    done_ = top_.withTrimmedLeft(top_.getWidth() - 70);
    r.removeFromTop(12);
    seg_ = assigning_ >= 0 ? juce::Rectangle<int>() : r.removeFromTop(42);
    if (!seg_.isEmpty()) r.removeFromTop(12);

    auto bottom = r.removeFromBottom(48);
    bottomLeft_ = bottom.removeFromLeft((bottom.getWidth() - 8) / 2);
    bottom.removeFromLeft(8);
    bottomRight_ = bottom;
    r.removeFromBottom(12);

    chips_ = board_ = list_ = unmapped_ = unmappedBar_ = assignPanel_ = empty_ = {};
    if (assigning_ >= 0) {
        bottomLeft_ = bottomRight_ = {};
        assignPanel_ = getLocalBounds().withSizeKeepingCentre(cw, getHeight() - 24).removeFromBottom(196);
        auto a = assignPanel_.reduced(16, 16);
        auto btns = a.removeFromBottom(48);
        assignRange_ = btns.removeFromLeft((btns.getWidth() - 8) / 2);
        btns.removeFromLeft(8);
        assignUse_ = btns;
        board_ = r.withTrimmedBottom(196 - 60);
        return;
    }
    if (kit_.sounds.empty() && listView_) { empty_ = r; return; }
    if (!listView_) {
        const int chipRows = 1 + static_cast<int>(kit_.sounds.size()) / 4;
        chips_ = r.removeFromTop(std::min(3, chipRows) * 34);
        r.removeFromTop(10);
        board_ = r;
    } else {
        unmapped_ = r.removeFromBottom(196);
        {
            auto u = unmapped_.reduced(16, 12);
            u.removeFromTop(24);
            unmappedBar_ = u.removeFromTop(52);
            u.removeFromTop(8);
            const int w = (u.getWidth() - 6) / 2, h = (u.getHeight() - 6) / 2;
            for (int i = 0; i < 4; ++i)
                unmappedOpts_[static_cast<std::size_t>(i)] = {u.getX() + (i % 2) * (w + 6), u.getY() + (i / 2) * (h + 6), w, h};
        }
        r.removeFromBottom(12);
        list_ = r;
    }
}

void KitEditorView::paintTop_(juce::Graphics& g) {
    g.setFont(font(16.0f)); g.setColour(col::text2());
    g.drawText(assigning_ >= 0 ? juce::String("Cancel") : juce::String::fromUTF8("\xe2\x80\xb9 Talk"), back_, juce::Justification::centredLeft);
    auto mid = top_.reduced(90, 0);
    g.setFont(font(17.0f, true)); g.setColour(col::text());
    if (assigning_ >= 0) {
        const auto& k = kit_.sounds[static_cast<std::size_t>(assigning_)];
        g.drawText(juce::String::fromUTF8("Assign \xe2\x80\x9c") + juce::String(k.name) + juce::String::fromUTF8("\xe2\x80\x9d"),
                   mid.removeFromTop(24), juce::Justification::centredBottom);
        g.setFont(font(11.0f)); g.setColour(col::muted());
        g.drawText("pluck the note you want", mid, juce::Justification::centredTop);
        return;
    }
    g.drawText(juce::String(kit_.name), mid.removeFromTop(24), juce::Justification::centredBottom, true);
    g.setFont(font(11.0f)); g.setColour(col::muted());
    const int n = static_cast<int>(kit_.sounds.size());
    g.drawText(juce::String::fromUTF8("Speak Kit \xc2\xb7 ") + juce::String(n) + (n == 1 ? " sound" : " sounds"), mid, juce::Justification::centredTop);
    g.setFont(font(16.0f, true)); g.setColour(col::blue());
    g.drawText("Done", done_, juce::Justification::centredRight);
}

void KitEditorView::paintFretboard_(juce::Graphics& g, juce::Rectangle<int> area, int dimExcept) {
    panel(g, area, 16.0f, col::surface(), col::border());
    auto r = area.reduced(10, 8);
    const float left = static_cast<float>(r.getX()) + 26.0f, right = static_cast<float>(r.getRight()) - 54.0f;
    const float colw = (right - left) / 5.0f;
    const float top = static_cast<float>(r.getY()) + 20.0f;
    const float rowh = std::min(34.0f, (static_cast<float>(r.getBottom()) - top) / static_cast<float>(kFrets + 1));
    const float bottom = top + rowh * static_cast<float>(kFrets + 1);
    static const char* names[6] = {"E", "A", "D", "G", "B", "E"};
    g.setFont(font(12.0f, true)); g.setColour(col::muted());
    for (int s = 0; s < 6; ++s)
        g.drawText(names[s], juce::Rectangle<float>(left + colw * static_cast<float>(s) - 10.0f, top - 20.0f, 20.0f, 16.0f), juce::Justification::centred);
    for (int f = 1; f <= kFrets + 1; ++f) {
        const float y = top + rowh * static_cast<float>(f);
        g.setColour(f == 1 ? juce::Colour(0xff8a909c) : col::border2());
        g.drawLine(left, y, left + colw * 5.0f, y, f == 1 ? 3.0f : 1.0f);
    }
    g.setFont(font(11.0f));
    for (int f = 0; f <= kFrets; ++f) {
        const float y = top + rowh * (static_cast<float>(f) + 0.5f);
        g.setColour(col::dim());
        g.drawText(juce::String(f), juce::Rectangle<float>(left - 30.0f, y - 8.0f, 20.0f, 16.0f), juce::Justification::centred);
        g.setColour(juce::Colour(0xff2a2e37));
        if (f == 3 || f == 5 || f == 7 || f == 9) g.fillEllipse(left + colw * 2.5f - 4.0f, y - 4.0f, 8.0f, 8.0f);
        if (f == 12) { g.fillEllipse(left + colw * 1.5f - 4.0f, y - 4.0f, 8.0f, 8.0f); g.fillEllipse(left + colw * 3.5f - 4.0f, y - 4.0f, 8.0f, 8.0f); }
    }
    for (int s = 0; s < 6; ++s) {
        const float x = left + colw * static_cast<float>(s);
        g.setColour(juce::Colour(0xff5a6272));
        g.drawLine(x, top, x, bottom, 1.2f + static_cast<float>(5 - s) * 0.25f);
    }
    // Heard note while assigning.
    auto heardAt = [&](int midi) { return midi >= 0 && ((heardLo_ >= 0 && midi == heardLo_) || (heardHi_ >= 0 && midi == heardHi_)); };
    const float rad = std::min(13.0f, rowh * 0.4f);
    for (int s = 0; s < 6; ++s) {
        for (int f = 0; f <= kFrets; ++f) {
            const int midi = kOpen[s] + f;
            const float x = left + colw * static_cast<float>(s), y = top + rowh * (static_cast<float>(f) + 0.5f);
            if (assigning_ >= 0 && heardAt(midi)) {
                g.setColour(col::blue().withAlpha(0.35f)); g.fillEllipse(x - rad - 6.0f, y - rad - 6.0f, (rad + 6.0f) * 2.0f, (rad + 6.0f) * 2.0f);
                g.setColour(col::blue()); g.drawEllipse(x - rad - 6.0f, y - rad - 6.0f, (rad + 6.0f) * 2.0f, (rad + 6.0f) * 2.0f, 2.0f);
            }
            const int i = soundAt_(midi);
            if (i < 0) {
                if (assigning_ < 0) {   // subtle "+": tap to add a sound on this note
                    g.setColour(col::dim().withAlpha(0.45f));
                    g.drawLine(x - 4.0f, y, x + 4.0f, y, 1.2f);
                    g.drawLine(x, y - 4.0f, x, y + 4.0f, 1.2f);
                    Hit h{juce::Rectangle<float>(x - colw * 0.45f, y - rowh * 0.5f, colw * 0.9f, rowh).toNearestInt(), -1, 4};
                    h.note = midi;
                    hits_.push_back(h);
                }
                continue;
            }
            const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
            const auto c = soundColour(i);
            const float op = (dimExcept >= 0 && i != dimExcept) ? 0.25f : 1.0f;
            if (i == selected_ && assigning_ < 0) {
                g.setColour(c.withAlpha(0.6f)); g.drawEllipse(x - rad - 5.0f, y - rad - 5.0f, (rad + 5.0f) * 2.0f, (rad + 5.0f) * 2.0f, 2.0f);
            }
            g.setColour(c.withAlpha(op)); g.fillEllipse(x - rad, y - rad, rad * 2.0f, rad * 2.0f);
            g.setColour(col::bg().withAlpha(op)); g.setFont(font(9.0f, true));
            g.drawText(noteName(midi), juce::Rectangle<float>(x - rad, y - rad, rad * 2.0f, rad * 2.0f), juce::Justification::centred);
            if (midi == k.lo) {   // label the first note of each sound
                g.setColour(c.withAlpha(op)); g.setFont(font(11.0f, true));
                g.drawText(juce::String(k.name), juce::Rectangle<float>(x + rad + 3.0f, y - 8.0f, colw - rad + 40.0f, 16.0f),
                           juce::Justification::centredLeft, true);
            }
            hits_.push_back({juce::Rectangle<float>(x - rad - 4.0f, y - rad - 4.0f, (rad + 4.0f) * 2.0f, (rad + 4.0f) * 2.0f).toNearestInt(), i, 0});
        }
    }
}

void KitEditorView::paintList_(juce::Graphics& g) {
    panel(g, list_, 14.0f, col::surface(), col::border());
    juce::Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(list_.reduced(1));
    const int rowH = 56;
    const int total = rowH * static_cast<int>(kit_.sounds.size());
    listScroll_ = juce::jlimit(0.0f, static_cast<float>(std::max(0, total - list_.getHeight())), listScroll_);
    int y = list_.getY() - static_cast<int>(listScroll_);
    for (int i = 0; i < static_cast<int>(kit_.sounds.size()); ++i, y += rowH) {
        juce::Rectangle<int> row(list_.getX(), y, list_.getWidth(), rowH);
        if (row.getBottom() < list_.getY() || row.getY() > list_.getBottom()) continue;
        const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
        if (i == selected_) { g.setColour(col::sel()); g.fillRect(row.reduced(1, 0)); }
        if (i + 1 < static_cast<int>(kit_.sounds.size())) { g.setColour(col::border()); g.fillRect(row.removeFromBottom(1).withTrimmedLeft(12)); }
        auto r = row.withTrimmedLeft(12).withTrimmedRight(6);
        g.setColour(soundColour(i)); g.fillEllipse(r.removeFromLeft(12).withSizeKeepingCentre(12, 12).toFloat());
        r.removeFromLeft(10);
        g.setFont(font(16.0f, true)); g.setColour(col::text());
        g.drawText(rangeName(k.lo, k.hi), r.removeFromLeft(78), juce::Justification::centredLeft, true);
        auto more = r.removeFromRight(36), play = r.removeFromRight(44);
        auto pb = play.withSizeKeepingCentre(40, 40);
        g.setColour(col::border2()); g.drawEllipse(pb.toFloat().reduced(0.5f), 1.0f);
        juce::Path tri; const auto pc = pb.getCentre().toFloat();
        tri.addTriangle(pc.x - 4.0f, pc.y - 6.0f, pc.x - 4.0f, pc.y + 6.0f, pc.x + 7.0f, pc.y);
        g.setColour(col::text()); g.fillPath(tri);
        g.setColour(col::muted()); g.setFont(font(18.0f));
        g.drawText(juce::String::fromUTF8("\xe2\x8b\xaf"), more, juce::Justification::centred);
        g.setFont(font(15.0f, true)); g.setColour(col::text());
        g.drawText(juce::String(k.name), r.removeFromTop(r.getHeight() / 2 + 2), juce::Justification::bottomLeft, true);
        g.setFont(font(12.0f)); g.setColour(col::muted());
        g.drawText(k.followPitch ? "follows your pitch" : "plays as recorded", r, juce::Justification::topLeft, true);
        hits_.push_back({play.getIntersection(list_), i, 1});
        hits_.push_back({more.getIntersection(list_), i, 2});
        hits_.push_back({row.getIntersection(list_), i, 0});
    }
}

void KitEditorView::paintUnmapped_(juce::Graphics& g) {
    panel(g, unmapped_, 14.0f, col::surface(), col::border());
    auto head = unmapped_.reduced(16, 12).removeFromTop(20);
    g.setFont(font(14.0f, true)); g.setColour(col::text());
    g.drawText("Notes with no sound", head, juce::Justification::centredLeft);
    g.setFont(font(12.0f)); g.setColour(col::muted());
    g.drawText(noteName(kBarLo) + juce::String::fromUTF8("\xe2\x80\x93") + noteName(kBarHi), head, juce::Justification::centredRight);

    const auto bar = unmappedBar_.withHeight(22).translated(0, 6).toFloat();
    const juce::Colour restFill = kit_.unmapped == 0 ? juce::Colour(0xff1e2a22) : kit_.unmapped == 3 ? juce::Colour(0xff201a1a) : juce::Colour(0xff1c2230);
    const juce::Colour restLine = kit_.unmapped == 0 ? juce::Colour(0xff2c3b31) : kit_.unmapped == 3 ? juce::Colour(0xff352626) : juce::Colour(0xff2a3346);
    g.setColour(restFill); g.fillRoundedRectangle(bar, 6.0f);
    {
        juce::Graphics::ScopedSaveState s(g);
        g.reduceClipRegion(bar.toNearestInt());
        g.setColour(restLine);
        for (float x = bar.getX(); x < bar.getRight(); x += 6.0f) g.drawLine(x, bar.getY(), x + 8.0f, bar.getBottom(), 2.0f);
    }
    auto xOf = [&](int m) { return bar.getX() + bar.getWidth() * static_cast<float>(m - kBarLo) / static_cast<float>(kBarHi - kBarLo + 1); };
    for (int i = 0; i < static_cast<int>(kit_.sounds.size()); ++i) {
        const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
        const int a = std::max(k.lo, kBarLo), b = std::min(k.hi, kBarHi);
        if (b < a) continue;
        g.setColour(soundColour(i));
        g.fillRect(juce::Rectangle<float>(xOf(a), bar.getY(), std::max(2.0f, xOf(b + 1) - xOf(a)), bar.getHeight()));
    }
    static const char* restText[4] = {"your guitar", "nearest sound", "nearest, as is", "silent"};
    g.setFont(font(12.0f, true));
    g.setColour(kit_.unmapped == 0 ? col::green() : kit_.unmapped == 3 ? col::muted() : col::blue());
    g.drawText(restText[juce::jlimit(0, 3, kit_.unmapped)], bar.withTrimmedLeft(bar.getWidth() * 0.35f).toNearestInt(), juce::Justification::centred);
    g.setFont(font(11.0f)); g.setColour(col::muted());
    for (int m : {40, 52, 64, 76, 88}) {
        const float x = juce::jlimit(bar.getX() + 8.0f, bar.getRight() - 8.0f, xOf(m));
        g.drawText(noteName(m), juce::Rectangle<float>(x - 16.0f, bar.getBottom() + 4.0f, 32.0f, 14.0f), juce::Justification::centred);
    }
    for (int u = 0; u < 4; ++u) {
        const auto o = unmappedOpts_[static_cast<std::size_t>(u)];
        const bool on = kit_.unmapped == u;
        panel(g, o, 12.0f, on ? juce::Colour(0xff16241b) : col::surface(), on ? col::green() : col::border2(), on ? 2.0f : 1.0f);
        auto t = o.reduced(10, 4);
        g.setFont(font(14.0f, true)); g.setColour(col::text());
        g.drawText(unmappedLabel(u), t.removeFromTop(t.getHeight() / 2 + 1), juce::Justification::bottomLeft, true);
        g.setFont(font(11.0f)); g.setColour(col::muted());
        g.drawText(unmappedSub(u), t, juce::Justification::topLeft, true);
    }
}

void KitEditorView::paintAssign_(juce::Graphics& g) {
    panel(g, assignPanel_, 18.0f, juce::Colour(0xff1b2230), col::blue());
    auto a = assignPanel_.reduced(16, 16);
    auto head = a.removeFromTop(56);
    auto icon = head.removeFromLeft(40).withSizeKeepingCentre(36, 36).toFloat();
    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(juce::Time::getMillisecondCounter()) * 0.006f);
    g.setColour(col::blue().withAlpha(0.3f + 0.3f * pulse)); g.drawEllipse(icon.reduced(2.0f), 2.0f);
    g.setColour(col::blue().withAlpha(0.7f)); g.drawEllipse(icon.reduced(8.0f), 2.0f);
    g.setColour(col::blue()); g.fillEllipse(icon.withSizeKeepingCentre(8.0f, 8.0f));
    head.removeFromLeft(12);
    auto pos = head.removeFromRight(150);
    g.setFont(font(13.0f)); g.setColour(col::muted());
    g.drawText(heardLo_ < 0 ? "Listening" : "Heard", head.removeFromTop(18), juce::Justification::centredLeft);
    g.setFont(font(34.0f, true)); g.setColour(col::text());
    g.drawText(heardLo_ < 0 ? juce::String::fromUTF8("\xe2\x80\xa6")
                            : heardHi_ >= 0 ? rangeName(std::min(heardLo_, heardHi_), std::max(heardLo_, heardHi_)) : noteName(heardLo_),
               head, juce::Justification::centredLeft, true);
    if (heardLo_ >= 0 && heardHi_ < 0) {
        g.setFont(font(12.0f)); g.setColour(col::text2());
        g.drawFittedText(positionsText(heardLo_), pos, juce::Justification::centredRight, 2);
    }
    a.removeFromTop(8);
    g.setFont(font(12.0f)); g.setColour(col::muted());
    g.drawFittedText(rangeMode_ ? (heardLo_ < 0 ? "Pluck the lowest note of the range." : "Now pluck the highest note.")
                                : "Pluck another note to change it, or make it a range.",
                     a.removeFromTop(36), juce::Justification::centredLeft, 2);
    button(g, assignRange_, rangeMode_ ? "Just one note" : juce::String::fromUTF8("Make it a range\xe2\x80\xa6"), false);
    button(g, assignUse_, heardLo_ < 0 ? juce::String("Use it") :
           "Use " + (heardHi_ >= 0 ? rangeName(std::min(heardLo_, heardHi_), std::max(heardLo_, heardHi_)) : noteName(heardLo_)),
           true, heardLo_ >= 0);
}

void KitEditorView::paint(juce::Graphics& g) {
    hits_.clear();
    g.fillAll(col::bg());
    paintTop_(g);
    if (!seg_.isEmpty()) {
        panel(g, seg_, 12.0f, col::surface(), col::border());
        auto in = seg_.reduced(4);
        auto l = in.removeFromLeft(in.getWidth() / 2);
        g.setColour(col::sel()); g.fillRoundedRectangle((listView_ ? in : l).toFloat(), 9.0f);
        g.setFont(font(14.0f, true));
        g.setColour(listView_ ? col::text2() : col::text()); g.drawText("Fretboard", l, juce::Justification::centred);
        g.setColour(listView_ ? col::text() : col::text2()); g.drawText("List", in, juce::Justification::centred);
    }
    if (assigning_ >= 0) {
        paintFretboard_(g, board_, assigning_);
        paintAssign_(g);
        return;
    }
    if (!empty_.isEmpty()) {
        g.setFont(font(17.0f, true)); g.setColour(col::text());
        g.drawText("No sounds yet", empty_.withSizeKeepingCentre(empty_.getWidth(), 30).translated(0, -40), juce::Justification::centred);
        g.setFont(font(14.0f)); g.setColour(col::muted());
        g.drawFittedText("Record your voice on a note, record any word or sound, or import a file. "
                         "Then pluck the note it should play on. Or tap + on the fretboard.",
                         empty_.withSizeKeepingCentre(std::min(empty_.getWidth(), 360), 60).translated(0, 10), juce::Justification::centred, 3);
    } else if (!listView_) {
        // Chips.
        auto c = chips_;
        if (kit_.sounds.empty()) {
            g.setFont(font(14.0f)); g.setColour(col::muted());
            g.drawFittedText("Tap + on any fret to put a sound on that note.", c, juce::Justification::centredLeft, 2);
        }
        int x = c.getX(), y = c.getY();
        for (int i = 0; i < static_cast<int>(kit_.sounds.size()); ++i) {
            const auto& k = kit_.sounds[static_cast<std::size_t>(i)];
            const juce::String note = rangeName(k.lo, k.hi);
            const int w = 34 + static_cast<int>(juce::GlyphArrangement::getStringWidth(font(13.0f), juce::String(k.name) + " " + note));
            if (x + w > c.getRight()) { x = c.getX(); y += 34; }
            if (y + 28 > c.getBottom()) break;
            juce::Rectangle<int> chip(x, y, w, 28);
            panel(g, chip, 14.0f, i == selected_ ? col::sel() : col::surface(), i == selected_ ? soundColour(i) : col::border());
            auto t = chip.reduced(10, 0);
            g.setColour(soundColour(i)); g.fillEllipse(t.removeFromLeft(10).withSizeKeepingCentre(10, 10).toFloat());
            t.removeFromLeft(6);
            g.setFont(font(13.0f)); g.setColour(col::text());
            const int nw = static_cast<int>(juce::GlyphArrangement::getStringWidth(font(13.0f), juce::String(k.name) + " "));
            g.drawText(juce::String(k.name), t.removeFromLeft(nw), juce::Justification::centredLeft);
            g.setColour(col::muted()); g.drawText(note, t, juce::Justification::centredLeft);
            hits_.push_back({chip, i, 3});
            x += w + 6;
        }
        paintFretboard_(g, board_, -1);
    } else {
        paintList_(g);
        paintUnmapped_(g);
    }
    const bool any = !kit_.sounds.empty();
    if (listView_ || !any)
        button(g, bottomLeft_, "Pluck to assign", false, any && selected_ >= 0);
    else {
        panel(g, bottomLeft_, 12.0f, col::surface(), col::border2());
        auto t = bottomLeft_;
        const juce::String a = "Other notes: ", b = unmappedLabel(kit_.unmapped);
        const float wa = juce::GlyphArrangement::getStringWidth(font(14.0f), a), wb = juce::GlyphArrangement::getStringWidth(font(14.0f, true), b);
        auto inner = t.withSizeKeepingCentre(static_cast<int>(wa + wb) + 4, t.getHeight());
        g.setFont(font(14.0f)); g.setColour(col::muted()); g.drawText(a, inner.removeFromLeft(static_cast<int>(wa) + 2), juce::Justification::centredRight);
        g.setFont(font(14.0f, true)); g.setColour(col::text()); g.drawText(b, inner, juce::Justification::centredLeft);
    }
    button(g, bottomRight_, "+ Add sound", true);
}

// Taps act on release (G26): starting to scroll or drag presses nothing.
void KitEditorView::mouseUp(const juce::MouseEvent& e) {
    if (tap::isTap(e)) tap_(tap::atPress(e));
}

void KitEditorView::tap_(const juce::MouseEvent& e) {
    const auto pt = e.getPosition();
    if (back_.contains(pt)) {
        if (assigning_ >= 0) { cancelAssign_(); return; }
        stopTimer(); setVisible(false); if (onClose_) onClose_(); return;
    }
    if (assigning_ < 0 && done_.contains(pt)) { stopTimer(); setVisible(false); if (onClose_) onClose_(); return; }
    if (assigning_ >= 0) {
        if (assignRange_.contains(pt)) { rangeMode_ = !rangeMode_; if (!rangeMode_) heardHi_ = -1; else { heardLo_ = heardHi_ = -1; } repaint(); }
        else if (assignUse_.contains(pt)) commitAssign_();
        return;
    }
    if (seg_.contains(pt)) { listView_ = pt.x >= seg_.getCentreX(); resized(); repaint(); return; }
    if (bottomRight_.contains(pt)) { addSoundMenu_(); return; }
    if (bottomLeft_.contains(pt)) {
        if (listView_ || kit_.sounds.empty()) { if (selected_ >= 0) startAssign_(selected_); }
        else unmappedMenu_();
        return;
    }
    if (listView_) {
        for (int u = 0; u < 4; ++u)
            if (unmappedOpts_[static_cast<std::size_t>(u)].contains(pt)) { kit_.unmapped = u; changed_(); return; }
    }
    // Hits: most specific first (play/more were pushed before their row).
    for (const auto& h : hits_) {
        if (!h.r.contains(pt)) continue;
        if (h.kind == 4) { addAtNoteMenu_(h.note); return; }
        if (h.kind == 1) { selected_ = h.sound; play_(h.sound); repaint(); return; }
        if (h.kind == 2) { soundMenu_(h.sound); return; }
        selected_ = h.sound;
        if (e.mods.isPopupMenu()) soundMenu_(h.sound);
        else if (h.kind == 0 && !listView_) play_(h.sound);
        else if (h.kind == 3) play_(h.sound);
        repaint();
        return;
    }
}

void KitEditorView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (listView_ && list_.contains(e.getPosition())) { listScroll_ -= w.deltaY * 200.0f; repaint(); }
}

bool KitEditorView::keyPressed(const juce::KeyPress& k) {
    if (k == juce::KeyPress::escapeKey) {
        if (assigning_ >= 0) cancelAssign_();
        else { stopTimer(); setVisible(false); if (onClose_) onClose_(); }
        return true;
    }
    if (k == juce::KeyPress::returnKey && assigning_ >= 0) { commitAssign_(); return true; }
    if (k == juce::KeyPress::spaceKey && selected_ >= 0) { play_(selected_); return true; }
    const int n = static_cast<int>(kit_.sounds.size());
    if (n > 0 && assigning_ < 0 && (k == juce::KeyPress::upKey || k == juce::KeyPress::downKey)) {
        selected_ = juce::jlimit(0, n - 1, selected_ + (k == juce::KeyPress::downKey ? 1 : -1));
        repaint(); return true;
    }
    if (n > 0 && assigning_ < 0 && selected_ >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) {
        soundMenu_(selected_); return true;
    }
    return false;
}

} // namespace guitar_dsp::app
