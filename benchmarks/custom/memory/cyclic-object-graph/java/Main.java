public class Main {
    static final int RINGS = 250;
    static final int NODES = 2000;
    static final int STEPS = 3 * NODES + 7;
    static final int MOD = 65521;

    static class Node {
        long id;
        long val;
        Node next;

        Node(long id, long val) {
            this.id = id;
            this.val = val;
        }
    }

    static Node build(long ring) {
        long firstId = ring * NODES;
        Node head = new Node(firstId, firstId % 97);
        Node tail = head;
        for (long pos = 1; pos < NODES; ++pos) {
            long id = ring * NODES + pos;
            Node node = new Node(id, id % 97);
            tail.next = node;
            tail = node;
        }
        tail.next = head;
        return head;
    }

    static long walk(Node head, long total) {
        Node cur = head;
        for (int step = 0; step < STEPS; ++step) {
            total = (total + cur.val) % MOD;
            cur = cur.next;
        }
        return total;
    }

    public static void main(String[] args) {
        Node slot = null;
        long total = 0;
        long steps = 0;
        for (long ring = 0; ring < RINGS; ++ring) {
            slot = build(ring);
            total = walk(slot, total);
            steps += STEPS;
            slot = null;
        }
        System.out.println(total);
        System.out.println(steps);
    }
}
