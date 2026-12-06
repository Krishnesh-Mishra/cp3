use std::collections::HashSet;
use std::rc::Rc;

fn main() {
    const LIMIT: usize = 10_000;
    const REMOVED: usize = 6_000;
    let prefix = "set-key-".repeat(10);
    let key_for = |index| format!("{prefix}{index:06}");
    let mut items = HashSet::<Rc<str>>::new();
    let mut order = Vec::new();
    for i in 0..LIMIT {
        let key: Rc<str> = Rc::from(key_for(i));
        items.insert(Rc::clone(&key));
        order.push(Some(key));
    }
    for (i, slot) in order.iter_mut().take(REMOVED).enumerate() {
        items.remove(key_for(i).as_str());
        *slot = None;
    }
    for i in 0..REMOVED {
        let key: Rc<str> = Rc::from(key_for(i));
        items.insert(Rc::clone(&key));
        order.push(Some(key));
    }
    let values: Vec<_> = order.iter().flatten().map(|key| items.get(key).unwrap()).collect();
    let mut checksum = 0_i64;
    for key in &values {
        checksum = (checksum * 31 + key[80..].parse::<i64>().unwrap()) % 1_000_000_007;
    }
    println!("{}\n{checksum}", values.len());
}
