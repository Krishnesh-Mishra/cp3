// prompt-context-builder (rust entry) -- simulated chat prompt context:
// an 8192-character system string, a sliding window of at most 400 messages
// (oldest evicted with Vec::remove(0)), and every 25 steps a hand-written
// serialization of the whole context built from a parts vector plus join.
// The escape rule is backslash -> "\\" first, then quote -> "\"; no JSON
// library is used for serialization. Same workload and output as every
// other entry (see the case README).
//
// Build:  rustc -C opt-level=3 -o prompt-context-builder.exe main.rs
// Run:    prompt-context-builder.exe

const SYSTEM_LEN: i64 = 8192;
const WINDOW: i64 = 400;
const STEPS: i64 = 30000;
const MOD: i64 = 1000000007;

fn escape_text(s: &str) -> String {
    s.replace('\\', "\\\\").replace('"', "\\\"")
}

fn build_system() -> String {
    let mut system = String::with_capacity(SYSTEM_LEN as usize);
    let mut i: i64 = 0;
    while i < SYSTEM_LEN {
        system.push((32 + ((i * 31) % 95)) as u8 as char);
        i += 1;
    }
    system
}

fn main() {
    let system = build_system();
    let mut window: Vec<String> = Vec::new();
    let mut total: i64 = 0;
    let mut s: i64 = 0;
    while s < STEPS {
        let start = ((s * 7919) % (SYSTEM_LEN - 512)) as usize;
        let tool_len = 128 + (s % 128);
        let mut tool = String::with_capacity(tool_len as usize);
        let mut j: i64 = 0;
        while j < tool_len {
            tool.push((32 + (((s * 131 + j * 17) % 95))) as u8 as char);
            j += 1;
        }
        let message = format!("{}|{}", &system[start..start + 512], tool);
        window.push(message);
        if window.len() as i64 > WINDOW {
            window.remove(0);
        }
        if s % 25 == 24 {
            let mut parts: Vec<String> = Vec::with_capacity(window.len() * 3 + 4);
            parts.push("{\"system\":\"".to_string());
            parts.push(escape_text(&system));
            parts.push("\",\"messages\":[".to_string());
            let mut idx: usize = 0;
            while idx < window.len() {
                if idx > 0 {
                    parts.push(",".to_string());
                }
                parts.push("\"".to_string());
                parts.push(escape_text(&window[idx]));
                parts.push("\"".to_string());
                idx += 1;
            }
            parts.push("]}".to_string());
            let text = parts.join("");
            total = (total + text.len() as i64 * 31 +
                     text.as_bytes()[0] as i64 +
                     text.as_bytes()[text.len() - 1] as i64) % MOD;
        }
        s += 1;
    }
    println!("{total}");
}
