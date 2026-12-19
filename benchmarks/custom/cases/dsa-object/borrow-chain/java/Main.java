class Main {
    static final class Cell {
        final long value;
        Cell(long value) { this.value = value; }
    }

    static long read(Cell cell) { return cell.value; }
    static long middle(Cell cell) { return read(cell); }
    static long outer(Cell cell) { return middle(cell); }

    public static void main(String[] args) {
        long total = 0;
        for (long i = 0; i < 5_000_000; i++) {
            var cell = new Cell(i);
            total += outer(cell);
        }
        System.out.println(total);
    }
}
