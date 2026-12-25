#pragma once

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "crow/websocket.h"

#include "AIEngine.h"

// One open browser tab.
//
// Gemini can take many seconds, and the web server must stay free during that
// time, so every answer is written on its own thread. The tab may close while
// that thread is still working, so the connection is only touched under a lock.
class ChatSession : public std::enable_shared_from_this<ChatSession>
{
public:
    ChatSession(crow::websocket::connection& connection, const AIEngine& engine);

    void onMessage(const std::string& text);
    void onClose();

private:
    void startAnswer(std::vector<gemini::Message> history);
    void send(const std::string& json);
    void sendError(const std::string& message);

    std::mutex mutex_;
    crow::websocket::connection* connection_;
    const AIEngine& engine_;
    std::atomic<bool> isBusy_{false};
    std::atomic<bool> isCancelled_{false};
};

// All the open tabs.
class SessionList
{
public:
    void open(crow::websocket::connection& connection, const AIEngine& engine);
    std::shared_ptr<ChatSession> find(crow::websocket::connection& connection);
    void close(crow::websocket::connection& connection);

    // Called once when the program ends. Waits for answers still being written.
    void closeAll();

private:
    std::mutex mutex_;
    std::map<crow::websocket::connection*, std::shared_ptr<ChatSession>> sessions_;
};
