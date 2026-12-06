// Ask the AI: Apple Intelligence first, then Claude, then Ollama (configurable).
#include <catch2/catch_test_macros.hpp>

#include "ai/AppPreferences.h"
#include "ai/AppleLlmClient.h"
#include "ai/FallbackLlmClient.h"

#include <juce_core/juce_core.h>

using namespace guitar_dsp::ai;

namespace {
struct Scripted : ILlmClient {
    Scripted(std::string n, std::string text, std::string error) : name(std::move(n)), t(std::move(text)), e(std::move(error)) {}
    LlmReply generate(const LlmRequest&, CancellationToken*) override { ++calls; LlmReply r; r.text = t; r.error = e; return r; }
    std::string displayName() const override { return name; }
    std::string statusText() const override { return "ok"; }
    std::string modelId() const override { return name; }
    std::string name, t, e;
    int calls = 0;
};
LlmRequest ask(const char* q) { LlmRequest r; r.messages = {{Message::Role::System, "be brief"}, {Message::Role::User, q}}; return r; }
}

TEST_CASE("FallbackLlmClient: first AI that answers wins, and says who it was", "[ai][llm][fallback]") {
    auto apple = std::make_shared<Scripted>("Apple", "", "Turn on Apple Intelligence");
    auto claude = std::make_shared<Scripted>("Claude", "Hey there.", "");
    auto ollama = std::make_shared<Scripted>("Ollama", "unused", "");
    FallbackLlmClient f({apple, claude, ollama});
    auto r = f.generate(ask("hi"));
    REQUIRE(r.error.empty());
    REQUIRE(r.text == "Hey there.");
    REQUIRE(r.source == "Claude");
    REQUIRE(apple->calls == 1);
    REQUIRE(ollama->calls == 0);
}

TEST_CASE("FallbackLlmClient: when none can answer, the error says why for each", "[ai][llm][fallback]") {
    FallbackLlmClient f({std::make_shared<Scripted>("Apple", "", "Needs macOS 26"),
                         std::make_shared<Scripted>("Claude", "", "key missing")});
    auto r = f.generate(ask("hi"));
    REQUIRE(r.text.empty());
    REQUIRE(r.error.find("Apple: Needs macOS 26") != std::string::npos);
    REQUIRE(r.error.find("Claude: key missing") != std::string::npos);
    FallbackLlmClient none({});
    REQUIRE(none.generate(ask("hi")).error.find("Settings") != std::string::npos);
}

TEST_CASE("AppleLlmClient: prompt carries earlier turns, newest last", "[ai][llm][apple]") {
    REQUIRE(AppleLlmClient::buildPrompt({{Message::Role::System, "s"}, {Message::Role::User, "hi"}}) == "hi");
    const auto p = AppleLlmClient::buildPrompt({{Message::Role::System, "s"}, {Message::Role::User, "hi"},
                                                {Message::Role::Assistant, "hello!"}, {Message::Role::User, "play a G"}});
    REQUIRE(p.find("Player: hi") != std::string::npos);
    REQUIRE(p.find("You: hello!") != std::string::npos);
    REQUIRE(p.rfind("play a G") > p.find("You: hello!"));
    REQUIRE(p.find("s\n") == std::string::npos);   // the system message isn't in the prompt
}

TEST_CASE("AppPreferences: AI order is the first choice, then the others switched on", "[ai][prefs]") {
    auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("gs_ai_prefs_" + juce::Uuid().toString() + ".xml");
    AppPreferences p(f);
    REQUIRE(p.aiOrder() == std::vector<std::string>{"apple", "claude", "ollama"});   // defaults
    REQUIRE(p.claudeModel() == "claude-opus-5-5");
    p.setAiFirst("ollama");
    REQUIRE(p.aiOrder() == std::vector<std::string>{"ollama", "apple", "claude"});
    p.setAiUse("apple", false);
    REQUIRE(p.aiOrder() == std::vector<std::string>{"ollama", "claude"});
    p.setAiFirst("apple");   // the first choice is asked even if its switch is off
    REQUIRE(p.aiOrder() == std::vector<std::string>{"apple", "claude", "ollama"});
    AppPreferences again(f);
    REQUIRE(again.aiFirst() == "apple");
    REQUIRE_FALSE(again.aiUse("apple"));
    f.deleteFile();
}
