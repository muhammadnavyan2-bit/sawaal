import { Connection } from "./connection.js";
import { isMostlyUrdu, renderMarkdown } from "./markdown.js";
import { createChat, loadChats, saveChats, titleFrom, toMarkdown } from "./store.js";

const $ = (id) => document.getElementById(id);
const el = {
    sidebar: $("sidebar"), shade: $("shade"), openMenu: $("open-menu"), list: $("chat-list"), title: $("chat-title"),
    export: $("export"), notice: $("notice"), scroller: $("scroller"), welcome: $("welcome"), messages: $("messages"),
    toBottom: $("to-bottom"), composer: $("composer"), prompt: $("prompt"), send: $("send"), stop: $("stop"),
    toast: $("toast"), announcer: $("announcer"),
};

const connection = new Connection();
let chats = loadChats();
let current = createChat(); // joins the list when its first question is sent
let answering = null;       // { chat, message, body } while an answer is arriving
let followsAnswer = true;   // false once the reader scrolls up

const make = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text) node.textContent = text;
    return node;
};
const makeButton = (label, onClick) => {
    const button = make("button", "", label);
    button.type = "button";
    button.addEventListener("click", onClick);
    return button;
};

/* ---------- Drawing ---------- */

function draw() {
    drawList();
    el.title.textContent = current.title;
    el.title.classList.toggle("urdu", isMostlyUrdu(current.title));
    document.title = current.messages.length ? `${current.title} - Sawaal` : "Sawaal";
    el.welcome.hidden = current.messages.length > 0;
    el.export.hidden = current.messages.length === 0;
    el.messages.replaceChildren(...current.messages.map(drawMessage));
    updateComposer();
}

function drawList() {
    el.list.replaceChildren(...chats.map((chat) => {
        const item = make("li");
        if (chat === current) item.dataset.active = "";
        const open = makeButton(chat.title, () => openChat(chat));
        open.className = isMostlyUrdu(chat.title) ? "open urdu" : "open";
        open.dir = "auto";
        if (chat === current) open.setAttribute("aria-current", "true");
        const remove = makeButton("", () => removeChat(chat));
        remove.className = "remove";
        remove.setAttribute("aria-label", `Delete chat: ${chat.title}`);
        remove.title = "Delete chat";
        remove.innerHTML = '<svg viewBox="0 0 24 24"><path d="M5 7h14M10 7V4h4v3m3 0-1 13H8L7 7"/></svg>';
        item.append(open, remove);
        return item;
    }));
}

function drawMessage(message, index) {
    const row = make("article", `message ${message.role === "user" ? "user" : "model"}`);
    row.setAttribute("aria-label", message.role === "user" ? "You asked" : "Sawaal answered");
    const body = make("div", "body");

    if (message.role === "user") {
        body.dir = "auto";
        body.textContent = message.text;
        body.classList.toggle("urdu", isMostlyUrdu(message.text));
        row.append(body);
        return row;
    }

    body.classList.add("answer");
    row.append(body);
    const isArriving = answering?.message === message;
    if (isArriving) answering.body = body;

    if (message.text) renderMarkdown(body, message.text);
    else if (isArriving) drawWaiting(body);
    if (isArriving) return row;

    const isLast = index === current.messages.length - 1;
    if (message.error) {
        const failure = make("div", "failure");
        failure.append(make("p", "", message.error));
        if (isLast) failure.append(makeButton("Try again", answerAgain));
        row.append(failure);
    }
    if (message.finish === "STOPPED") row.append(make("p", "stopped", "You stopped this answer."));
    if (message.finish === "MAX_TOKENS") row.append(make("p", "stopped", "This answer reached its length limit. Ask Sawaal to continue."));

    if (!message.error) {
        const actions = make("div", "actions");
        if (message.text) {
            actions.append(makeButton("Copy", (event) => copy(message.text, event.currentTarget)));
        }
        if (isLast) actions.append(makeButton("Answer again", answerAgain));
        row.append(actions);
    }
    return row;
}

