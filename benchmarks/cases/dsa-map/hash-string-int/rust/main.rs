// hash-string-int (rust entry) -- one hand-written open-addressing table
// (parallel arrays held in a Table struct, linear probing) exercised with
// integer keys, then reset and exercised with string keys. No standard-library hash table.
//
// Build:  rustc --target x86_64-pc-windows-gnu -C opt-level=3 -o hash-string-int.exe main.rs
// Run:    hash-string-int.exe
//
// Expected output: 181169 then 34992.

const CAP: usize = 524_288;
const CAPMASK: u64 = 524_287;
const INT_OPS: i64 = 200_000;
const STR_OPS: i64 = 100_000;
const MOD: i64 = 65521;

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn hash_int(key: u64) -> u64 {
    let mut z = key.wrapping_add(0x9E37_79B9_7F4A_7C15);
    z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9);
    z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB);
    z ^ (z >> 31)
}

fn hash_string(s: &str) -> u64 {
    let mut h: u64 = 14_695_981_039_346_656_037;
    for b in s.as_bytes() {
        let c = (b - b'a') as u64;
        h = (h ^ c).wrapping_mul(1_099_511_628_211);
    }
    h
}

struct Table {
    used: Vec<u8>,
    key_int: Vec<i64>,
    key_hash: Vec<u64>,
    val: Vec<i64>,
    str_arr: Vec<String>,
}

impl Table {
    fn new() -> Table {
        Table {
            used: vec![0; CAP],
            key_int: vec![0; CAP],
            key_hash: vec![0; CAP],
            val: vec![0; CAP],
            str_arr: vec![String::new(); CAP],
        }
    }

    fn reset(&mut self) {
        for u in self.used.iter_mut() {
            *u = 0;
        }
    }

    fn put_int(&mut self, key: i64, value: i64) -> i64 {
        let h = hash_int(key as u64);
        let mut idx = (h & CAPMASK) as usize;
        while self.used[idx] != 0 {
            if self.key_hash[idx] == h && self.key_int[idx] == key {
                self.val[idx] = value;
                return 0;
            }
            idx = (idx + 1) & (CAP - 1);
        }
        self.used[idx] = 1;
        self.key_int[idx] = key;
        self.key_hash[idx] = h;
        self.val[idx] = value;
        1
    }

    fn get_int(&self, key: i64) -> i64 {
        let h = hash_int(key as u64);
        let mut idx = (h & CAPMASK) as usize;
        while self.used[idx] != 0 {
            if self.key_hash[idx] == h && self.key_int[idx] == key {
                return self.val[idx];
            }
            idx = (idx + 1) & (CAP - 1);
        }
        -1
    }

    fn put_string(&mut self, s: &str, value: i64) -> i64 {
        let h = hash_string(s);
        let mut idx = (h & CAPMASK) as usize;
        while self.used[idx] != 0 {
            if self.key_hash[idx] == h && self.str_arr[idx] == s {
                self.val[idx] = value;
                return 0;
            }
            idx = (idx + 1) & (CAP - 1);
        }
        self.used[idx] = 1;
        self.key_hash[idx] = h;
        self.str_arr[idx] = s.to_string();
        self.val[idx] = value;
        1
    }

    fn get_string(&self, s: &str) -> i64 {
        let h = hash_string(s);
        let mut idx = (h & CAPMASK) as usize;
        while self.used[idx] != 0 {
            if self.key_hash[idx] == h && self.str_arr[idx] == s {
                return self.val[idx];
            }
            idx = (idx + 1) & (CAP - 1);
        }
        -1
    }
}

fn main() {
    let mut table = Table::new();
    let mut r: u64 = 12345;
    let mut distinct_int: i64 = 0;
    let mut total: i64 = 0;
    for _ in 0..INT_OPS {
        r = xs_next(r);
        let key = (r % 1_000_000) as i64;
        distinct_int += table.put_int(key, key * 3 + 1);
    }
    r = 12345;
    for _ in 0..INT_OPS {
        r = xs_next(r);
        let key = (r % 1_000_000) as i64;
        let found = table.get_int(key);
        let fv = if found < 0 { 0 } else { found };
        total = (total * 31 + (fv % MOD)) % MOD;
    }
    total = (total * 31 + distinct_int) % MOD;

    table.reset();
    let mut distinct_string: i64 = 0;
    r = 12345;
    for _ in 0..STR_OPS {
        let mut s = String::with_capacity(8);
        let mut first: i64 = 0;
        let mut last: i64 = 0;
        for j in 0..8 {
            r = xs_next(r);
            let c = (r % 26) as i64;
            if j == 0 {
                first = c;
            }
            if j == 7 {
                last = c;
            }
            s.push((b'a' + c as u8) as char);
        }
        distinct_string += table.put_string(&s, first * 100 + last);
    }
    r = 12345;
    for _ in 0..STR_OPS {
        let mut s = String::with_capacity(8);
        for _j in 0..8 {
            r = xs_next(r);
            let c = (r % 26) as i64;
            s.push((b'a' + c as u8) as char);
        }
        let found = table.get_string(&s);
        let fv = if found < 0 { 0 } else { found };
        total = (total * 31 + (fv % MOD)) % MOD;
    }
    total = (total * 31 + distinct_string) % MOD;

    println!("{distinct_int}\n{total}");
}
