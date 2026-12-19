// prompt-context-builder (js entry) -- simulated chat prompt context:
// an 8192-character system string, a sliding window of at most 400 messages
// (oldest evicted with shift()), and every 25 steps a hand-written
// serialization of the whole context built from a parts array plus join.
// The escape rule is backslash -> "\\" first, then quote -> "\"; no JSON
// library is used for serialization. Same workload and output as every
// other entry (see the case README).
//
// Run:    node main.mjs

const SYSTEM_LEN = 8192;
const WINDOW = 400;
const STEPS = 30000;
const MOD = 1000000007;

function escapeText(s) {
    return s.replaceAll("\\", "\\\\").replaceAll('"', '\\"');
}

function buildSystem() {
    const parts = [];
    for (let i = 0; i < SYSTEM_LEN; ++i) {
        parts.push(String.fromCharCode(32 + ((i * 31) % 95)));
    }
    return parts.join("");
}

const system = buildSystem();
const window = [];
let total = 0;
for (let s = 0; s < STEPS; ++s) {
    const start = (s * 7919) % (SYSTEM_LEN - 512);
    const toolLen = 128 + (s % 128);
    const toolParts = [];
    for (let j = 0; j < toolLen; ++j) {
        toolParts.push(String.fromCharCode(32 + (((s * 131 + j * 17) % 95))));
    }
    const message = system.slice(start, start + 512) + "|" + toolParts.join("");
    window.push(message);
    if (window.length > WINDOW) {
        window.shift();
    }
    if (s % 25 === 24) {
        const parts = ['{"system":"', escapeText(system), '","messages":['];
        for (let idx = 0; idx < window.length; ++idx) {
            if (idx > 0) {
                parts.push(",");
            }
            parts.push('"');
            parts.push(escapeText(window[idx]));
            parts.push('"');
        }
        parts.push("]}");
        const text = parts.join("");
        total = (total + text.length * 31 + text.charCodeAt(0) + text.charCodeAt(text.length - 1)) % MOD;
    }
}
console.log(total);
