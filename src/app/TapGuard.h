#pragma once
// Taps act on release, never on press (G26, Todd 2026-12-10: starting to
// scroll the phone screen pressed whatever was under the finger).
//
// A press becomes a tap only if the finger lifts within kSlopPx of where it
// went down, measured on screen. The content scrolls along with the finger, so
// the position relative to the control barely changes during a scroll; the
// on-screen travel is what tells a tap from a scroll.
#include <juce_gui_basics/juce_gui_basics.h>

namespace guitar_dsp::app::tap {

constexpr float kSlopPx = 10.0f;

inline bool stayedPut(const juce::MouseEvent& e) {
    return e.getScreenPosition().toFloat().getDistanceFrom(e.getMouseDownScreenPosition().toFloat()) < kSlopPx;
}

// For a mouseUp: true when this release completes a tap (not a scroll or drag).
inline bool isTap(const juce::MouseEvent& e) { return stayedPut(e); }

// The release event moved back to where the press landed, for hit tests.
inline juce::MouseEvent atPress(const juce::MouseEvent& e) { return e.withNewPosition(e.mouseDownPosition); }

// JUCE's own buttons fire on release when the finger is still over them, which
// it is after a scroll (the button moved with the finger). Once a touch has
// travelled past the slop, this keeps the pressed button out of its "down"
// state, so its release isn't a click. JUCE calls a control's own mouseDrag
// before global listeners, so the reset sticks until the next move.
class ScrollCancelsButtons : private juce::MouseListener {
public:
    ScrollCancelsButtons()  { juce::Desktop::getInstance().addGlobalMouseListener(this); }
    ~ScrollCancelsButtons() override { juce::Desktop::getInstance().removeGlobalMouseListener(this); }
    ScrollCancelsButtons(const ScrollCancelsButtons&) = delete;
    ScrollCancelsButtons& operator=(const ScrollCancelsButtons&) = delete;

private:
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!e.source.isTouch() || stayedPut(e)) return;
        for (auto* c = e.originalComponent; c != nullptr; c = c->getParentComponent())
            if (auto* b = dynamic_cast<juce::Button*>(c)) {
                if (b->getState() == juce::Button::buttonDown) b->setState(juce::Button::buttonNormal);
                return;
            }
    }
};

// A text box that takes focus (and the iPhone keyboard) on a tap's release,
// not when a scroll starts on it. Once focused, it behaves as usual.
class TextBox : public juce::TextEditor {
public:
    TextBox() { setMouseClickGrabsKeyboardFocus(false); }
    void mouseDown(const juce::MouseEvent& e) override { if (hasKeyboardFocus(true)) juce::TextEditor::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (hasKeyboardFocus(true)) juce::TextEditor::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override {
        if (hasKeyboardFocus(true)) { juce::TextEditor::mouseUp(e); return; }
        if (!isTap(e) || isReadOnly() || !isEnabled()) return;
        grabKeyboardFocus();
        const auto at = atPress(e);
        juce::TextEditor::mouseDown(at);   // put the caret where the finger was
        juce::TextEditor::mouseUp(at);
    }
};

}  // namespace guitar_dsp::app::tap
