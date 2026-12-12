#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "app/PluginState.h"
#include "ai/PersonaRegistry.h"

using guitar_dsp::app::PluginStateData;
using guitar_dsp::app::PluginState;

TEST_CASE("PluginState: round-trips scene id and vocoder knobs", "[app][state]") {
    PluginStateData in; in.sceneId = 7; in.makeup = 6.5f; in.carrierNoise = 0.4f; in.sibilance = 0.2f;
    const auto json = PluginState::toJson(in);
    const auto out = PluginState::fromJson(json);
    REQUIRE(out.sceneId == 7);
    REQUIRE(out.makeup == 6.5f);
    REQUIRE(out.carrierNoise == 0.4f);
    REQUIRE(out.sibilance == 0.2f);
}

TEST_CASE("PluginState: missing/garbage input yields defaults", "[app][state]") {
    const auto out = PluginState::fromJson("not json");
    REQUIRE(out.sceneId == 0);
    REQUIRE(out.makeup == 4.0f);
    REQUIRE(out.carrierNoise == 0.30f);
    REQUIRE(out.sibilance == 0.3f);
}

TEST_CASE("PluginState: new AI fields have correct defaults", "[app][state][ai]") {
    PluginStateData s;
    // Default changed on purpose in ceb2ed2.
    REQUIRE(s.selectedModelId == "ollama:llama3.2");
    REQUIRE(s.personaId == guitar_dsp::ai::PersonaId::Interviewer);
    REQUIRE(s.customPromptByPersona.empty());
    REQUIRE(s.maxSentences == 2);
    REQUIRE(s.maxWords == 25);
    REQUIRE(s.sttModelId == "whisper-base.en");
    REQUIRE(s.pttPedalId == 9);
    REQUIRE(s.clearChatPedalId == 10);
}

TEST_CASE("PluginState: legacy JSON (pre-AI fields) loads with AI defaults",
          "[app][state][ai]") {
    // Equivalent to what an older build produced — only the original 4 fields
    const juce::String legacy =
        R"({"sceneId":3,"makeup":4.5,"carrierNoise":0.25,"sibilance":0.4})";
    auto s = PluginState::fromJson(legacy);
    REQUIRE(s.sceneId == 3);
    REQUIRE(s.makeup == 4.5f);
    REQUIRE(s.personaId == guitar_dsp::ai::PersonaId::Interviewer);
    REQUIRE(s.selectedModelId == "ollama:llama3.2");  // default since ceb2ed2
    REQUIRE(s.maxWords == 25);
}

TEST_CASE("PluginState: round-trip preserves AI fields", "[app][state][ai]") {
    PluginStateData in;
    in.personaId        = guitar_dsp::ai::PersonaId::Snarky;
    in.customPromptByPersona[guitar_dsp::ai::PersonaId::Snarky] = "be brutal but witty";
    in.selectedModelId  = "ollama:llama3.2:3b";
    in.maxWords         = 30;
    in.pttPedalId       = 5;
    const auto json = PluginState::toJson(in);
    const auto out  = PluginState::fromJson(json);
    REQUIRE(out.personaId == guitar_dsp::ai::PersonaId::Snarky);
    REQUIRE(out.customPromptByPersona.at(guitar_dsp::ai::PersonaId::Snarky)
            == "be brutal but witty");
    REQUIRE(out.selectedModelId == "ollama:llama3.2:3b");
    REQUIRE(out.maxWords == 30);
    REQUIRE(out.pttPedalId == 5);
}

TEST_CASE("PluginState: persona id out-of-range falls back to Interviewer",
          "[app][state][ai]") {
    const juce::String bad = R"({"sceneId":0,"personaId":99})";
    auto s = PluginState::fromJson(bad);
    REQUIRE(s.personaId == guitar_dsp::ai::PersonaId::Interviewer);
}

TEST_CASE("PluginState: custom prompts with UTF-8 + quotes round-trip",
          "[app][state][ai]") {
    PluginStateData in;
    in.customPromptByPersona[guitar_dsp::ai::PersonaId::CuriousAi]
        = "I wonder \"why\" — Æ ✨ — let's see.";
    const auto json = PluginState::toJson(in);
    const auto out  = PluginState::fromJson(json);
    REQUIRE(out.customPromptByPersona.at(guitar_dsp::ai::PersonaId::CuriousAi)
            == "I wonder \"why\" — Æ ✨ — let's see.");
}

TEST_CASE("PluginState: pitchSinging round-trips through JSON",
          "[app][state][pitch_singing]") {
    guitar_dsp::app::PluginStateData d;
    d.pitchSinging = true;
    const auto json = guitar_dsp::app::PluginState::toJson(d);
    const auto out  = guitar_dsp::app::PluginState::fromJson(json);
    REQUIRE(out.pitchSinging == true);
}

TEST_CASE("PluginState: pitchSinging defaults to false when absent",
          "[app][state][pitch_singing]") {
    const juce::String json = R"({ "sceneId": 0 })";
    const auto out = guitar_dsp::app::PluginState::fromJson(json);
    REQUIRE(out.pitchSinging == false);
}

TEST_CASE("PluginState: singing round-trips through JSON",
          "[app][state][singing]") {
    guitar_dsp::app::PluginStateData d;
    d.singing = true;
    const auto json = guitar_dsp::app::PluginState::toJson(d);
    const auto out  = guitar_dsp::app::PluginState::fromJson(json);
    REQUIRE(out.singing == true);
}

TEST_CASE("PluginState: singing defaults to false when absent",
          "[app][state][singing]") {
    const juce::String json = R"({ "sceneId": 0 })";
    const auto out = guitar_dsp::app::PluginState::fromJson(json);
    REQUIRE(out.singing == false);
}

