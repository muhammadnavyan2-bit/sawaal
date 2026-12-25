// Small tests for the parts that do not need the internet.
// Run them with: ctest --test-dir build --output-on-failure

#include <iostream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "AIEngine.h"
#include "GeminiProtocol.h"

namespace
{
    int failures = 0;
    int checks = 0;

    template <typename A, typename B>
    void expectEqual(const std::string& name, const A& actual, const B& expected)
    {
        ++checks;
        if (actual == expected) return;
        ++failures;
        std::cout << "FAILED: " << name << "\n  expected: " << expected << "\n  got:      " << actual << "\n";
    }

    void testRequest()
    {
        const auto body = nlohmann::json::parse(
            gemini::buildRequest({{"user", "What is C++?"}, {"model", "A language."}, {"user", "اور؟"}}, "Be kind.", "low"));

        expectEqual("sends every turn", body["contents"].size(), 3u);
        expectEqual("keeps roles", body["contents"][1]["role"].get<std::string>(), "model");
        expectEqual("keeps Urdu", body["contents"][2]["parts"][0]["text"].get<std::string>(), "اور؟");
        expectEqual("system prompt", body["systemInstruction"]["parts"][0]["text"].get<std::string>(), "Be kind.");
        expectEqual("thinking level", body["generationConfig"]["thinkingConfig"]["thinkingLevel"].get<std::string>(), "low");
    }

    void testReplies()
    {
        const auto many = gemini::parseChunk(
            R"({"candidates":[{"content":{"parts":[{"text":"a"},{"thought":true,"text":"secret"},{"text":"b"}]},"finishReason":"STOP"}]})");
        expectEqual("joins parts and hides thoughts", many.text, "ab");
        expectEqual("finish reason", many.finishReason, "STOP");

        expectEqual("error object", gemini::parseChunk(R"({"error":{"message":"Nope"}})").error, "Nope");
        expectEqual("error in a list", gemini::parseChunk(R"([{"error":{"message":"Nope"}}])").error, "Nope");
        expectEqual("blocked question", gemini::parseChunk(R"({"promptFeedback":{"blockReason":"OTHER"}})").finishReason, "SAFETY");

        for (const char* bad : {"<html>502</html>", "", "[]", "null", "{\"candidates\":[null]}",
                                "{\"candidates\":[{\"content\":{\"parts\":[null, 5]}}]}"})
        {
            expectEqual(std::string("survives ") + bad, gemini::parseChunk(bad).text, "");
        }
    }

    void testErrors()
    {
        const auto mentions = [](const std::string& text, const char* word) { return text.find(word) != std::string::npos; };
        expectEqual("bad key", mentions(gemini::friendlyError(400, R"({"error":{"message":"API key not valid."}})"), "GEMINI_API_KEY"), true);
        expectEqual("limit", mentions(gemini::friendlyError(429, ""), "limit"), true);
        expectEqual("busy", mentions(gemini::friendlyError(503, "<html>"), "busy"), true);
    }

    void testStream()
    {
        const std::string stream = "data: {\"a\":1}\r\n\r\n: comment\n\ndata: {\"b\":\ndata: 2}\n\ndata: last";

        // The network may cut the stream anywhere, so try every chunk size.
        for (std::size_t size = 1; size <= stream.size(); ++size)
        {
            std::vector<std::string> events;
            const auto keep = [&](const std::string& event) { events.push_back(event); };
            gemini::SseParser parser;
            for (std::size_t i = 0; i < stream.size(); i += size) parser.feed(stream.substr(i, size), keep);
            parser.finish(keep);

            expectEqual("event count", events.size(), 3u);
            if (events.size() == 3)
            {
                expectEqual("first event", events[0], "{\"a\":1}");
                expectEqual("event on two lines", events[1], "{\"b\":\n2}");
                expectEqual("event with no ending", events[2], "last");
            }
        }
    }

    void testHistory()
    {
        const std::vector<gemini::Message> chat = {{"user", "1"}, {"model", "2"}, {"user", "3"}, {"model", "4"}, {"user", "5"}};
        expectEqual("keeps all that fit", gemini::trimHistory(chat, 10, 100).size(), 5u);
        expectEqual("starts with the user", gemini::trimHistory(chat, 4, 100).front().text, "3");
        expectEqual("obeys the size limit", gemini::trimHistory(chat, 10, 3).size(), 3u);
        expectEqual("always keeps the newest", gemini::trimHistory(chat, 10, 0).size(), 1u);
    }

    void testGreetings()
    {
        for (const char* text : {"hello", "Hello!", "  HI  ", "Assalam-o-Alaikum", "سلام"})
        {
            expectEqual(std::string("greeting: ") + text, AIEngine::detectIntent(text) == Intent::Greeting, true);
        }
        for (const char* text : {"hi, what is C++?", "history", ""})
        {
            expectEqual(std::string("question: ") + text, AIEngine::detectIntent(text) == Intent::Question, true);
        }
    }
}

int main()
{
    testRequest();
    testReplies();
    testErrors();
    testStream();
    testHistory();
    testGreetings();

    std::cout << checks - failures << " of " << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