function drawWaiting(body) {
    const waiting = make("div", "waiting");
    waiting.append(make("i"), make("span", "", "Thinking"));
    body.replaceChildren(waiting);
}

/* ---------- Asking ---------- */

function ask(question) {
    const text = question.trim();
    if (!text || answering) return;

    if (current.messages.length === 0) {
        current.title = titleFrom(text);
        chats.unshift(current);
    } else {
        chats = [current, ...chats.filter((chat) => chat !== current)]; // newest first
    }
    current.messages.push({ role: "user", text });
    el.prompt.value = "";
    requestAnswer();
}

function answerAgain() {
    if (answering) return;
    if (current.messages.at(-1)?.role === "model") current.messages.pop();
    requestAnswer();
}

function requestAnswer() {
    const chat = current;
    const message = { role: "model", text: "" };
    // Failed answers are not part of the conversation, so Gemini does not see them.
    const history = withoutFailures(chat.messages);
    chat.messages.push(message);
    answering = { chat, message, body: null };
    followsAnswer = true;
    save();
    draw();
    scrollToEnd();

    let isDrawQueued = false;
    const finish = (details) => {
        Object.assign(message, details);
        answering = null;
        save();
        if (chat === current) {
            draw();
            keepUp();
        }
        el.announcer.textContent = details.error || "Answer ready";
    };

    connection.ask(history, {
        onText(text) {
            message.text += text;
            if (isDrawQueued) return;
            isDrawQueued = true;
            // Redraw at most about 12 times a second, however fast the text comes.
            setTimeout(() => {
                isDrawQueued = false;
                if (answering?.message !== message || chat !== current) return;
                renderMarkdown(answering.body, message.text);
                keepUp();
            }, 80);
        },
        onDone: (reason) => finish({ finish: reason }),
        onError: (error) => finish({ error }),
    });
}

function withoutFailures(messages) {
    const kept = [];
    for (const message of messages) {
        if (message.role === "model" && !message.text) {
            if (kept.at(-1)?.role === "user") kept.pop(); // its question was never answered
        } else {
            kept.push({ role: message.role, text: message.text });
        }
    }
    return kept;
}

/* ---------- Chats ---------- */

function openChat(chat) {
    current = chat;
    followsAnswer = true;
    closeMenu();
    draw();
    scrollToEnd();
}

function newChat() {
    openChat(createChat());
    el.prompt.focus();
}

function removeChat(chat) {
    if (answering?.chat === chat) connection.stop();
    const index = chats.indexOf(chat);
    chats.splice(index, 1);
    save();
    const wasOpen = chat === current;
    if (wasOpen) current = createChat();
    draw();
    showToast("Chat deleted", () => {
        chats.splice(index, 0, chat);
        if (wasOpen && current.messages.length === 0) current = chat;
        save();
        draw();
    });
}

function save() {
    if (!saveChats(chats)) showNotice("This browser is not saving your chats. Download the ones you want to keep.");
}

function downloadChat() {
    const link = make("a");
    link.href = URL.createObjectURL(new Blob([toMarkdown(current)], { type: "text/markdown" }));
    link.download = `${current.title.replace(/[^\p{L}\p{M}\p{N} _-]/gu, "").trim() || "chat"}.md`;
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

/* ---------- Small helpers ---------- */

async function copy(text, button) {
    const label = button.textContent;
    try {
        await navigator.clipboard.writeText(text);
        button.textContent = "Copied";
    } catch {
        button.textContent = "Select the text to copy it";
    }
    setTimeout(() => { button.textContent = label; }, 1600);
}

let toastTimer;
function showToast(text, onUndo) {
    const [label, button] = el.toast.children;
    label.textContent = text;
    button.hidden = !onUndo;
    button.onclick = () => { el.toast.hidden = true; onUndo?.(); };
    el.toast.hidden = false;
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { el.toast.hidden = true; }, 6000);
}

