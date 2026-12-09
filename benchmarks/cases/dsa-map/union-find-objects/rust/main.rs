use std::cell::RefCell;
use std::rc::Rc;

const N: usize = 200_000;
const OPS: usize = 300_000;
const MOD: i64 = 65521;

struct Elem {
    id: i64,
    parent: Option<Rc<RefCell<Elem>>>,
    rank: i64,
}

fn xs_next(x: u64) -> u64 {
    let mut y = x;
    y ^= y << 13;
    y ^= y >> 7;
    y ^= y << 17;
    y
}

fn new_elem(id: i64) -> Rc<RefCell<Elem>> {
    let node = Rc::new(RefCell::new(Elem {
        id,
        parent: None,
        rank: 0,
    }));
    node.borrow_mut().parent = Some(Rc::clone(&node));
    node
}

fn find(x0: &Rc<RefCell<Elem>>) -> Rc<RefCell<Elem>> {
    let mut x = Rc::clone(x0);
    loop {
        let parent = x.borrow().parent.clone().unwrap();
        if Rc::ptr_eq(&parent, &x) {
            break;
        }
        let grandparent = parent.borrow().parent.clone().unwrap();
        x.borrow_mut().parent = Some(Rc::clone(&grandparent));
        x = grandparent;
    }
    x
}

fn unite(a: &Rc<RefCell<Elem>>, b: &Rc<RefCell<Elem>>) {
    let ra = find(a);
    let rb = find(b);
    if Rc::ptr_eq(&ra, &rb) {
        return;
    }
    let (ra, rb) = if ra.borrow().rank < rb.borrow().rank {
        (rb, ra)
    } else {
        (ra, rb)
    };
    rb.borrow_mut().parent = Some(Rc::clone(&ra));
    let equal = ra.borrow().rank == rb.borrow().rank;
    if equal {
        ra.borrow_mut().rank += 1;
    }
}

fn main() {
    let mut elems: Vec<Rc<RefCell<Elem>>> = Vec::with_capacity(N);
    for i in 0..N {
        elems.push(new_elem(i as i64));
    }

    let mut r: u64 = 12345;
    for _op in 0..OPS {
        r = xs_next(r);
        let a = (r % N as u64) as usize;
        r = xs_next(r);
        let b = (r % N as u64) as usize;
        unite(&elems[a], &elems[b]);
    }

    let mut seen = vec![false; N];
    let mut components: i64 = 0;
    let mut total: i64 = 0;
    for i in 0..N {
        let root = find(&elems[i]);
        let rid = root.borrow().id;
        total = (total * 31 + (rid + 1)) % MOD;
        if !seen[rid as usize] {
            seen[rid as usize] = true;
            components += 1;
        }
    }
    println!("{components}\n{total}");
}
