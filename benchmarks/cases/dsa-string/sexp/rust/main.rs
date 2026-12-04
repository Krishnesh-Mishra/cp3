fn xs_next(mut state: u64) -> u64 {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    state
}

fn generate(depth: u32, seed: u64, text: &mut String) -> u64 {
    let mut state = xs_next(seed);
    if depth == 0 || state % 4 == 0 {
        if (state >> 8) & 1 == 0 {
            let length = 3 + state % 12;
            for _ in 0..length {
                state = xs_next(state);
                text.push((b'a' + (state % 26) as u8) as char);
            }
        } else {
            text.push_str(&((state >> 16) % 100_000).to_string());
        }
        text.push(' ');
        return state;
    }

    text.push('(');
    let children = 2 + (state >> 24) % 4;
    for _ in 0..children {
        state = generate(depth - 1, state, text);
    }
    text.push_str(") ");
    state
}

fn main() {
    let mut text = String::new();
    let mut seed = 12345;
    for _ in 0..100 {
        seed = generate(4, seed, &mut text);
    }
    let mut hash = 1469598103934665603_u64;
    for &byte in text.as_bytes() {
        hash = (hash ^ u64::from(byte)).wrapping_mul(1099511628211);
    }
    println!("{}", text.len());
    println!("{}", hash);
}
