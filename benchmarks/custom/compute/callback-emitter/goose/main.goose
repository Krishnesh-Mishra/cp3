import std;

// callback-emitter (goose entry) -- forced deviation: Goose has no
// closures, so a listener is not a callback value. Each registration
// stores a Listener struct {code, k} (k is the captured sequence number)
// in the per-event array for its code, and the single emit() select
// function below dispatches payloads to the structs in that array, in
// registration order, with the same fold body as every other entry.

const LISTENERS: i64 = 20000;
const ROUNDS: i64 = 1000;
const MOD: i64 = 65521;

struct Listener {
    code: i64,
    k: i64,
}

var list0: Listener[>..] = [];
var list1: Listener[>..] = [];
var list2: Listener[>..] = [];
var list3: Listener[>..] = [];
var total: i64 = 0;

fn on(code: i64, k: i64) {
    if code == 0 {
        list0.push(Listener { code: code, k: k });
    } else if code == 1 {
        list1.push(Listener { code: code, k: k });
    } else if code == 2 {
        list2.push(Listener { code: code, k: k });
    } else {
        list3.push(Listener { code: code, k: k });
    }
}

fn emit(code: i64, payload: i64) {
    if code == 0 {
        for listener in list0 {
            total = (total * 31 + (payload + listener.k)) % MOD;
        }
    } else if code == 1 {
        for listener in list1 {
            total = (total * 31 + (payload + listener.k)) % MOD;
        }
    } else if code == 2 {
        for listener in list2 {
            total = (total * 31 + (payload + listener.k)) % MOD;
        }
    } else {
        for listener in list3 {
            total = (total * 31 + (payload + listener.k)) % MOD;
        }
    }
}

fn main() {
    for k in LISTENERS {
        let code: i64 = k % 4;
        on(code, k);
    }
    for r in ROUNDS {
        for code in 4 {
            emit(code, r);
        }
    }
    print(LISTENERS);
    print(total);
}
