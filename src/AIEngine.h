#pragma once

#include <string>
#include <vector>

#include "LLMClient.h"

enum class Intent
{
    Greeting,
    Question
};

// Decides what to do with a message: answer a simple greeting itself,
// or pass the conversation on to Gemini.
class AIEngine
{
public:
    explicit AIEngine(LLMClient client);

    LLMResult respond(const std::vector<gemini::Message>& history,
                      const LLMClient::OnText& onText,
                      const LLMClient::IsCancelled& isCancelled) const;

    static Intent detectIntent(const std::string& question);

    // Lowercases English letters, drops punctuation and squeezes spaces.
    static std::string normalize(const std::string& text);

private:
    LLMClient client_;
};
