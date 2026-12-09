import std;

struct Cell {
    value: i64,
}

fn read(cell: Cell) -> i64 { return cell.value; }
fn middle(cell: Cell) -> i64 { return read(cell); }
fn outer(cell: Cell) -> i64 { return middle(cell); }

fn main() {
    var total: i64 = 0;
    for i in 5000000 {
        let cell = Cell { value: i };
        total += outer(cell);
    }
    print(total);
}
