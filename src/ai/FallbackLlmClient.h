#pragma once
#include "ai/ILlmClient.h"

#include <memory>
#include <string>
#include <vector>

namespace guitar_dsp::ai {

// Asks each AI in turn until one answers (Settings > Ask the AI: a first
// choice, then the others that are switched on). The reply says who answered;
// when none can, the error lists why each one couldn't.
class FallbackLlmClient : public ILlmClient {
public:
    explicit FallbackLlmClient(std::vector<std::shared_ptr<ILlmClient>> chain) : chain_(std::move(chain)) {}

    LlmReply    generate(const LlmRequest&, CancellationToken* cancel = nullptr) override;
    std::string displayName() const override;
    std::string statusText()  const override;
    std::string modelId()     const override;

    const std::vector<std::shared_ptr<ILlmClient>>& chain() const { return chain_; }

private:
    std::vector<std::shared_ptr<ILlmClient>> chain_;
};

} // namespace guitar_dsp::ai
