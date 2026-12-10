#include <catch2/catch_test_macros.hpp>
#include "ai/AppPreferences.h"
#include <juce_core/juce_core.h>
#include <cstdlib>

using guitar_dsp::ai::AppPreferences;

namespace {
juce::File tempPrefsPath(const char* name) {
    return juce::File::getSpecialLocation(juce::File::tempDirectory)
             .getChildFile(name);
}
}

TEST_CASE("AppPreferences: round-trip API key via file", "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_roundtrip.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        p.setAnthropicApiKey("sk-ant-test-xyz");
        REQUIRE(p.anthropicApiKey() == "sk-ant-test-xyz");
    }
    AppPreferences p2{tmp};
    REQUIRE(p2.anthropicApiKey() == "sk-ant-test-xyz");
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: env-var fallback when no stored value",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_env.xml");
    tmp.deleteFile();
    ::setenv("ANTHROPIC_API_KEY", "sk-ant-from-env", 1);
    {
        AppPreferences p{tmp};
        REQUIRE(p.anthropicApiKey() == "sk-ant-from-env");
    }
    ::unsetenv("ANTHROPIC_API_KEY");
}

TEST_CASE("AppPreferences: stored key wins over env-var",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_both.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        p.setAnthropicApiKey("sk-ant-from-file");
    }
    ::setenv("ANTHROPIC_API_KEY", "sk-ant-from-env", 1);
    {
        AppPreferences p{tmp};
        REQUIRE(p.anthropicApiKey() == "sk-ant-from-file");
    }
    ::unsetenv("ANTHROPIC_API_KEY");
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: ollamaEndpoint default + custom",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_ollama.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        REQUIRE(p.ollamaEndpoint() == "http://localhost:11434");
        p.setOllamaEndpoint("http://192.168.1.10:11434");
        REQUIRE(p.ollamaEndpoint() == "http://192.168.1.10:11434");
    }
    AppPreferences p2{tmp};
    REQUIRE(p2.ollamaEndpoint() == "http://192.168.1.10:11434");
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: cannedFallbackOnLlmError default false + toggle",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_fallback.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        REQUIRE(p.cannedFallbackOnLlmError() == false);
        p.setCannedFallbackOnLlmError(true);
        REQUIRE(p.cannedFallbackOnLlmError() == true);
    }
    AppPreferences p2{tmp};
    REQUIRE(p2.cannedFallbackOnLlmError() == true);
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: empty key + no env-var returns empty",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_empty.xml");
    tmp.deleteFile();
    ::unsetenv("ANTHROPIC_API_KEY");
    AppPreferences p{tmp};
    REQUIRE(p.anthropicApiKey().empty());
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: defaultPath returns expected location",
          "[ai][prefs]") {
    auto path = AppPreferences::defaultPath();
    REQUIRE(path.getFullPathName().contains("Guitar Speak"));
    REQUIRE(path.getFullPathName().endsWith("settings.xml"));
}

TEST_CASE("AppPreferences: favourite sounds persist; unset until first saved",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_favourites.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        REQUIRE_FALSE(p.hasFavouriteSounds());          // fresh install: caller uses its defaults
        REQUIRE(p.favouriteSounds().isEmpty());
        p.setFavouriteSounds({"action/type_words", "gs_abc"});
        REQUIRE(p.hasFavouriteSounds());
    }
    {
        AppPreferences p{tmp};
        REQUIRE(p.favouriteSounds() == juce::StringArray{"action/type_words", "gs_abc"});
        p.setFavouriteSounds({});                       // all removed stays removed
        REQUIRE(p.hasFavouriteSounds());
        REQUIRE(p.favouriteSounds().isEmpty());
    }
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: recent sounds, newest first, no repeats, at most 5",
          "[ai][prefs]") {
    auto tmp = tempPrefsPath("prefs_recent.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        for (auto k : {"a", "b", "c", "d", "e", "f", "c"}) p.noteRecentSound(k);
        REQUIRE(p.recentSounds() == juce::StringArray{"c", "f", "e", "d", "b"});
    }
    AppPreferences p2{tmp};
    REQUIRE(p2.recentSounds().size() == 5);
    REQUIRE(p2.recentSounds()[0] == "c");
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: feedback auto-mute defaults on; Bluetooth note list persists",
          "[ai][prefs][route_safety]") {
    auto tmp = tempPrefsPath("prefs_feedback_safety.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        CHECK(p.feedbackAutoMute());
        CHECK(p.bluetoothNoteSeen().isEmpty());
        p.setFeedbackAutoMute(false);
        p.setBluetoothNoteSeen(juce::StringArray{"airpods-uid", "speaker-uid"});
    }
    AppPreferences p2{tmp};
    CHECK_FALSE(p2.feedbackAutoMute());
    CHECK(p2.bluetoothNoteSeen() == juce::StringArray{"airpods-uid", "speaker-uid"});
    tmp.deleteFile();
}
