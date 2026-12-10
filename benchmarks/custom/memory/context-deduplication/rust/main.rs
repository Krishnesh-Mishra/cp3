// context-deduplication (rust entry) -- 4,000 conversations all assigning
// the one 64 KiB PROMPT string; every 100th is mutated to
// PROMPT+"|suffix-"+id; rolling hash over every 50th conversation's full
// prompt. Output: mutated count, then hash. See ../README.md.
//
// Build:  rustc -O main.rs -o context-deduplication.exe
// Run:    context-deduplication.exe
//
// String owns its heap buffer, so storing it in each Conversation is
// `prompt.clone()` below: that per-object copy is Rust's assignment
// semantics for an owned string, which is exactly the copying side of
// this row. The sharing entries (Go, Java, JS, Python) keep one prompt
// buffer total; an Rc<String> would share, and is deliberately not used.

#[allow(dead_code)]
struct Conversation {
    id: i64,
    prompt: String,
}

fn main() {
    const PROMPT_LEN: i64 = 65536;
    const CONVS: i64 = 4000;
    const MOD: i64 = 1000003;

    let mut prompt = String::with_capacity(PROMPT_LEN as usize);
    for i in 0..PROMPT_LEN {
        prompt.push((32 + ((i * 31) % 95)) as u8 as char);
    }

    let mut convs: Vec<Conversation> = Vec::with_capacity(CONVS as usize);
    for i in 0..CONVS {
        convs.push(Conversation {
            id: i,
            prompt: prompt.clone(),
        });
    }

    let mut mutated: i64 = 0;
    for i in (0..CONVS).step_by(100) {
        convs[i as usize].prompt = format!("{}|suffix-{}", prompt, i);
        mutated += 1;
    }

    // ASCII pattern (32..126), so byte value == character code.
    let mut h: i64 = 0;
    for idx in (0..CONVS).step_by(50) {
        for &b in convs[idx as usize].prompt.as_bytes() {
            h = (h * 31 + b as i64) % MOD;
        }
    }

    println!("{mutated}\n{h}");
}
