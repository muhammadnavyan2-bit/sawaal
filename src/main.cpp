#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>

#include <asio.hpp>
#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include "crow/app.h"

#include "AIEngine.h"
#include "ChatSession.h"
#include "StaticFiles.h"

namespace
{
    std::string setting(const char* name, const std::string& fallback)
    {
        const char* value = std::getenv(name);
        return value != nullptr && *value != '\0' ? value : fallback;
    }

    // True if something on this computer already answers on the port.
    bool isPortTaken(int port)
    {
        asio::io_context context;
        asio::ip::tcp::socket socket(context);
        asio::error_code error;
        socket.connect({asio::ip::address_v4::loopback(), static_cast<std::uint16_t>(port)}, error);
        return !error;
    }

    int readPort()
    {
        const int port = std::atoi(setting("SAWAAL_PORT", "18080").c_str());
        return port > 0 && port < 65536 ? port : 18080;
    }
}

int main(int, char* argv[])
{
    const int port = readPort();
    const std::string portText = std::to_string(port);

    LLMConfig config;
    config.apiKey = setting("GEMINI_API_KEY", "");
    config.model = setting("GEMINI_MODEL", config.model);
    config.thinkingLevel = setting("GEMINI_THINKING", config.thinkingLevel);
    config.baseUrl = setting("GEMINI_BASE_URL", config.baseUrl);

    const StaticFiles files(findFrontend(argv[0]));
    if (files.empty())
    {
        std::cerr << "The Frontend folder was not found. Start the server from the project folder.\n";
        return 1;
    }

    if (isPortTaken(port))
    {
        std::cerr << "Port " << port << " is already in use. Sawaal may be running in another window.\n"
                  << "Open http://localhost:" << port << " or close that window first.\n";
        return 1;
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);
    const AIEngine engine{LLMClient(config)};

    // Only this computer may use the server. Other websites open in the same
    // browser are turned away too, so they cannot spend the owner's API key.
    const auto isLocalHost = [&](const std::string& host)
    {
        return host == "localhost:" + portText || host == "127.0.0.1:" + portText;
    };

    crow::SimpleApp app;
    app.loglevel(crow::LogLevel::Warning);

    CROW_ROUTE(app, "/")([&](const crow::request& request)
    {
        if (!isLocalHost(request.get_header_value("Host"))) return crow::response(403);
        return files.get("index.html");
    });

    CROW_ROUTE(app, "/api/health")([&](const crow::request& request)
    {
        if (!isLocalHost(request.get_header_value("Host"))) return crow::response(403);
        const nlohmann::json body = {{"model", config.model}, {"hasKey", !config.apiKey.empty()}};
        crow::response response(body.dump());
        response.set_header("Content-Type", "application/json");
        response.set_header("Cache-Control", "no-store");
        return response;
    });

    // Any other address is looked up in the list of page files.
    CROW_CATCHALL_ROUTE(app)([&](const crow::request& request, crow::response& response)
    {
        response = isLocalHost(request.get_header_value("Host"))
                       ? files.get(request.url.substr(request.url.empty() ? 0 : 1))
                       : crow::response(403);
        // No response.end() here: Crow already calls it for this kind of route.
    });

    SessionList sessions;

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .max_payload(2 * 1024 * 1024)
        .onaccept([&](const crow::request& request, std::optional<crow::response>& refusal, void**)
        {
            const std::string host = request.get_header_value("Host");
            if (!isLocalHost(host) || request.get_header_value("Origin") != "http://" + host)
            {
                refusal = crow::response(403);
            }
        })
        .onopen([&](crow::websocket::connection& connection) { sessions.open(connection, engine); })
        .onmessage([&](crow::websocket::connection& connection, const std::string& text, bool)
        {
            if (const auto session = sessions.find(connection)) session->onMessage(text);
        })
        .onclose([&](crow::websocket::connection& connection, const std::string&, std::uint16_t)
        {
            sessions.close(connection);
        });

    std::cout << "Sawaal is starting at http://localhost:" << port << "\n"
              << "Model: " << config.model << "\n"
              << (config.apiKey.empty() ? "No API key yet. Set GEMINI_API_KEY, then restart.\n" : "")
              << "Press Ctrl+C to stop." << std::endl;

    int exitCode = 0;
    try
    {
        app.bindaddr("127.0.0.1").port(static_cast<std::uint16_t>(port)).multithreaded().run();
    }
    catch (const std::exception& error)
    {
        std::cerr << "The server could not start: " << error.what() << "\n";
        exitCode = 1;
    }

    sessions.closeAll();
    curl_global_cleanup();
    return exitCode;
}
