// context-deduplication (js entry) -- 4,000 conversations all assigning the
// one 64 KiB PROMPT string; every 100th is mutated to PROMPT+"|suffix-"+id;
// rolling hash over every 50th conversation's full prompt. Output: mutated
// count, then hash. See ../README.md.
//
// Run:    node main.mjs
//
// A JS string assignment shares the (immutable) string value; only the
// mutation concatenation creates a new string, assigned to that one
// conversation. V8 may represent the prompt as a rope/cons string or
// flatten it internally -- a representation detail, observably shared.

const PROMPT_LEN = 65536;
const CONVS = 4000;
const MOD = 1000003;

class Conversation {
    constructor(id, prompt) {
        this.id = id;
        this.prompt = prompt;
    }
}

let prompt = "";
for (let i = 0; i < PROMPT_LEN; ++i) {
    prompt += String.fromCharCode(32 + ((i * 31) % 95));
}

const convs = [];
for (let i = 0; i < CONVS; ++i) {
    convs.push(new Conversation(i, prompt));
}

let mutated = 0;
for (let i = 0; i < CONVS; i += 100) {
    const conv = convs[i];
    conv.prompt = prompt + "|suffix-" + conv.id;
    mutated += 1;
}

let h = 0;
for (let idx = 0; idx < CONVS; idx += 50) {
    const s = convs[idx].prompt;
    for (let j = 0; j < s.length; ++j) {
        h = (h * 31 + s.charCodeAt(j)) % MOD;
    }
}

console.log(mutated);
console.log(h);
