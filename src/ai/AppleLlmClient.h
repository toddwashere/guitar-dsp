#pragma once
#include "ai/ILlmClient.h"

#include <string>

namespace guitar_dsp::ai {

// Apple's on-device model (Apple Intelligence via the Foundation Models
// framework, macOS 26 / iOS 26+, AppleLlmBridge.swift). Private, free,
// offline, no key; a small model (~3B), good at short replies. Needs Apple
// silicon / a recent iPhone with Apple Intelligence turned on. Elsewhere
// (older systems, Windows, Android) it reports itself unavailable.
class AppleLlmClient : public ILlmClient {
public:
    enum Availability { Available = 0, DeviceNotEligible = 1, TurnedOff = 2, NotReady = 3, SystemTooOld = 4,
                        Other = 5, NotOnThisPlatform = 6 };
    static Availability availability();
    static std::string  availabilityText(Availability);   // for Settings

    LlmReply    generate(const LlmRequest&, CancellationToken* cancel = nullptr) override;
    std::string displayName() const override { return "Apple Intelligence (on this device)"; }
    std::string statusText()  const override { return availabilityText(availability()); }
    std::string modelId()     const override { return "apple"; }

    // The prompt the model sees: earlier turns as a short transcript, then the
    // newest message. (The system message becomes the session's instructions.)
    static std::string buildPrompt(const std::vector<Message>& messages);
};

} // namespace guitar_dsp::ai
