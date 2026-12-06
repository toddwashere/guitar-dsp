#include "ai/OllamaClient.h"
#include "ai/CancellationToken.h"
#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>

namespace guitar_dsp::ai {

OllamaClient::OllamaClient(IHttpTransport& h, std::string e, std::string m)
    : http_(h), endpoint_(std::move(e)), modelTag_(std::move(m)) {}

std::string OllamaClient::usedTag() const {
    std::lock_guard lk(tagMutex_);
    return resolvedTag_.empty() ? modelTag_ : resolvedTag_;
}

std::string OllamaClient::displayName() const {
    const auto t = usedTag();
    return t.empty() ? std::string("Ollama (local)") : t + " (local - Ollama)";
}

std::string OllamaClient::statusText() const {
    return "Ollama: " + usedTag();
}

std::string OllamaClient::resolveTag(const std::string& wanted, const std::vector<std::string>& installed) {
    if (wanted.empty()) {   // no choice made: a Llama 3.2 if there is one, else the first installed
        for (const auto& m : installed) if (m.rfind("llama3.2", 0) == 0) return m;
        return installed.empty() ? std::string() : installed.front();
    }
    for (const auto& m : installed) if (m == wanted) return m;
    const auto base = wanted.substr(0, wanted.find(':'));
    if (wanted.find(':') == std::string::npos)
        for (const auto& m : installed) if (m == wanted + ":latest") return m;
    for (const auto& m : installed) if (m.rfind(base + ":", 0) == 0) return m;   // same family
    return {};
}

LlmReply OllamaClient::generate(const LlmRequest& req, CancellationToken* cancel) {
    // No model chosen: pick an installed one. (A chosen name that isn't
    // installed is resolved below, after Ollama says "not found".)
    if (usedTag().empty()) {
        const auto r = resolveTag(modelTag_, listInstalledModels(http_, endpoint_));
        std::lock_guard lk(tagMutex_);
        resolvedTag_ = r;
    }
    if (usedTag().empty()) {
        LlmReply out;
        out.error = isRunning(http_, endpoint_) ? "Ollama has no models installed (run: ollama pull llama3.2:3b)"
                                                : "Ollama is not running (start the Ollama app)";
        return out;
    }
    auto out = chat_(req, cancel);
    if (out.notFound) {
        // "llama3.2" means llama3.2:latest, which may not be there when
        // llama3.2:3b is: use an installed model of the same family and retry.
        const auto r = resolveTag(modelTag_, listInstalledModels(http_, endpoint_));
        if (!r.empty() && r != usedTag()) {
            { std::lock_guard lk(tagMutex_); resolvedTag_ = r; }
            out = chat_(req, cancel);
        }
    }
    return out.reply;
}

OllamaClient::ChatResult OllamaClient::chat_(const LlmRequest& req, CancellationToken* cancel) {
    const auto tag = usedTag();
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("model", juce::String(tag));
    root->setProperty("stream", false);

    juce::DynamicObject::Ptr opts = new juce::DynamicObject();
    opts->setProperty("num_predict", req.maxTokens);
    root->setProperty("options", juce::var(opts.get()));

    juce::Array<juce::var> msgs;
    for (auto& m : req.messages) {
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        const char* role = m.role == Message::Role::System    ? "system"
                         : m.role == Message::Role::User      ? "user"
                                                              : "assistant";
        o->setProperty("role", role);
        o->setProperty("content", juce::String(m.text));
        msgs.add(juce::var(o.get()));
    }
    root->setProperty("messages", msgs);

    auto body = juce::JSON::toString(juce::var(root.get())).toStdString();

    std::map<std::string, std::string> headers{{"content-type", "application/json"}};
    // The first request loads the model into memory (seconds on a laptop).
    const auto timeout = std::max(req.timeout, std::chrono::milliseconds{60000});
    auto resp = http_.post(endpoint_ + "/api/chat", headers, body, timeout, cancel);

    ChatResult res;
    auto& out = res.reply;
    if (resp.status == 0)   { out.error = "Ollama is not running (start the Ollama app)"; return res; }
    if (resp.status == 404) {
        res.notFound = true;
        out.error = "Ollama model not found - run: ollama pull " + tag;
        return res;
    }
    if (resp.status >= 500) { out.error = "Ollama service error"; return res; }
    if (resp.status != 200) { out.error = "Ollama error " + std::to_string(resp.status); return res; }

    auto parsed = juce::JSON::parse(juce::String(resp.body));
    out.text = parsed["message"]["content"].toString().toStdString();
    return res;
}

bool OllamaClient::isRunning(IHttpTransport& http, const std::string& endpoint) {
    auto r = http.get(endpoint + "/api/tags", std::chrono::milliseconds{500});
    return r.status == 200;
}

std::vector<std::string> OllamaClient::listInstalledModels(
    IHttpTransport& http, const std::string& endpoint) {
    std::vector<std::string> out;
    auto r = http.get(endpoint + "/api/tags", std::chrono::milliseconds{1000});
    if (r.status != 200) return out;

    auto parsed = juce::JSON::parse(juce::String(r.body));
    if (auto* arr = parsed["models"].getArray()) {
        out.reserve(static_cast<size_t>(arr->size()));
        for (auto& m : *arr) out.push_back(m["name"].toString().toStdString());
    }
    return out;
}

} // namespace guitar_dsp::ai
