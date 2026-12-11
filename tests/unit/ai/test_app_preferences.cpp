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
    REQUIRE(path.getFullPathName().contains("Guitar Speech"));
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

TEST_CASE("AppPreferences: sound ratings persist, update, and clear", "[ai][prefs][ratings]") {
    auto tmp = tempPrefsPath("prefs_ratings.xml");
    tmp.deleteFile();
    juce::String id;
    {
        AppPreferences p{tmp};
        CHECK(p.soundRatings().empty());
        CHECK(p.soundRating("gs_a").stars == 0);
        p.setSoundRating({"gs_a", "Banjo", "Kits", "twangy, good", {}, 4});
        p.setSoundRating({"gs_b", "Sitar", "Kits", "", {}, 9});        // clamped to 5
        p.setSoundRating({"gs_a", "Banjo", "Kits", "even better", {}, 5});   // update in place
        id = p.installId();
        CHECK(id.length() >= 32);
        CHECK(p.installId() == id);   // made once
    }
    AppPreferences p2{tmp};
    const auto all = p2.soundRatings();
    REQUIRE(all.size() == 2);
    CHECK(p2.soundRating("gs_a").stars == 5);
    CHECK(p2.soundRating("gs_a").note == "even better");
    CHECK(p2.soundRating("gs_a").at.isNotEmpty());
    CHECK(p2.soundRating("gs_b").stars == 5);
    CHECK(p2.installId() == id);
    p2.setSoundRating({"gs_b", "Sitar", "Kits", "  ", {}, 0});      // no stars, no note: removed
    CHECK(p2.soundRatings().size() == 1);
    p2.setSoundRating({"gs_c", "Calliope", "Kits", "loop clicks?", {}, 0});   // a note alone is kept
    CHECK(p2.soundRating("gs_c").note == "loop clicks?");
    p2.setSoundRating({"", "x", "Kits", "", {}, 3});                 // no key: ignored
    CHECK(p2.soundRatings().size() == 2);
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: two instances on one file keep each other's ratings", "[ai][prefs][ratings]") {
    auto tmp = tempPrefsPath("prefs_ratings_two.xml");
    tmp.deleteFile();
    AppPreferences standalone{tmp};
    AppPreferences plugin{tmp};
    plugin.setSoundRating({"gs_a", "Banjo", "Kits", "from the AU", {}, 4});
    standalone.setFavouriteSounds(juce::StringArray{"gs_x"});        // an unrelated save from a stale copy
    standalone.setSoundRating({"gs_b", "Sitar", "Kits", "", {}, 3});
    plugin.setKeepScreenOn(false);                                   // and another stale save the other way
    AppPreferences fresh{tmp};
    CHECK(fresh.soundRatings().size() == 2);
    CHECK(fresh.soundRating("gs_a").note == "from the AU");
    CHECK(fresh.soundRating("gs_b").stars == 3);
    CHECK(standalone.soundRatings().size() == 2);                    // export sees both
    tmp.deleteFile();
}

TEST_CASE("AppPreferences: welcome cards unseen on a fresh install, then remembered",
          "[ai][prefs][welcome]") {
    auto tmp = tempPrefsPath("prefs_welcome.xml");
    tmp.deleteFile();
    {
        AppPreferences p{tmp};
        REQUIRE(p.welcomeSeen() == false);
        p.setWelcomeSeen(true);
    }
    AppPreferences p2{tmp};
    REQUIRE(p2.welcomeSeen() == true);
    tmp.deleteFile();
}
