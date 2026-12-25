# Sawaal

A chat assistant for Urdu and English, with its own web server written in C++17.
*Sawaal* (سوال) means "question".

![The first screen of Sawaal](docs/welcome.png)

## What it does

- **Answers appear as they are written**, and can be stopped at any moment.
- **Remembers the conversation**, so "explain that again" works.
- **Handles Urdu properly**: right-to-left text, a Nastaliq font, and mixed Urdu and English in one answer.
- **Shows formatted answers**: headings, lists, tables, and coloured code with a copy button.
- **Saves chats in the browser.** They can be downloaded as Markdown, and a deleted chat can be brought back with Undo.
- **Explains problems in plain words**, such as a wrong API key, a reached limit or no internet.
- Works on small screens, in light and dark.

| Urdu | Dark |
|---|---|
| ![An answer in Urdu](docs/urdu.png) | ![An answer with code, in dark colours](docs/dark.png) |

The answers in these pictures are samples used for testing.

## How it works

```mermaid
flowchart LR
    Page["Chat page<br>JavaScript"] <-->|WebSocket| Main["main.cpp<br>Crow web server"]
    Main --> Session["ChatSession<br>one per tab"]
    Session --> Engine["AIEngine<br>greeting or question?"]
    Engine --> Client["LLMClient<br>libcurl"]
    Client <-->|HTTPS stream| Gemini["Google Gemini"]
```

1. The page sends the conversation to the server over a WebSocket, a connection that stays open both ways.
2. `ChatSession` starts a separate thread for the answer, so the server stays free for other tabs.
3. `AIEngine` answers a simple greeting itself. Everything else goes to Gemini.
4. `LLMClient` receives Gemini's answer in small pieces. `GeminiProtocol` puts broken pieces back together and reads them.
5. Each piece goes straight back to the page, which formats it.

| File | Job |
|---|---|
| `src/main.cpp` | Settings, web addresses, start and stop |
| `src/ChatSession` | One open tab: its connection and its answer thread |
| `src/AIEngine` | Instructions for the assistant, greetings, conversation length |
| `src/LLMClient` | The network connection to Gemini, retries, time limits |
| `src/GeminiProtocol` | Gemini's JSON format. Has no network code, so it is easy to test |
| `src/StaticFiles` | Serves the page |
| `Frontend/js` | The page: `app`, `connection`, `markdown`, `store` |

## Safety choices

- The API key stays on the server, in an environment variable. It is never sent to the page or printed.
- The server only accepts connections from the same computer.
- It refuses WebSocket connections from other websites, which could otherwise use up the owner's key.
- Answers are cleaned before they are shown, and a Content Security Policy blocks any script that is not part of the page.
- Pictures in answers are removed, because loading one could leak the conversation to another site.

## Run it on Windows

You need [MSYS2](https://www.msys2.org) and a [Gemini API key](https://aistudio.google.com/apikey).

1. In the **MSYS2 UCRT64** terminal, install the tools:

   ```bash
   pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,asio,curl,nlohmann-json}
   ```

2. Save your key. Run this in PowerShell, then open a new terminal:

   ```powershell
   setx GEMINI_API_KEY "your-key"
   ```

3. Double-click `build.bat`, then `start.bat`.

### Linux

```bash
sudo apt install g++ cmake ninja-build libasio-dev libcurl4-openssl-dev nlohmann-json3-dev
cmake -S . -B build -G Ninja && cmake --build build
GEMINI_API_KEY="your-key" ./build/sawaal
```

Then open <http://localhost:18080>.

### Settings

| Environment variable | Default |
|---|---|
| `GEMINI_API_KEY` | none, required |
| `GEMINI_MODEL` | `gemini-3.6-flash` |
| `GEMINI_THINKING` | `minimal` (also `low`, `medium`, `high`) |
| `SAWAAL_PORT` | `18080` |

## Tests

```bash
ctest --test-dir build --output-on-failure
```

They cover the request format, broken and unusual replies, error messages, conversation trimming, greetings, and streams cut at every possible point.

## Limits

- It runs on one computer for one person. Putting it online would need accounts, HTTPS and a usage limit per person.
- Chats are kept in one browser and do not move between devices.
- Questions are sent to Google, so do not enter private information.

## Credits

Built by Muhammad Navyaan Saleh as a learning project, with help from AI coding assistants (ChatGPT and Claude).

It uses [Crow](https://crowcpp.org), [Asio](https://think-async.com/Asio), [libcurl](https://curl.se/libcurl), [nlohmann/json](https://github.com/nlohmann/json), [marked](https://marked.js.org), [DOMPurify](https://github.com/cure53/DOMPurify) and [highlight.js](https://highlightjs.org). The fonts are Hanken Grotesk, JetBrains Mono and Noto Nastaliq Urdu. Licences are next to each library.