function showNotice(text) {
    el.notice.textContent = text;
    el.notice.hidden = !text;
}

const isAtEnd = () => el.scroller.scrollHeight - el.scroller.scrollTop - el.scroller.clientHeight < 80;
function scrollToEnd() { el.scroller.scrollTop = el.scroller.scrollHeight; }
function keepUp() {
    if (followsAnswer) scrollToEnd();
    el.toBottom.hidden = isAtEnd();
}

function updateComposer() {
    el.send.hidden = Boolean(answering);
    el.stop.hidden = !answering;
    el.send.disabled = !el.prompt.value.trim();
    el.prompt.classList.toggle("urdu", isMostlyUrdu(el.prompt.value));
    el.prompt.style.height = "auto";
    el.prompt.style.height = `${el.prompt.scrollHeight}px`;
}

function openMenu() {
    el.sidebar.classList.add("is-open");
    el.shade.hidden = false;
    el.openMenu.setAttribute("aria-expanded", "true");
    $("close-menu").focus();
}
function closeMenu() {
    if (!el.sidebar.classList.contains("is-open")) return;
    el.sidebar.classList.remove("is-open");
    el.shade.hidden = true;
    el.openMenu.setAttribute("aria-expanded", "false");
    el.openMenu.focus();
}

async function checkServer() {
    try {
        const health = await (await fetch("/api/health")).json();
        if (!health.hasKey) showNotice("No Gemini API key was found. Set GEMINI_API_KEY, then restart the server.");
    } catch {
        showNotice("The Sawaal server is not running. Start it, then reload this page.");
    }
}

/* ---------- Events ---------- */

el.composer.addEventListener("submit", (event) => { event.preventDefault(); ask(el.prompt.value); });
el.prompt.addEventListener("input", updateComposer);
el.prompt.addEventListener("keydown", (event) => {
    // isComposing: the person is still choosing a letter on their keyboard.
    if (event.key === "Enter" && !event.shiftKey && !event.isComposing) {
        event.preventDefault();
        ask(el.prompt.value);
    }
});
el.stop.addEventListener("click", () => { connection.stop(); el.prompt.focus(); });
$("suggestions").addEventListener("click", (event) => {
    const button = event.target.closest("button");
    if (button) ask(button.textContent);
});
el.messages.addEventListener("click", (event) => {
    const button = event.target.closest("[data-copy-code]");
    if (button) copy(button.closest(".code").querySelector("code").textContent, button);
});
el.scroller.addEventListener("scroll", () => {
    el.toBottom.hidden = isAtEnd();
    if (isAtEnd()) followsAnswer = true;
}, { passive: true });
for (const type of ["wheel", "touchmove", "keydown"]) {
    el.scroller.addEventListener(type, () => { if (!isAtEnd()) followsAnswer = false; }, { passive: true });
}
el.scroller.addEventListener("wheel", (event) => { if (event.deltaY < 0) followsAnswer = false; }, { passive: true });
el.toBottom.addEventListener("click", () => { followsAnswer = true; scrollToEnd(); });
$("new-chat").addEventListener("click", newChat);
el.export.addEventListener("click", downloadChat);
el.openMenu.addEventListener("click", openMenu);
$("close-menu").addEventListener("click", closeMenu);
el.shade.addEventListener("click", closeMenu);
document.addEventListener("keydown", (event) => { if (event.key === "Escape") closeMenu(); });
$("theme").addEventListener("click", () => {
    const theme = document.documentElement.dataset.theme === "dark" ? "light" : "dark";
    document.documentElement.dataset.theme = theme;
    try { localStorage.setItem("sawaal-theme", theme); } catch { /* storage is off */ }
});

draw();
checkServer();
if (matchMedia("(min-width: 801px)").matches) el.prompt.focus();
