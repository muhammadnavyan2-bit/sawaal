#include "AIEngine.h"

#include <array>
#include <utility>

namespace
{
    constexpr std::size_t kMaxMessages = 40;
    constexpr std::size_t kMaxCharacters = 120000;

    const char* const kSystemPrompt =
        "You are Sawaal, a friendly assistant for people who read Urdu and English. "
        "Reply in the language the person used. If they write Urdu in English letters, reply the same way. "
        "Start with the answer, then explain in simple words. "
        "Use Markdown for lists, tables and code, and name the language on every code block. "
        "Write maths in plain text, not LaTeX. "
        "If you are not sure about something, say so.";

    bool startsWithUrdu(const std::string& text)
    {
        // Urdu letters begin with these bytes in UTF-8.
        const auto first = text.empty() ? 0 : static_cast<unsigned char>(text[0]);
        return first >= 0xD8 && first <= 0xDB;
    }
}

AIEngine::AIEngine(LLMClient client) : client_(std::move(client)) {}

LLMResult AIEngine::respond(const std::vector<gemini::Message>& history,
                            const LLMClient::OnText& onText,
                            const LLMClient::IsCancelled& isCancelled) const
{
    // Only the first message can be a plain greeting. Later on, "hi" may mean something.
    if (history.size() == 1 && detectIntent(history[0].text) == Intent::Greeting)
    {
        onText(startsWithUrdu(history[0].text)
                   ? "السلام علیکم! میں سوال ہوں۔ آپ مجھ سے اردو یا انگریزی میں کچھ بھی پوچھ سکتے ہیں۔"
                   : "Hello! I'm Sawaal. Ask me anything, in Urdu or English.");
        LLMResult result;
        result.ok = true;
        result.finishReason = "STOP";
        return result;
    }

    return client_.stream(gemini::trimHistory(history, kMaxMessages, kMaxCharacters),
                          kSystemPrompt, onText, isCancelled);
}

Intent AIEngine::detectIntent(const std::string& question)
{
    static const std::array<const char*, 11> greetings = {
        "hello", "hi", "hey", "salam", "assalam o alaikum", "assalamualaikum", "good morning",
        "good evening", "سلام", "السلام علیکم", "ہیلو"};

    const std::string text = normalize(question);
    for (const char* greeting : greetings)
    {
        if (text == greeting) return Intent::Greeting;
    }
    return Intent::Question;
}

std::string AIEngine::normalize(const std::string& text)
{
    std::string result;
    bool needsSpace = false;

    for (const char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        const bool isLetterOrDigit = byte >= 0x80 // part of a non-English letter
                                     || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!isLetterOrDigit)
        {
            needsSpace = !result.empty();
            continue;
        }
        if (needsSpace) result += ' ';
        needsSpace = false;
        result += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return result;
}
