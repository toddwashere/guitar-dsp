#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "PluginProcessor.h"
#include "PackStore.h"
#include "RecorderView.h"

namespace guitar_dsp::app {

// Speak Kit editor (design doc §22, D22.3/D22.4): your sounds on notes.
//
// Two views of the same map: a fretboard (a dot on every fret that plays a
// sound's notes; mapping is by pitch, not by string) and a list (note, sound,
// play, more). The list also holds "Notes with no sound": a range bar E2-E6
// and the four choices (Guitar / Nearest sound / Nearest, as is / Silent).
// "Pluck to assign" listens for the next note(s) you play, like Logic's Learn.
// Every change is handed to onChange straight away, so you can play it live.
class KitEditorView : public juce::Component, private juce::Timer {
public:
    KitEditorView(PluginProcessor& p, std::function<void(const Pack&)> onChange, std::function<void()> onClose);
    ~KitEditorView() override;

    void open(const Pack& kit, bool startByAdding = false);
    const Pack& kit() const { return kit_; }

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    void tap_(const juce::MouseEvent&);   // a tap's action, on release
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void changed_();
    void play_(int i);
    void addSoundMenu_();
    void soundMenu_(int i);
    void unmappedMenu_();
    void startRecorder_(bool matchPitch);
    void importFile_();
    void addSound_(Pack::KitSound k, bool assignAfter);
    void startAssign_(int i);
    void commitAssign_();
    void cancelAssign_();
    void renameSound_(int i);
    int  soundAt_(int midi) const;
    void addAtNoteMenu_(int midi);
    int  pendingNote_ = -1;      // "+" on the fretboard: put the next sound on this note

    void paintTop_(juce::Graphics&);
    void paintFretboard_(juce::Graphics&, juce::Rectangle<int>, int dimExcept);
    void paintList_(juce::Graphics&);
    void paintUnmapped_(juce::Graphics&);
    void paintAssign_(juce::Graphics&);

    PluginProcessor& processor_;
    std::function<void(const Pack&)> onChange_;
    std::function<void()> onClose_;
    Pack kit_;

    bool listView_ = false;
    int  selected_ = -1;
    float listScroll_ = 0.0f;

    // Pluck to assign.
    int  assigning_ = -1;
    int  heardLo_ = -1, heardHi_ = -1;
    bool rangeMode_ = false;
    int  candidate_ = -1, candidateTicks_ = 0;
    bool sawGap_ = true;

    // Layout.
    juce::Rectangle<int> top_, back_, done_, seg_, chips_, board_, list_, unmapped_, unmappedBar_,
        bottomLeft_, bottomRight_, assignPanel_, assignRange_, assignUse_, empty_;
    std::array<juce::Rectangle<int>, 4> unmappedOpts_ {};
    struct Hit { juce::Rectangle<int> r; int sound; int kind; int note = -1; };   // kind: 0 dot/row 1 play 2 more 3 chip 4 empty fret
    std::vector<Hit> hits_;

    std::unique_ptr<RecorderView> recorder_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::unique_ptr<juce::AlertWindow> dialog_;
};

} // namespace guitar_dsp::app
