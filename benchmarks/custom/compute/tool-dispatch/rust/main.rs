// tool-dispatch (rust entry) -- 1,000 named tools in a string-keyed map,
// 600,000 LCG-driven calls, hand-built serialization and byte fold.
//
// Build:  rustc -C opt-level=3 main.rs -o tool-dispatch.exe
// Run:    tool-dispatch.exe
//
// Same workload and output in every language entry (README has the
// table/formulas/LCG/expected values). Map: HashMap<String,
// Box<dyn Fn(i64) -> i64>> (std only); factory make_tool(i) returns a
// closure capturing kind/p/q by move.

use std::collections::HashMap;

const MOD: i64 = 1000003;

fn make_tool(i: i64) -> Box<dyn Fn(i64) -> i64> {
    let kind = i % 8;
    let p = i % 97;
    let q = i % 53;
    Box::new(move |x: i64| -> i64 {
        let r = if kind == 0 {
            x + p
        } else if kind == 1 {
            x * p + q
        } else if kind == 2 {
            x + q * 31
        } else if kind == 3 {
            x * x + p
        } else if kind == 4 {
            x * 3 + q
        } else if kind == 5 {
            x - p + MOD
        } else if kind == 6 {
            x + q * q
        } else {
            (x + p) * (q + 1)
        };
        r % MOD
    })
}

fn main() {
    let mut tools: HashMap<String, Box<dyn Fn(i64) -> i64>> = HashMap::with_capacity(1000);
    for i in 0..1000i64 {
        tools.insert(format!("tool_{i}"), make_tool(i));
    }

    let mut state: u32 = 123456789;
    let mut next = move || {
        state = state.wrapping_mul(1664525).wrapping_add(1013904223);
        state
    };

    let mut success: i64 = 0;
    let mut fail: i64 = 0;
    let mut h: i64 = 0;
    for _call in 0..600000i64 {
        let idx = (next() % 1000) as i64;
        let arg = (next() % 100000) as i64;
        let valid = (next() % 100) as i64;
        let name: String;
        if valid < 5 {
            let bad = 1000 + (next() % 500) as i64;
            name = format!("tool_{bad}");
            let _ = tools.get(&name);
            fail += 1;
            continue;
        }
        name = format!("tool_{idx}");
        let tool = tools.get(&name).unwrap();
        let r = tool(arg);
        let s = format!("{{\"t\":\"{name}\",\"r\":{r}}}");
        for ch in s.bytes() {
            h = (h * 31 + ch as i64) % MOD;
        }
        success += 1;
    }

    println!("{success}\n{fail}\n{h}");
}
