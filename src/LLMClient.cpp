#include "LLMClient.h"

#include <chrono>
#include <memory>
#include <thread>
#include <utility>

#include <curl/curl.h>

namespace
{
    // These free the libcurl objects automatically, even if we return early.
    using CurlHandle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
    using CurlHeaders = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;

    struct Transfer
    {
        CURL* curl = nullptr;
        gemini::SseParser parser;
        gemini::SseParser::Handler onEvent;
        const LLMClient::IsCancelled* isCancelled = nullptr;
        std::string errorBody;
    };

    // libcurl calls this every time some bytes arrive.
    size_t onBytes(char* data, size_t size, size_t count, void* userData)
    {
        auto& transfer = *static_cast<Transfer*>(userData);
        const size_t length = size * count;

        long status = 0;
        curl_easy_getinfo(transfer.curl, CURLINFO_RESPONSE_CODE, &status);

        if (status == 200)
        {
            transfer.parser.feed(std::string(data, length), transfer.onEvent);
        }
        else if (transfer.errorBody.size() < 64 * 1024)
        {
            transfer.errorBody.append(data, length);
        }
        return length;
    }

    // libcurl calls this about once a second or more. Returning 1 stops the download.
    int onProgress(void* userData, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
    {
        return (*static_cast<Transfer*>(userData)->isCancelled)() ? 1 : 0;
    }

    std::string networkError(CURLcode code)
    {
        switch (code)
        {
            case CURLE_OPERATION_TIMEDOUT:
                return "Gemini took too long to answer. Try again.";
            case CURLE_COULDNT_RESOLVE_HOST:
            case CURLE_COULDNT_RESOLVE_PROXY:
            case CURLE_COULDNT_CONNECT:
                return "The server could not reach Gemini. Check your internet connection, then try again.";
            default:
                return std::string("The connection to Gemini failed (") + curl_easy_strerror(code) + "). Try again.";
        }
    }
}

LLMClient::LLMClient(LLMConfig config) : config_(std::move(config)) {}

LLMResult LLMClient::stream(const std::vector<gemini::Message>& history,
                            const std::string& systemPrompt,
                            const OnText& onText,
                            const IsCancelled& isCancelled) const
{
    if (config_.apiKey.empty())
    {
        LLMResult result;
        result.error = "No Gemini API key was found. Set GEMINI_API_KEY, then restart the server.";
        return result;
    }

    const std::string body = gemini::buildRequest(history, systemPrompt, config_.thinkingLevel);

    // Gemini is sometimes briefly busy. Try up to three times, but only if
    // nothing has been shown yet, so the answer never repeats itself.
    for (int tryNumber = 1;; ++tryNumber)
    {
        long httpStatus = 0;
        bool sentText = false;
        LLMResult result = attempt(body, onText, isCancelled, httpStatus, sentText);

        const bool isBusy = httpStatus == 500 || httpStatus == 503;
        if (result.ok || result.cancelled || sentText || !isBusy || tryNumber == 3) return result;

        for (int waited = 0; waited < tryNumber * 10; ++waited)
        {
            if (isCancelled())
            {
                result.cancelled = true;
                return result;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

LLMResult LLMClient::attempt(const std::string& body, const OnText& onText,
                             const IsCancelled& isCancelled, long& httpStatus, bool& sentText) const
{
    LLMResult result;

    CurlHandle curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl)
    {
        result.error = "The server could not start a connection. Restart it, then try again.";
        return result;
    }

    // The key goes in a header, never in the address, so it stays out of logs.
    CurlHeaders headers(nullptr, curl_slist_free_all);
    headers.reset(curl_slist_append(headers.release(), "Content-Type: application/json"));
    headers.reset(curl_slist_append(headers.release(), ("x-goog-api-key: " + config_.apiKey).c_str()));

    const std::string url = config_.baseUrl + "/v1beta/models/" + config_.model + ":streamGenerateContent?alt=sse";

    std::string streamError;
    bool sawReply = false;

    Transfer transfer;
    transfer.curl = curl.get();
    transfer.isCancelled = &isCancelled;
    transfer.onEvent = [&](const std::string& payload)
    {
        const gemini::Chunk chunk = gemini::parseChunk(payload);
        if (!chunk.valid) return;
        sawReply = true;
        if (!chunk.error.empty()) streamError = chunk.error;
        if (!chunk.finishReason.empty()) result.finishReason = chunk.finishReason;
        if (!chunk.text.empty() && !isCancelled())
        {
            sentText = true;
            onText(chunk.text);
        }
    };

    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, onBytes);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, onProgress);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &transfer);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 180L);
    // Give up if nothing at all arrives for 45 seconds.
    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 45L);

    const CURLcode code = curl_easy_perform(curl.get());
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &httpStatus);

    if (isCancelled())
    {
        result.cancelled = true;
        return result;
    }
    if (code != CURLE_OK)
    {
        result.error = networkError(code);
        return result;
    }
    if (httpStatus != 200)
    {
        result.error = gemini::friendlyError(httpStatus, transfer.errorBody);
        return result;
    }

    transfer.parser.finish(transfer.onEvent);

    if (!streamError.empty())
    {
        result.error = "Gemini stopped early: " + streamError;
    }
    else if (!sawReply)
    {
        result.error = gemini::friendlyError(httpStatus, "");
    }
    else if (!sentText)
    {
        const bool isBlocked = result.finishReason == "SAFETY" || result.finishReason == "PROHIBITED_CONTENT";
        result.error = isBlocked ? "Gemini declined to answer this question. Try asking it another way."
                                 : "Gemini sent an empty answer. Try again.";
    }
    else
    {
        result.ok = true;
    }
    return result;
}
