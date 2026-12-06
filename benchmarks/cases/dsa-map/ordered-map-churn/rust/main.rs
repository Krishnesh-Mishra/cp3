use std::collections::HashMap;
use std::rc::Rc;

fn main() {
    const LIMIT: i64 = 150_000;
    const REMOVED: i64 = 100_000;
    let prefix = "map-key-".repeat(10);
    let key_for = |index| format!("{prefix}{index:06}");
    let mut map = HashMap::<Rc<str>, i64>::new();
    let mut order = Vec::new();
    for i in 0..LIMIT {
        let key: Rc<str> = Rc::from(key_for(i));
        map.insert(Rc::clone(&key), i);
        order.push(Some(key));
    }
    for i in 0..REMOVED {
        map.remove(key_for(i).as_str());
        order[i as usize] = None;
    }
    for i in 0..REMOVED {
        let key: Rc<str> = Rc::from(key_for(i));
        map.insert(Rc::clone(&key), i);
        order.push(Some(key));
    }
    let values: Vec<i64> = order.iter().flatten().map(|key| map[key]).collect();
    let mut checksum = 0_i64;
    for value in &values {
        checksum = (checksum * 31 + value) % 1_000_000_007;
    }
    println!("{}\n{checksum}", values.len());
}
