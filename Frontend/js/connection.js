// Talks to the C++ server over a WebSocket: a line that stays open both ways,
// so the answer can arrive word by word.
const OFFLINE = "The Sawaal server is not running. Start it, then try again.";

export class Connection {
    #socket = null;
    #handlers = null;

    /** handlers: { onText(text), onDone(finish), onError(message) } */
    async ask(messages, handlers) {
        this.#handlers = handlers;
        try {
            const socket = await this.#open();
            if (this.#handlers !== handlers) return; // stopped while connecting
            socket.send(JSON.stringify({ type: "chat", messages }));
        } catch {
            this.#finish((current) => current.onError(OFFLINE));
        }
    }

    stop() {
        if (this.#socket?.readyState === WebSocket.OPEN) {
            this.#socket.send(JSON.stringify({ type: "stop" }));
        } else {
            this.#finish((current) => current.onDone("STOPPED"));
        }
    }

    #open() {
        if (this.#socket?.readyState === WebSocket.OPEN) return Promise.resolve(this.#socket);

        return new Promise((resolve, reject) => {
            const socket = new WebSocket(`ws://${location.host}/ws`);
            let wasOpen = false;
            this.#socket = socket;
            socket.onopen = () => {
                wasOpen = true;
                resolve(socket);
            };
            socket.onmessage = (event) => this.#receive(JSON.parse(event.data));
            socket.onclose = () => {
                reject(new Error("closed"));
                if (wasOpen && socket === this.#socket) {
                    this.#finish((current) => current.onError("The connection to the server was lost. Try again."));
                }
            };
        });
    }

    #receive(message) {
        if (message.type === "delta") this.#handlers?.onText(message.text);
        if (message.type === "done") this.#finish((current) => current.onDone(message.finish));
        if (message.type === "error") this.#finish((current) => current.onError(message.message));
    }

    // Makes sure each question ends exactly once.
    #finish(tell) {
        const current = this.#handlers;
        this.#handlers = null;
        if (current) tell(current);
    }
}
