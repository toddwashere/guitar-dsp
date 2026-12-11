#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "PluginProcessor.h"

namespace guitar_dsp::app {

// Edit slices (design doc D21.19): you edit the CUTS between slices, and a drag
// on the big wave always means "move this cut".
//   - overview strip of the whole phrase (tap to jump to the nearest cut)
//   - chip row: slices with a tappable cut between each pair
//   - zoom view: the selected cut stays fixed in the middle; dragging the wave
//     slides the audio under it. Green ticks = nearby sound starts (snaps to
//     them on release unless "Snap to sound" is off).
//   - Hear left / Hear right, previous / next cut, Add cut, Remove cut
//   - Auto-slice: snap every cut to the quietest point between sounds
// Cancel throws the edits away; Done installs the edited phrase.
// Keyboard: ←/→ previous/next cut, ⇧←/⇧→ nudge 5 ms (⌥ for 1 ms), Space hear
// the slice after the cut, Return add cut, Delete/Backspace remove cut.
class EditSlicesView : public juce::Component {
public:
    EditSlicesView(PluginProcessor& p, std::function<void()> onClose);

    // Loads the phrase that's playing in Talk. False if there is none.
    bool open(const juce::String& title, std::vector<std::string> sceneWords);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void tap_(const juce::MouseEvent&);   // a tap's action, on release
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify(const juce::MouseEvent&, float scale) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    struct Seg { std::size_t a = 0, b = 0; juce::String label; };
    std::vector<Seg> segs() const;
    int  numCuts() const;                      // = slices - 1
    std::size_t cutSample(int k) const;        // k in 1..numCuts()
    void moveCut(int k, std::size_t to);
    void addCut();
    void removeCut();
    void autoSlice();
    void hear(bool after);
    void select(int k);
    std::vector<std::size_t> soundStarts(std::size_t from, std::size_t to) const;
    std::size_t snapped(std::size_t s) const;
    void close(bool keep);

    PluginProcessor& processor_;
    std::function<void()> onClose_;
    std::shared_ptr<audio::TTSClip> clip_;     // working copy
    bool v2_ = true;
    std::vector<std::string> words_;
    juce::String title_;

    int   sel_ = 1;                // selected cut
    float zoomSec_ = 0.3f;         // half-width of the zoom view
    bool  snap_ = true;
    bool  dragging_ = false;
    float dragStartX_ = 0.0f;
    std::size_t dragStartSample_ = 0;
    int   chipScroll_ = 0;

    juce::Rectangle<int> top_, cancel_, done_, overview_, chips_, zoom_, zoomOut_, zoomIn_,
        prev_, hearL_, hearR_, next_, add_, remove_, autoCard_, snapBox_, autoBtn_, info_;
    std::vector<std::pair<juce::Rectangle<int>, int>> chipHits_;   // rect -> cut index (or -slice-1)
};

} // namespace guitar_dsp::app
