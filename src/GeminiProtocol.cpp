#include "GeminiProtocol.h"

#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace
{
    // Returns the string stored under `key`, or "" if it is missing or not a string.
    std::string textAt(const json& object, const char* key)
    {
        if (!object.is_object()) return "";
        const auto it = object.find(key);
        return it != object.end() && it->is_string() ? it->get<std::string>() : "";
    }
}

namespace gemini
{
    std::string buildRequest(const std::vector<Message>& history,
                             const std::string& systemPrompt,
                             const std::string& thinkingLevel)
    {
        json body;
        body["contents"] = json::array();

        for (const Message& message : history)
        {
            body["contents"].push_back({
                {"role", message.role},
                {"parts", json::array({{{"text", message.text}}})}
            });
        }

        if (!systemPrompt.empty())
        {
            body["systemInstruction"]["parts"] = json::array({{{"text", systemPrompt}}});
        }

        if (!thinkingLevel.empty())
        {
            body["generationConfig"]["thinkingConfig"]["thinkingLevel"] = thinkingLevel;
        }

        return body.dump();
    }

    Chunk parseChunk(const std::string& text)
    {
        Chunk chunk;
        json data = json::parse(text, nullptr, false); // false: report failure, don't throw

        // Errors sometimes arrive wrapped in a list.
        if (data.is_array() && !data.empty())
        {
            json first = data[0];
            data = std::move(first);
        }

        if (!data.is_object()) return chunk;
        chunk.valid = true;

        if (data.contains("error"))
        {
            chunk.error = textAt(data["error"], "message");
            if (chunk.error.empty()) chunk.error = "Gemini reported an error.";
            return chunk;
        }

        if (data.contains("promptFeedback"))
        {
            const std::string reason = textAt(data["promptFeedback"], "blockReason");
            if (!reason.empty()) chunk.finishReason = "SAFETY";
        }

        if (!data.contains("candidates") || !data["candidates"].is_array() || data["candidates"].empty())
        {
            return chunk;
        }

        const json& candidate = data["candidates"][0];
        const std::string reason = textAt(candidate, "finishReason");
        if (!reason.empty()) chunk.finishReason = reason;

        if (!candidate.is_object() || !candidate.contains("content")) return chunk;
        const json& content = candidate["content"];
        if (!content.is_object() || !content.contains("parts") || !content["parts"].is_array()) return chunk;

        for (const json& part : content["parts"])
        {
            // "thought" parts are the model's private notes, not the answer.
            const bool isThought = part.is_object() && part.contains("thought")
                                   && part["thought"].is_boolean() && part["thought"].get<bool>();
            if (!isThought) chunk.text += textAt(part, "text");
        }

        return chunk;
    }

    std::string friendlyError(long status, const std::string& body)
    {
        const std::string detail = parseChunk(body).error;

        if (detail.find("API key") != std::string::npos || status == 401 || status == 403)
        {
            return "Gemini did not accept the API key. Check GEMINI_API_KEY, then restart the server.";
        }
        if (status == 429) return "The Gemini limit for this key has been reached. Wait a minute, then try again.";
        if (status == 404) return "Gemini does not offer this model to your key. Check GEMINI_MODEL, then restart the server.";
        if (status >= 500) return "Gemini is busy right now. Try again in a moment.";
        if (!detail.empty()) return "Gemini could not answer: " + detail;
        return "Gemini sent a reply the server could not read. Try again.";
    }

    std::vector<Message> trimHistory(const std::vector<Message>& history,
                                     std::size_t maxMessages,
                                     std::size_t maxCharacters)
    {
        std::size_t start = history.size();
        std::size_t characters = 0;

        while (start > 0 && history.size() - start < maxMessages)
        {
            const std::size_t length = history[start - 1].text.size();
            const bool isNewest = start == history.size();
            if (!isNewest && characters + length > maxCharacters) break;
            characters += length;
            --start;
        }

        while (start < history.size() && history[start].role != "user") ++start;

        return {history.begin() + static_cast<std::ptrdiff_t>(start), history.end()};
    }

    void SseParser::feed(const std::string& bytes, const Handler& onEvent)
    {
        buffer_ += bytes;

        std::size_t from = 0;
        for (std::size_t end; (end = buffer_.find('\n', from)) != std::string::npos; from = end + 1)
        {
            takeLine(buffer_.substr(from, end - from), onEvent);
        }
        buffer_.erase(0, from);
    }

    void SseParser::finish(const Handler& onEvent)
    {
        if (!buffer_.empty()) takeLine(std::move(buffer_), onEvent);
        buffer_.clear();
        takeLine("", onEvent);
    }

    void SseParser::takeLine(std::string line, const Handler& onEvent)
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (line.empty()) // a blank line ends the event
        {
            if (!event_.empty()) onEvent(event_);
            event_.clear();
            return;
        }

        if (line.compare(0, 5, "data:") != 0) return;

        const std::size_t from = line.size() > 5 && line[5] == ' ' ? 6 : 5;
        if (!event_.empty()) event_ += '\n';
        event_ += line.substr(from);
    }
}
