#pragma once

#include <functional>
#include <string>
#include <vector>

// Everything that knows what Gemini's JSON looks like.
// These functions never touch the network, so they can be tested on their own.
namespace gemini
{
    struct Message
    {
        std::string role; // "user" or "model"
        std::string text;
    };

    struct Chunk
    {
        std::string text;
        std::string finishReason;
        std::string error;
        bool valid = false;
    };

    // Turns a conversation into the request body Gemini expects.
    std::string buildRequest(const std::vector<Message>& history,
                             const std::string& systemPrompt,
                             const std::string& thinkingLevel);

    // Reads one JSON reply. Never throws: check `valid` and `error`.
    Chunk parseChunk(const std::string& json);

    // Turns an HTTP status and Gemini's own message into something a person can act on.
    std::string friendlyError(long httpStatus, const std::string& body);

    // Keeps the newest messages that fit, always starting with a user message.
    std::vector<Message> trimHistory(const std::vector<Message>& history,
                                     std::size_t maxMessages,
                                     std::size_t maxCharacters);

    // Gemini streams its answer as "server-sent events": lines that start with
    // "data:", split at random points by the network. This puts them back together.
    class SseParser
    {
    public:
        using Handler = std::function<void(const std::string& payload)>;

        void feed(const std::string& bytes, const Handler& onEvent);
        void finish(const Handler& onEvent);

    private:
        void takeLine(std::string line, const Handler& onEvent);

        std::string buffer_;
        std::string event_;
    };
}
