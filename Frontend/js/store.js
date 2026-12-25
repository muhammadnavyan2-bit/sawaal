// Saves the chats in this browser. If storage is off or full, the app still works;
// the chats just do not survive a reload.
const KEY = "sawaal-chats";
const MAX_CHATS = 100;

export function loadChats() {
    try {
        const chats = JSON.parse(localStorage.getItem(KEY));
        return Array.isArray(chats) ? chats.filter((chat) => chat && chat.id && Array.isArray(chat.messages)) : [];
    } catch {
        return [];
    }
}

/** Returns false if the browser refused to save. */
export function saveChats(chats) {
    try {
        localStorage.setItem(KEY, JSON.stringify(chats.slice(0, MAX_CHATS)));
        return true;
    } catch {
        return false;
    }
}

export function createChat() {
    return { id: `${Date.now()}-${Math.random().toString(36).slice(2, 8)}`, title: "New chat", messages: [] };
}

export function titleFrom(question) {
    const line = question.trim().split("\n")[0];
    return line.length > 60 ? `${line.slice(0, 57).trimEnd()}...` : line;
}

export function toMarkdown(chat) {
    const turns = chat.messages
        .filter((message) => message.text)
        .map((message) => `## ${message.role === "user" ? "Question" : "Answer"}\n\n${message.text}`);
    return `# ${chat.title}\n\n${turns.join("\n\n")}\n`;
}
