const SUBS = 2000;
const BROADCASTS = 15;
const PAYLOAD_LEN = 1024;
const MOD = 1000000007;

let total = 0;
let invocations = 0;

function makeSubscriber(s) {
    return async (payload) => {
        await Promise.resolve();
        let h = 0;
        for (let i = 0; i < payload.length; i++) {
            h = (h * 31 + payload.charCodeAt(i)) % MOD;
        }
        total = (total * 31 + h + s) % MOD;
        invocations++;
    };
}

let payload = "";
for (let i = 0; i < PAYLOAD_LEN; i++) {
    payload += String.fromCharCode(32 + ((i * 37) % 95));
}

const subscribers = [];
for (let s = 0; s < SUBS; s++) {
    subscribers.push(makeSubscriber(s));
}

for (let b = 0; b < BROADCASTS; b++) {
    for (let s = 0; s < SUBS; s++) {
        await subscribers[s](payload);
    }
}

console.log(invocations);
console.log(total);
