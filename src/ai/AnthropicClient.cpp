#include "ai/AnthropicClient.h"
#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>

namespace guitar_dsp::ai {

AnthropicClient::AnthropicClient(IHttpTransport& h, std::string k, std::string m)
    : http_(h), apiKey_(std::move(k)), modelId_(std::move(m)) {}

std::string AnthropicClient::displayName() const {
    if (modelId_ == "claude-opus-5-5")   return "Claude Opus 5.5 (cloud)";
    if (modelId_ == "claude-sonnet-5-5") return "Claude Sonnet 5.5 (cloud)";
    if (modelId_ == "claude-haiku-5-5")  return "Claude Haiku 5.5 (cloud)";
    if (modelId_ == "claude-haiku-4-5")  return "Claude Haiku 4.5 (cloud)";
    if (modelId_ == "claude-sonnet-4-6") return "Claude Sonnet 4.6 (cloud)";
    return "Anthropic " + modelId_;
}

std::string AnthropicClient::statusText() const {
    return apiKey_.empty() ? "Anthropic: key missing"
                           : "Anthropic: key set";
}

// Current Claude models (Opus 5.5, Sonnet 5.5, Haiku 5.5) always think before
// they answer, so the reply comes after a thinking block: read the text
// blocks, not content[0], and leave room in max_tokens for the thinking. A
// spoken reply is short, so effort is "low" (quick, and it still thinks).
// Opus/Sonnet ask for server-side fallback: if a safety classifier declines,
// the API re-runs the request on a suitable model inside the same call.
static bool isCurrentGen(const std::string& m) {
    return m == "claude-opus-5-5" || m == "claude-sonnet-5-5" || m == "claude-haiku-5-5";
}
static bool takesFallbacks(const std::string& m) {
    return m == "claude-opus-5-5" || m == "claude-sonnet-5-5";
}

LlmReply AnthropicClient::generate(const LlmRequest& req, CancellationToken* cancel) {
    if (apiKey_.empty()) {
        LlmReply out;
        out.error = "Anthropic: key missing";
        return out;
    }

    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("model", juce::String(modelId_));
    const bool current = isCurrentGen(modelId_);
    root->setProperty("max_tokens", current ? std::max(req.maxTokens, 2048) : req.maxTokens);
    if (current) {
        juce::DynamicObject::Ptr oc = new juce::DynamicObject();
        oc->setProperty("effort", "low");
        root->setProperty("output_config", juce::var(oc.get()));
    }
    if (takesFallbacks(modelId_)) root->setProperty("fallbacks", "default");

    juce::Array<juce::var> msgs;
    std::string systemText;
    for (auto& m : req.messages) {
        if (m.role == Message::Role::System) {
            systemText = m.text;
            continue;
        }
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        o->setProperty("role", m.role == Message::Role::User ? "user" : "assistant");
        o->setProperty("content", juce::String(m.text));
        msgs.add(juce::var(o.get()));
    }
    if (!systemText.empty()) root->setProperty("system", juce::String(systemText));
    root->setProperty("messages", msgs);
    auto body = juce::JSON::toString(juce::var(root.get())).toStdString();

    std::map<std::string, std::string> headers{
        {"x-api-key",         apiKey_},
        {"anthropic-version", "2023-06-01"},
        {"content-type",      "application/json"},
    };
    if (takesFallbacks(modelId_)) headers["anthropic-beta"] = "server-side-fallback-2026-07-01";

    // Thinking takes a few seconds more than the old models did.
    const auto timeout = std::max(req.timeout, std::chrono::milliseconds{current ? 45000 : 20000});
    auto resp = http_.post("https://api.anthropic.com/v1/messages",
                           headers, body, timeout, cancel);

    LlmReply out;
    auto apiMessage = [&resp] {
        const auto parsed = juce::JSON::parse(juce::String(resp.body));
        return parsed["error"]["message"].toString().toStdString();
    };
    if (resp.status == 0) {
        out.error = "Claude timed out (check the internet connection)";
        return out;
    }
    if (resp.status == 401) { out.error = "Claude API key invalid"; return out; }
    if (resp.status == 404) { out.error = "Claude model not available: " + modelId_; return out; }
    if (resp.status == 429) {
        auto it = resp.headers.find("retry-after");
        const auto secs = it != resp.headers.end() ? it->second : std::string{"?"};
        out.error = "Claude is rate limited (retry after " + secs + "s)";
        return out;
    }
    if (resp.status >= 500) { out.error = "Claude service error (" + std::to_string(resp.status) + ")"; return out; }
    if (resp.status != 200) {
        const auto msg = apiMessage();
        out.error = "Claude: unexpected status " + std::to_string(resp.status) + (msg.empty() ? "" : " (" + msg + ")");
        return out;
    }

    auto parsed = juce::JSON::parse(juce::String(resp.body));
    if (parsed["stop_reason"].toString() == "refusal") {
        out.error = "Claude declined to answer that one";
        return out;
    }
    auto* content = parsed["content"].getArray();
    if (! content || content->isEmpty()) {
        out.error = "Claude sent an empty reply";
        return out;
    }
    juce::String text;
    for (const auto& block : *content)
        if (block["type"].toString() == "text") text << block["text"].toString();
    text = text.trim();
    if (text.isEmpty()) {
        out.error = parsed["stop_reason"].toString() == "max_tokens" ? "Claude ran out of room before answering"
                                                                      : "Claude sent no text";
        return out;
    }
    out.text             = text.toStdString();
    out.promptTokens     = int(parsed["usage"]["input_tokens"]);
    out.completionTokens = int(parsed["usage"]["output_tokens"]);
    return out;
}

} // namespace guitar_dsp::ai