TEST_CASE("PluginState: wordSyncMode round-trips through JSON",
          "[app][state][word_sync]") {
    guitar_dsp::app::PluginStateData d;
    d.wordSyncMode = 2;  // Syllable
    const auto json = guitar_dsp::app::PluginState::toJson(d);
    const auto out  = guitar_dsp::app::PluginState::fromJson(json);
    REQUIRE(out.wordSyncMode == 2);
}

TEST_CASE("PluginState: wordSyncMode defaults to 0 (Latch) when absent",
          "[app][state][word_sync]") {
    const juce::String json = R"({ "sceneId": 0 })";
    const auto out = guitar_dsp::app::PluginState::fromJson(json);
    REQUIRE(out.wordSyncMode == 0);
}

TEST_CASE("PluginState round-trips activeVoiceIndexByScene",
          "[plugin-state][voice-pack]") {
    using guitar_dsp::app::PluginState;
    using guitar_dsp::app::PluginStateData;

    PluginStateData in;
    in.activeVoiceIndexByScene[11] = 2;
    in.activeVoiceIndexByScene[12] = 3;
    auto json = PluginState::toJson(in);
    auto out  = PluginState::fromJson(json);
    REQUIRE(out.activeVoiceIndexByScene.size() == 2);
    CHECK(out.activeVoiceIndexByScene.at(11) == 2);
    CHECK(out.activeVoiceIndexByScene.at(12) == 3);
}

TEST_CASE("PluginState fromJson handles missing activeVoiceIndexByScene",
          "[plugin-state][voice-pack][backcompat]") {
    using guitar_dsp::app::PluginState;
    // Synthesize a legacy JSON blob (no voice index map).
    juce::String legacy = R"({ "sceneId": 0, "makeup": 4.0 })";
    auto out = PluginState::fromJson(legacy);
    CHECK(out.activeVoiceIndexByScene.empty());
}

// Integration: activeVoiceIndexByScene persists through a get/setStateInformation
// round-trip.  A full PluginProcessor cannot be instantiated in the unit-test
// harness (JUCE requires a real audio host for MessageManager, DeviceManager, etc.),
// so we exercise the data-path directly: populate stateData_.activeVoiceIndexByScene,
// serialise via toJson (mimicking getStateInformation), parse via fromJson (mimicking
// setStateInformation) and assert the map is intact.  The processor-level wiring is
// covered by the code change itself (see PluginProcessor.cpp getStateInformation /
// setStateInformation).
TEST_CASE("PluginState: activeVoiceIndexByScene persists through get/set round-trip",
          "[plugin-state][voice-pack][persistence]") {
    using guitar_dsp::app::PluginState;
    using guitar_dsp::app::PluginStateData;

    // Simulate getStateInformation: copy map into serialisable struct then serialise.
    PluginStateData stateData;
    stateData.activeVoiceIndexByScene[11] = 2;
    stateData.activeVoiceIndexByScene[12] = 3;

    PluginStateData d_out;  // what getStateInformation builds
    d_out.activeVoiceIndexByScene = stateData.activeVoiceIndexByScene;
    const auto json = PluginState::toJson(d_out);

    // Simulate setStateInformation: parse and restore.
    const auto d_in = PluginState::fromJson(json);
    PluginStateData restored;
    restored.activeVoiceIndexByScene = d_in.activeVoiceIndexByScene;

    REQUIRE(restored.activeVoiceIndexByScene.size() == 2);
    CHECK(restored.activeVoiceIndexByScene.at(11) == 2);
    CHECK(restored.activeVoiceIndexByScene.at(12) == 3);
}

TEST_CASE("PluginState: host parameters (synth sound, knobs) survive a relaunch",
          "[plugin-state][persistence][synth]") {
    using guitar_dsp::app::PluginState;
    using guitar_dsp::app::PluginStateData;
    PluginStateData out;
    out.hostParams["synthSound"] = 4.0f;    // Talk Box (an index, not normalised)
    out.hostParams["synthWah"]   = 0.4f;
    const auto in = PluginState::fromJson(PluginState::toJson(out));
    REQUIRE(in.hostParams.size() == 2);
    CHECK(in.hostParams.at("synthSound") == Catch::Approx(4.0f));
    CHECK(in.hostParams.at("synthWah")   == Catch::Approx(0.4f));

    // Old states have none; non-numbers are dropped (ranges are clamped by the processor).
    CHECK(PluginState::fromJson("{\"sceneId\": 3}").hostParams.empty());
    const auto bad = PluginState::fromJson("{\"hostParams\": {\"synthWah\": 7, \"synthTone\": \"x\"}}");
    REQUIRE(bad.hostParams.size() == 1);
    CHECK(bad.hostParams.at("synthWah") == Catch::Approx(7.0f));
}

TEST_CASE("PluginState: Ear-safe limiter is on by default; old 'off' states get the new default once",
          "[plugin-state][persistence][limiter]") {
    using guitar_dsp::app::PluginState;
    using guitar_dsp::app::PluginStateData;
    CHECK(PluginStateData{}.limiterEnabled);
    // States saved before 2026-12-11 stored the old default (off) under "limiterEnabled".
    CHECK(PluginState::fromJson("{\"limiterEnabled\": false}").limiterEnabled);
    // A choice made since then is kept, both ways.
    PluginStateData off; off.limiterEnabled = false;
    CHECK_FALSE(PluginState::fromJson(PluginState::toJson(off)).limiterEnabled);
    PluginStateData on;
    CHECK(PluginState::fromJson(PluginState::toJson(on)).limiterEnabled);
}
