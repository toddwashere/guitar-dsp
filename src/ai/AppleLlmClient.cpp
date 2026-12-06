#include "ai/AppleLlmClient.h"
#include "ai/CancellationToken.h"

#if GUITAR_DSP_APPLE_LLM
#include "ai/AppleLlmBridge.h"
#endif

#include <algorithm>

namespace guitar_dsp::ai {

AppleLlmClient::Availability AppleLlmClient::availability() {
#if GUITAR_DSP_APPLE_LLM
    return static_cast<Availability>(std::clamp<int>(gs_apple_llm_availability(), 0, 5));
#else
    return NotOnThisPlatform;
#endif
}

std::string AppleLlmClient::availabilityText(Availability a) {
    switch (a) {
        case Available:         return "Ready (on this device)";
        case DeviceNotEligible: return "This device can't run Apple Intelligence";
        case TurnedOff:         return "Turn on Apple Intelligence in System Settings";
        case NotReady:          return "Apple Intelligence is still downloading its model";
        case SystemTooOld:      return "Needs macOS 26 / iOS 26 or later";
        case NotOnThisPlatform: return "Only on Apple devices";
        case Other:             break;
    }
    return "Apple Intelligence is unavailable";
}

std::string AppleLlmClient::buildPrompt(const std::vector<Message>& messages) {
    std::vector<const Message*> turns;
    for (const auto& m : messages) if (m.role != Message::Role::System) turns.push_back(&m);
    if (turns.empty()) return {};
    if (turns.size() == 1) return turns.back()->text;
    std::string p = "The conversation so far:\n";
    for (std::size_t i = 0; i + 1 < turns.size(); ++i)
        p += (turns[i]->role == Message::Role::User ? "Player: " : "You: ") + turns[i]->text + "\n";
    p += "\nReply to the player's newest message:\n" + turns.back()->text;
    return p;
}

LlmReply AppleLlmClient::generate(const LlmRequest& req, CancellationToken* cancel) {
    LlmReply out;
    const auto a = availability();
    if (a != Available) { out.error = availabilityText(a); return out; }
#if GUITAR_DSP_APPLE_LLM
    std::string instructions;
    for (const auto& m : req.messages) if (m.role == Message::Role::System) instructions = m.text;
    const auto prompt = buildPrompt(req.messages);
    if (prompt.empty()) { out.error = "nothing to answer"; return out; }
    auto isCancelled = [](void* ctx) -> int32_t {
        return ctx != nullptr && static_cast<CancellationToken*>(ctx)->isCancelled() ? 1 : 0;
    };
    int32_t isError = 0;
    // The first answer after launch also loads the model: give it time.
    const double timeout = std::max(30.0, static_cast<double>(req.timeout.count()) / 1000.0);
    char* text = gs_apple_llm_respond(instructions.c_str(), prompt.c_str(), timeout, isCancelled, cancel, &isError);
    const std::string s = text != nullptr ? text : "";
    gs_apple_llm_free(text);
    if (isError != 0 || s.empty()) out.error = s.empty() ? "Apple Intelligence sent no text" : s;
    else out.text = s;
#else
    (void) req; (void) cancel;
#endif
    return out;
}

} // namespace guitar_dsp::ai
