struct Cell { value: i64 }

fn read(cell: &Cell) -> i64 { cell.value }
fn middle(cell: &Cell) -> i64 { read(cell) }
fn outer(cell: &Cell) -> i64 { middle(cell) }

fn main() {
    let mut total = 0;
    for i in 0..5_000_000 {
        let cell = Cell { value: i };
        total += outer(&cell);
    }
    println!("{total}");
}
