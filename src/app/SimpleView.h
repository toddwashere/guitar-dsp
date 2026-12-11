#pragma once

#include "SoundGroups.h"
#include "TapGuard.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "PluginProcessor.h"
#include "PackStore.h"
#include "EditSlicesView.h"
#include "KitEditorView.h"
#include "CaptureBar.h"

namespace guitar_dsp::app {

// The streamlined one-screen UI (design doc §21): Sing · Talk · Synth.
// The original 15-scene screen stays available through Settings →
// "Full plugin screen" (onOpenClassic).
class SimpleView : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    SimpleView(PluginProcessor& p, std::function<void()> onOpenClassic);
    ~SimpleView() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;   // kit fret chart: name under the pointer
    void mouseExit(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;   // kit list scrolls
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    // Drop a .gspeak or .sfz on the window to add it (design doc D23.2).
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    enum class Mode { Sing, Talk, Synth, Other };

    // One row of the Sounds list / one favourite tile.
    struct SoundEntry {
        juce::String name, kind, detail;   // kind: "Sing" / "Talk" / "Synth" ("" = an action row)
        juce::Colour colour;
        bool mine = false, current = false;
        std::function<void()> pick;
        juce::String key;                  // stable: pack id or "action/..." (favourites, recents)
        bool canFavourite = false, favourite = false;
        juce::String tileName;             // name on a favourite tile, when not `name`
        juce::String tileKind;             // badge on a tile, when `kind` is empty (actions)
        juce::File   previewFile;          // kit with a listening demo (▶︎ on its row); empty = none
        juce::String search;               // more words search matches (category, tags)
        juce::String badge;                // badge text when not `kind` (kits: Drums / Instrument / Sounds)
        SoundGroup group = SoundGroup::None;   // Instruments / Voices / Effects (G26)
        bool header = false;               // a section header row in the Sounds list
        int stars = 0;                     // your rating, 1-5 (0 = not rated)
    };

    // QA demo: open the Sounds list with a search and filter chip (0 All, 1 Favs (heart),
    // 2 Instruments, 3 Voices, 4 Effects, 5 Mine); empty search and chip < 0 closes it.
    void showSoundsForDemo(const juce::String& search, int chip);
    void tapFavouriteForDemo(int i);                 // QA demo: tap favourite tile i
    juce::String favouriteNameForDemo(int i) const;
    std::vector<SoundEntry> soundsForDemo() { refreshSounds_(); return sounds_; }   // QA demo (KitDemo)
    void askForDemo(const juce::String& question);                                   // QA demo (AiDemo)
    void showSettingsForDemo(bool show);

#if JUCE_IOS
    int preferredPhoneHeight(int width) const;
    void setPhoneVisibleArea(juce::Rectangle<int> area, bool keyboardVisible);
#endif

    // Colours shared by the pieces.
    struct Palette {
        static juce::Colour bg()      { return juce::Colour(0xff0e0f12); }
        static juce::Colour surface() { return juce::Colour(0xff17191f); }
        static juce::Colour border()  { return juce::Colour(0xff262a33); }
        static juce::Colour border2() { return juce::Colour(0xff3a3f4a); }
        static juce::Colour text()    { return juce::Colour(0xfff2f3f5); }
        static juce::Colour text2()   { return juce::Colour(0xffc9cdd4); }
        static juce::Colour muted()   { return juce::Colour(0xff9aa0aa); }
        static juce::Colour dim()     { return juce::Colour(0xff6f7682); }
        static juce::Colour meter()   { return juce::Colour(0xff7fe0a0); }
        // One colour per family of sounds (G26): Voices orange (Sing, Talk),
        // Instruments teal (Synth, melodic and drum kits), Effects purple.
        static juce::Colour voice()      { return juce::Colour(0xffff9a3c); }
        static juce::Colour instrument() { return juce::Colour(0xff2fd3b5); }
        static juce::Colour effect()     { return juce::Colour(0xffc792ff); }
        static juce::Colour sing()    { return voice(); }
        static juce::Colour talk()    { return voice(); }
        static juce::Colour synth()   { return instrument(); }
        static juce::Colour kit()     { return effect(); }   // Speak Kits (sounds on notes)
        static juce::Colour danger()  { return juce::Colour(0xffff7a70); }
        static juce::Colour star()    { return juce::Colour(0xffffd257); }
        static juce::Colour heart()   { return juce::Colour(0xffff5c7a); }
    };

    class LabeledSlider;
    class VolumePill;
    class BypassPill;
    class VolumeButton;
    class NavButton;
    class VolumeDrop;
    class KitBrowser;
    class SettingsOverlay;
    class RateOverlay;
    class TalkPad;
    class WelcomeOverlay;
    void showRate_();                  // rate the current sound (more menu)

private:
    void timerCallback() override;
    static int refreshHzForUi();

    Mode currentMode() const;
    juce::Colour accent() const;
    void setMode(Mode m);
    void updateModeVisibility();
    void layoutComposer(juce::Rectangle<int> area, bool typing);
    void dismissComposerKeyboard();
    void showPackMenu();     // older pop-up menu (kept; the browser replaced it)
    void openKitBrowser_();
    // Favourite tiles (where the Sing/Talk/Synth tabs were) and the Sounds list.
    static constexpr const char* kFavTypeWords = "action/type_words";
    std::vector<SoundEntry> soundEntries_();
    void refreshSounds_();
    void refreshSafety_();   // feedback-safety banner (G25a)
    void stepSound_(int dir);   // ‹ › next / previous sound in the same family (G26)
    void overrideSafety_();
    juce::StringArray favouriteKeys_(const std::vector<SoundEntry>& entries) const;
    bool toggleFavourite_(const juce::String& key);
    juce::String currentSoundKey_();
    bool kitHintMatches_(const Pack& k) const;   // the Try: frets still fit the playing kit
    void paintFavourites_(juce::Graphics& g);
    std::vector<SoundEntry> sounds_, favTiles_;
    std::array<juce::Rectangle<int>, 4> favTileRects_;
    bool soundsLoaded_ = false;
    void showMoreMenu();
    void sayTypedText();
    void askAi();
    juce::String packName() const;

    // Packs (design doc §21): what's loaded per mode, and the state right now.
    Pack::Mode packMode() const;
    Pack stateAsPack() const;                 // current settings as a pack
    Pack& currentPack();                      // loaded (or built-in) pack for this mode
    bool isDirty() const;
    void applyPack(const Pack& p);
    void savePack(bool asCopy);
    void renamePack();
    void deletePack();
    void importPack();
    // Adds a kit file to My kits and opens it. announce: say so in a message
    // (files that arrived from outside: Finder, AirDrop, drag-and-drop).
    void importFile(const juce::File& f, bool announce);
    void shareCurrentPack();   // share sheet on iPhone/Android, save a copy on desktop
    void askName(const juce::String& title, const juce::String& initial,
                 std::function<void(juce::String)> onOk);
    juce::String outputText() const;     // what the last note produced: "Ah", "lo", "Saw"

    void paintHeader(juce::Graphics&);
    void paintModeSwitch(juce::Graphics&);
    void paintPackBar(juce::Graphics&);
    void paintCard(juce::Graphics&);
    void paintSingWave(juce::Graphics&, juce::Rectangle<int>);
    void paintTalkWave(juce::Graphics&, juce::Rectangle<int>);
    // Kit: where each sound is on the guitar. One row per string, each fret that
    // plays something labelled with its sound ("open Kick", "2 O.Hat").
    void paintKitChart_(juce::Graphics&, juce::Rectangle<int>);
    void paintKitLanes_(juce::Graphics&, juce::Rectangle<int>);   // the older view (one lane per sound), kept
    int  kitCellAt_(juce::Point<int>) const;                      // string * 100 + fret under p, -1 none
    struct KitList {
        struct Chip { juce::Rectangle<int> r; int string = 0, fret = 0, sound = 0; juce::String name, fretText; };
        struct Row { int string = 0, y = 0; };
        std::vector<Chip> chips;
        std::vector<Row> rows;
        juce::String summary;     // range sounds (instruments): one line
        int summaryY = 0, height = 0;
    };
    KitList kitListLayout_(juce::Rectangle<int> area) const;
    KitList kitList_;             // as last painted (hit testing)
    int kitScroll_ = 0, kitScrollMax_ = 0, kitDragStart_ = -1;   // kit list scrolling
    juce::Rectangle<int> kitListBody_;   // the visible (scrolling) part
    int kitListH_ = 0;            // height resized() gave it (the timer re-lays out when the kit changes)
    int  kitFocusCell_ = -1;
    juce::Rectangle<int> askStatus_;   // Ask the AI: status line under the buttons                                      // hovered / tapped cell
    void paintSynthScope(juce::Graphics&, juce::Rectangle<int>);

    PluginProcessor& processor_;
    std::function<void()> onOpenClassic_;

    // Layout rectangles (set in resized()).
    juce::Rectangle<int> content_, header_, modeSwitch_, packBar_, packName_, moreBtn_,
        settingsBtn_, title_, card_, readout_, wave_, vowelRow_, editSlicesBtn_, replayBtn_,
        panel_, bottom_, talkTabs_, synthSounds_, replayToggle_;

    std::unique_ptr<VolumePill> volume_;
    std::unique_ptr<BypassPill> bypass_;
    std::unique_ptr<VolumeButton> volumeBtn_;
    std::unique_ptr<VolumeDrop> volumeDrop_;
    std::unique_ptr<class SafetyBanner> safetyBanner_;
    std::unique_ptr<NavButton> prevSound_, nextSound_;
    // Talk waveform slice edges (x in the wave, before scrolling) from the
    // last paint, for tap-to-seek (G26).
    std::vector<float> talkSegX_;
    float talkSegOffset_ = 0.0f, talkSegMax_ = 0.0f;   // scroll, and its limit
    // Drag the Talk waveform sideways to scroll it: holds until the next pluck.
    float talkDragFrom_ = 0.0f, talkManualOffset_ = -1.0f;
    int   talkManualFocus_ = -1;
    bool  talkDragging_ = false;
    bool  talkWaveDown_() const;   // the current press started on the Talk waveform
    bool  anyOverlayOpen_() const; // Settings, Sounds, slice or kit editor showing
    bool  overlayWasOpen_ = false;
    bool  talkPressOnWave_ = false;  // this press began on the Talk waveform
    void  tapAt_(const juce::MouseEvent& e);   // what a tap on the screen does (on release)
    const void* talkClipSeen_ = nullptr;   // the phrase the manual scroll belongs to (identity only)
    juce::Rectangle<int> latencyRect_;   // the "· 11 ms" delay readout (G26)
    // Trigger meter state (G26).
    unsigned triggerSeen_ = 0;
    juce::uint32 triggerHitAt_ = 0, nearMissAt_ = 0, trigHoldAt_ = 0;
    float trigLevelDb_ = -100.0f, trigHoldDb_ = -100.0f;
    std::unique_ptr<KitBrowser> kitBrowser_;
    std::unique_ptr<class KitPreview> kitPreview_;   // ▶︎ in the Sounds list
    std::unique_ptr<LabeledSlider> sensitivity_, mix_;
    std::array<std::unique_ptr<LabeledSlider>, 7> synthSliders_;
    std::unique_ptr<SettingsOverlay> settings_;
    std::unique_ptr<RateOverlay> rate_;
    std::unique_ptr<TalkPad> talkPad_;
    std::unique_ptr<WelcomeOverlay> welcome_;   // first-run cards (G25b), standalone only
    void showWelcome_();
    bool welcomeChecked_ = false;               // the first-run check ran          // talk box mouth (G12a), in the card's wave area
    bool talkBoxShown_() const;                 // Synth mode with the Talk Box sound
    int lastSynthSound_ = -1;                   // re-lay out when the synth sound changes
    std::unique_ptr<EditSlicesView> editSlices_;

    bool replayOnChange_ = true;

    // Talk.
    bool askTab_ = false;
    tap::TextBox sayText_, askText_;   // focus (keyboard) on a tap's release (G26)
    juce::TextButton sayButton_ {"Say it"}, startOverButton_ {"Start over"}, sendButton_ {"Send"};
    std::string pendingSay_;
    juce::int64 pendingSayExpiry_ = 0;
    juce::int64 pendingSayStarted_ = 0;   // for the spinner's animation
    juce::int64 sayErrorUntil_ = 0;
    bool phraseDoneShown_ = false;        // Start over highlighted       // show "couldn't make the voice" until then
    juce::String sayError_;
    juce::String lastQuestion_, lastReply_;
#if JUCE_IOS
    struct ComposerBackdrop : juce::Component {
        void paint(juce::Graphics& g) override { g.fillAll(Palette::bg()); }
    } composerBackdrop_;
    // iPhone: the recorder + Sensitivity dock pinned to the screen's bottom
    // edge while the page scrolls (G26). Paints the page colour and the card.
    struct DockBackdrop : juce::Component {
        juce::Rectangle<int> card;   // the Sensitivity card, in this component
        void paint(juce::Graphics& g) override;
    } dockBackdrop_;
    juce::Rectangle<int> phoneVisibleArea_;
    bool composingOnPhone_ = false;
#endif

    // Live values (refreshed by the timer).
    float inLevel_ = 0.0f, outLevel_ = 0.0f;
    // Peak hold (dBFS, -100 = nothing yet), like Logic's channel-strip peak
    // readout: the loudest level since the patch changed. Click to reset.
    float inPeakHoldDb_ = -100.0f, outPeakHoldDb_ = -100.0f;
    juce::Rectangle<int> inPeakRect_, outPeakRect_;
    void resetPeakHold_() { inPeakHoldDb_ = outPeakHoldDb_ = -100.0f; repaint(card_); }
    int lastNoteMidi_ = -1;
    int lastSceneId_ = -2;
    juce::int64 settleUntil_ = 0;
    std::vector<float> scope_;

    std::unique_ptr<juce::LookAndFeel_V4> lnf_;

    PackStore store_;
    std::array<std::optional<Pack>, 4> current_;   // indexed by Pack::Mode

    // Speak Kit with sounds on notes (a kind of Talk kit, design doc §22).
    bool kitScene() const;
    void installKit_();
    void openKitEditor_(bool adding);
    void newKit_();
    juce::String kitOutputText_() const;
    Pack kit_;                                  // sounds + unmapped currently playing
    std::unique_ptr<KitEditorView> kitEditor_;
    std::unique_ptr<LabeledSlider> kitTone_, kitWah_;
    juce::TextButton glideButton_ {"Slides & bends"};
    juce::TextButton ringButton_ {"Let notes ring"};
    juce::TextButton editKitButton_ {"Edit kit"}, wordsButton_ {"Back to words"};
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::ScopedMessageBox shareBox_;
    std::unique_ptr<CaptureBar> capture_;   // record a riff, play it through any sound (D23.3)
    std::unique_ptr<juce::AlertWindow> nameDialog_;
};

} // namespace guitar_dsp::app
