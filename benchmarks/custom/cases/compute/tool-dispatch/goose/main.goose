// tool-dispatch (goose entry) -- 1,000 named tools, 600,000 LCG-driven
// calls, hand-built serialization fold.
//
// Forced deviation (vendored goose): goose has no closures and no
// fn values / string-keyed callable maps (see callback-emitter), so a
// tool cannot be stored as a callable in a map. Tools are a struct
// array Tool{kind,p,q}; the LCG tool index is the name->index lookup
// ("tool_N" -> N -> tools[N]), the single invoke(tool,x) function
// selects the formula on tool.kind, and the serialized bytes
// {"t":"tool_N","r":R} are folded code-by-code (prefix codes, decimal
// digits of N and R, suffix codes) without materializing a dynamic
// string. Tool generation, kind formulas, LCG stream, validation
// counts, fold arithmetic and output are otherwise identical.
import std;

const MOD: i64 = 1000003;

struct Tool {
    kind: i64,
    p: i64,
    q: i64,
}

fn invoke(tool: Tool, x: i64) -> i64 {
    var r: i64 = 0;
    if tool.kind == 0 {
        r = x + tool.p;
    } else if tool.kind == 1 {
        r = x * tool.p + tool.q;
    } else if tool.kind == 2 {
        r = x + tool.q * 31;
    } else if tool.kind == 3 {
        r = x * x + tool.p;
    } else if tool.kind == 4 {
        r = x * 3 + tool.q;
    } else if tool.kind == 5 {
        r = x - tool.p + MOD;
    } else if tool.kind == 6 {
        r = x + tool.q * tool.q;
    } else {
        r = (x + tool.p) * (tool.q + 1);
    }
    return r % MOD;
}

fn fold_code(h: i64, c: i64) -> i64 {
    return (h * 31 + c) % MOD;
}

fn fold_number(h0: i64, n0: i64) -> i64 {
    var h: i64 = h0;
    var n: i64 = n0;
    if n == 0 {
        return fold_code(h, 48);
    }
    var div: i64 = 1;
    while div * 10 <= n {
        div = div * 10;
    }
    while div > 0 {
        let d: i64 = n / div;
        h = fold_code(h, 48 + d);
        n = n - d * div;
        div = div / 10;
    }
    return h;
}

fn main() {
    var tools: Tool[>..] = [];
    for i in 1000 {
        tools.push(Tool { kind: i % 8, p: i % 97, q: i % 53 });
    }

    var state: u64 = 123456789;
    var success: i64 = 0;
    var fail: i64 = 0;
    var h: i64 = 0;
    for call in 600000 {
        state = (state * 1664525 + 1013904223) & 4294967295;
        let idx: i64 = (state % 1000) as i64;
        state = (state * 1664525 + 1013904223) & 4294967295;
        let arg: i64 = (state % 100000) as i64;
        state = (state * 1664525 + 1013904223) & 4294967295;
        let valid: i64 = (state % 100) as i64;
        if valid < 5 {
            state = (state * 1664525 + 1013904223) & 4294967295;
            let bad: i64 = 1000 + ((state % 500) as i64);
            fail = fail + 1;
            continue;
        }
        let tool: Tool = tools[idx];
        let r: i64 = invoke(tool, arg);
        // Fold {"t":"tool_<idx>","r":<r>} byte by byte.
        h = fold_code(h, 123);
        h = fold_code(h, 34);
        h = fold_code(h, 116);
        h = fold_code(h, 34);
        h = fold_code(h, 58);
        h = fold_code(h, 34);
        h = fold_code(h, 116);
        h = fold_code(h, 111);
        h = fold_code(h, 111);
        h = fold_code(h, 108);
        h = fold_code(h, 95);
        h = fold_number(h, idx);
        h = fold_code(h, 34);
        h = fold_code(h, 44);
        h = fold_code(h, 34);
        h = fold_code(h, 114);
        h = fold_code(h, 34);
        h = fold_code(h, 58);
        h = fold_number(h, r);
        h = fold_code(h, 125);
        success = success + 1;
    }

    print(success);
    print(fail);
    print(h);
}
