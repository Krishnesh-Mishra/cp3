const LISTENERS = 20000;
const ROUNDS = 1000;
const MOD = 65521;

let total = 0;

function makeListener(k) {
    return (payload) => {
        total = (total * 31 + (payload + k)) % MOD;
    };
}

class Emitter {
    constructor() {
        this.lists = [[], [], [], []];
    }

    on(code, fn) {
        this.lists[code].push(fn);
    }

    emit(code, payload) {
        for (const fn of this.lists[code]) {
            fn(payload);
        }
    }
}

const emitter = new Emitter();
for (let k = 0; k < LISTENERS; ++k) {
    const code = k % 4;
    emitter.on(code, makeListener(k));
}

for (let r = 0; r < ROUNDS; ++r) {
    for (let code = 0; code < 4; ++code) {
        emitter.emit(code, r);
    }
}

console.log(LISTENERS);
console.log(total);
