import { marked } from "../vendor/marked.esm.js";
import DOMPurify from "../vendor/purify.esm.js";
import hljs from "../vendor/highlight.esm.js";

marked.use({ gfm: true, breaks: true });

// Pictures are left out on purpose: a picture in an answer could secretly
// send the conversation to another website when it loads.
const SAFE = {
    ALLOWED_TAGS: ["p", "br", "hr", "strong", "em", "del", "code", "pre", "a", "ul", "ol", "li", "blockquote",
        "h1", "h2", "h3", "h4", "h5", "h6", "table", "thead", "tbody", "tr", "th", "td", "sup", "sub"],
    ALLOWED_ATTR: ["href", "class", "start", "align"],
    ALLOWED_URI_REGEXP: /^(?:https?:|mailto:)/i,
};

const NAMES = { cpp: "C++", c: "C", cs: "C#", csharp: "C#", js: "JavaScript", javascript: "JavaScript", ts: "TypeScript",
    typescript: "TypeScript", py: "Python", python: "Python", html: "HTML", xml: "XML", css: "CSS", sql: "SQL",
    json: "JSON", bash: "Shell", sh: "Shell", shell: "Shell", java: "Java", php: "PHP", go: "Go", rust: "Rust", text: "Text" };

/** True when most of the letters are Urdu, so the text needs taller lines. */
export function isMostlyUrdu(text) {
    const urdu = (text.match(/[\u0600-\u06FF\u0750-\u077F\uFB50-\uFDFF\uFE70-\uFEFF]/g) || []).length;
    const latin = (text.match(/[A-Za-z]/g) || []).length;
    return urdu > latin;
}

export function renderMarkdown(target, text) {
    target.innerHTML = DOMPurify.sanitize(marked.parse(text), SAFE);

    const isUrdu = isMostlyUrdu(text.replace(/```[\s\S]*?(```|$)/g, ""));
    target.classList.toggle("urdu", isUrdu);
    target.dir = isUrdu ? "rtl" : "ltr";
    // Each paragraph picks its own direction, so mixed answers read correctly.
    for (const block of target.querySelectorAll("p, li, h1, h2, h3, h4, h5, h6, th, td")) block.dir = "auto";

    for (const link of target.querySelectorAll("a")) {
        link.target = "_blank";
        link.rel = "noopener noreferrer";
    }
    for (const table of target.querySelectorAll("table")) {
        const wrap = document.createElement("div");
        wrap.className = "table-wrap";
        wrap.tabIndex = 0;
        table.replaceWith(wrap);
        wrap.append(table);
    }
    for (const code of target.querySelectorAll("pre > code")) decorateCode(code);
}

function decorateCode(code) {
    const language = (/language-([\w+#-]+)/.exec(code.className) || [])[1]?.toLowerCase();
    if (language && hljs.getLanguage(language)) {
        code.innerHTML = hljs.highlight(code.textContent, { language, ignoreIllegals: true }).value;
    }

    const box = document.createElement("div");
    box.className = "code";
    const head = document.createElement("div");
    head.className = "code-head";
    const name = document.createElement("span");
    name.textContent = NAMES[language] || language || "Code";
    const copy = document.createElement("button");
    copy.type = "button";
    copy.dataset.copyCode = "";
    copy.textContent = "Copy";
    head.append(name, copy);

    const pre = code.parentElement;
    pre.replaceWith(box);
    box.append(head, pre);
}
