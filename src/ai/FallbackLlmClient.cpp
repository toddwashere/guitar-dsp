#include "ai/FallbackLlmClient.h"
#include "ai/CancellationToken.h"

namespace guitar_dsp::ai {

LlmReply FallbackLlmClient::generate(const LlmRequest& req, CancellationToken* cancel) {
    if (chain_.empty()) {
        LlmReply out;
        out.error = "No AI is switched on (Settings > Ask the AI)";
        return out;
    }
    std::string why;
    for (const auto& c : chain_) {
        if (cancel != nullptr && cancel->isCancelled()) break;
        auto r = c->generate(req, cancel);
        if (r.error.empty() && !r.text.empty()) {
            r.source = c->displayName();
            return r;
        }
        if (!why.empty()) why += "; ";
        why += c->displayName() + ": " + (r.error.empty() ? "no answer" : r.error);
    }
    LlmReply out;
    out.error = (chain_.size() > 1 ? "No AI could answer. " : "") + why;
    return out;
}

std::string FallbackLlmClient::displayName() const {
    std::string s;
    for (const auto& c : chain_) s += (s.empty() ? "" : ", then ") + c->displayName();
    return s.empty() ? "No AI" : s;
}

std::string FallbackLlmClient::statusText() const {
    return chain_.empty() ? "No AI switched on" : chain_.front()->statusText();
}

std::string FallbackLlmClient::modelId() const {
    std::string s = "chain:";
    for (std::size_t i = 0; i < chain_.size(); ++i) s += (i ? "," : "") + chain_[i]->modelId();
    return s;
}

} // namespace guitar_dsp::ai
