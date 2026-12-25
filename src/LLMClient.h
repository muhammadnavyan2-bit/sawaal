#pragma once

#include <functional>
#include <string>
#include <vector>

#include "GeminiProtocol.h"

struct LLMConfig
{
    std::string apiKey;
    std::string model = "gemini-3.6-flash";
    std::string thinkingLevel = "minimal";
    std::string baseUrl = "https://generativelanguage.googleapis.com";
};

struct LLMResult
{
    bool ok = false;
    bool cancelled = false;
    std::string finishReason;
    std::string error;
};

// Sends a conversation to Gemini and hands back the answer piece by piece.
class LLMClient
{
public:
    using OnText = std::function<void(const std::string& text)>;
    using IsCancelled = std::function<bool()>;

    explicit LLMClient(LLMConfig config);

    LLMResult stream(const std::vector<gemini::Message>& history,
                     const std::string& systemPrompt,
                     const OnText& onText,
                     const IsCancelled& isCancelled) const;

private:
    LLMResult attempt(const std::string& body, const OnText& onText,
                      const IsCancelled& isCancelled, long& httpStatus, bool& sentText) const;

    LLMConfig config_;
};
