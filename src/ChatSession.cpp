#include "ChatSession.h"

#include <chrono>
#include <condition_variable>
#include <thread>
#include <utility>

#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace
{
    constexpr std::size_t kMaxMessageBytes = 32000;

    // Counts the answers being written, so the program can wait for them to end.
    std::mutex workersMutex;
    std::condition_variable workersChanged;
    int workers = 0;

    struct WorkerCount
    {
        WorkerCount() { std::lock_guard<std::mutex> lock(workersMutex); ++workers; }
        ~WorkerCount()
        {
            std::lock_guard<std::mutex> lock(workersMutex);
            --workers;
            workersChanged.notify_all();
        }
    };

    // Reads the conversation the browser sent. Returns false if it is not valid.
    bool readHistory(const json& request, std::vector<gemini::Message>& history)
    {
        if (!request.contains("messages") || !request["messages"].is_array()) return false;

        for (const json& item : request["messages"])
        {
            if (!item.is_object() || !item.contains("role") || !item.contains("text")) return false;
            if (!item["role"].is_string() || !item["text"].is_string()) return false;

            gemini::Message message{item["role"].get<std::string>(), item["text"].get<std::string>()};
            if (message.role != "user" && message.role != "model") return false;
            history.push_back(std::move(message));
        }
        return !history.empty() && history.back().role == "user" && !history.back().text.empty();
    }
}

ChatSession::ChatSession(crow::websocket::connection& connection, const AIEngine& engine)
    : connection_(&connection), engine_(engine) {}

void ChatSession::onMessage(const std::string& text)
{
    const json request = json::parse(text, nullptr, false);
    if (!request.is_object() || !request.contains("type") || !request["type"].is_string())
    {
        sendError("The server could not read that message. Reload the page, then try again.");
        return;
    }

    const std::string type = request["type"].get<std::string>();
    if (type == "stop")
    {
        isCancelled_ = true;
        return;
    }

    std::vector<gemini::Message> history;
    if (type != "chat" || !readHistory(request, history))
    {
        sendError("The server could not read that message. Reload the page, then try again.");
        return;
    }
    if (history.back().text.size() > kMaxMessageBytes)
    {
        sendError("That message is too long. Shorten it or send it in parts.");
        return;
    }
    if (isBusy_.exchange(true))
    {
        sendError("Still answering your last question. Stop it or wait for it to finish.");
        return;
    }

    isCancelled_ = false;
    startAnswer(std::move(history));
}

void ChatSession::startAnswer(std::vector<gemini::Message> history)
{
    auto count = std::make_shared<WorkerCount>();

    // `self` keeps this session alive until the thread is done with it.
    std::thread([self = shared_from_this(), history = std::move(history), count]
    {
        const auto isCancelled = [&] { return self->isCancelled_.load(); };
        const auto onText = [&](const std::string& text)
        {
            self->send(json{{"type", "delta"}, {"text", text}}.dump());
        };

        const LLMResult result = self->engine_.respond(history, onText, isCancelled);

        // Free the session before the last message, so a quick next question is accepted.
        self->isBusy_ = false;

        if (result.cancelled) self->send(json{{"type", "done"}, {"finish", "STOPPED"}}.dump());
        else if (result.ok) self->send(json{{"type", "done"}, {"finish", result.finishReason}}.dump());
        else self->sendError(result.error);
    }).detach();
}

void ChatSession::onClose()
{
    isCancelled_ = true;
    std::lock_guard<std::mutex> lock(mutex_);
    connection_ = nullptr;
}

void ChatSession::send(const std::string& text)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (connection_ != nullptr) connection_->send_text(text);
}

void ChatSession::sendError(const std::string& message)
{
    send(json{{"type", "error"}, {"message", message}}.dump());
}

void SessionList::open(crow::websocket::connection& connection, const AIEngine& engine)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sessions_[&connection] = std::make_shared<ChatSession>(connection, engine);
}

std::shared_ptr<ChatSession> SessionList::find(crow::websocket::connection& connection)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = sessions_.find(&connection);
    return it == sessions_.end() ? nullptr : it->second;
}

void SessionList::close(crow::websocket::connection& connection)
{
    const std::shared_ptr<ChatSession> session = find(connection);
    if (!session) return;
    session->onClose();

    std::lock_guard<std::mutex> lock(mutex_);
    sessions_.erase(&connection);
}

void SessionList::closeAll()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [connection, session] : sessions_) session->onClose();
        sessions_.clear();
    }

    std::unique_lock<std::mutex> lock(workersMutex);
    workersChanged.wait_for(lock, std::chrono::seconds(5), [] { return workers == 0; });
}
