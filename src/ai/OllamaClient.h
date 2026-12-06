#pragma once
#include "ai/ILlmClient.h"
#include "ai/IHttpTransport.h"

#include <mutex>

#include <vector>

namespace guitar_dsp::ai {

class OllamaClient : public ILlmClient {
public:
    OllamaClient(IHttpTransport& http,
                 std::string     endpoint,
                 std::string     modelTag);

    LlmReply    generate(const LlmRequest&,
                         CancellationToken* cancel = nullptr) override;
    std::string displayName() const override;
    std::string statusText()  const override;
    std::string modelId()     const override { return "ollama:" + modelTag_; }

    static bool                     isRunning(IHttpTransport& http,
                                              const std::string& endpoint);
    static std::vector<std::string> listInstalledModels(IHttpTransport& http,
                                                        const std::string& endpoint);

private:
    IHttpTransport& http_;
    std::string     endpoint_;
    std::string     modelTag_;
    // The installed model actually used: "llama3.2" asks for llama3.2:latest,
    // which may not be there when only llama3.2:3b is. Resolved on the first
    // request (see resolveTag) and remembered.
    mutable std::mutex tagMutex_;
    std::string        resolvedTag_;
    std::string usedTag() const;
    struct ChatResult { LlmReply reply; bool notFound = false; };
    ChatResult chat_(const LlmRequest&, CancellationToken*);

public:
    // Picks the installed model for a wanted tag: the exact name, else one of
    // the same family ("llama3.2" -> "llama3.2:3b"), else "" (not installed).
    static std::string resolveTag(const std::string& wanted, const std::vector<std::string>& installed);
};

} // namespace guitar_dsp::ai
