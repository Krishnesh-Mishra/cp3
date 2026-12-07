public class Main {
    static final int NODES = 500_000;
    static final int PASSES = 4;
    static final int MOD = 65521;

    static class Node {
        int value;
        Node next;

        Node(int value) {
            this.value = value;
        }
    }

    static Node build() {
        Node head = null;
        Node tail = null;
        for (int i = 0; i < NODES; ++i) {
            Node node = new Node(((i * 31 + 7) % 10007) + 1);
            if (tail == null) {
                head = node;
            } else {
                tail.next = node;
            }
            tail = node;
        }
        return head;
    }

    static int fold(Node head) {
        int hash = 0;
        Node cur = head;
        while (cur != null) {
            hash = (hash * 31 + cur.value) % MOD;
            cur = cur.next;
        }
        return hash;
    }

    static Node reverse(Node head) {
        Node prev = null;
        Node cur = head;
        while (cur != null) {
            Node next = cur.next;
            cur.next = prev;
            prev = cur;
            cur = next;
        }
        return prev;
    }

    public static void main(String[] args) {
        Node head = build();
        int total = 0;
        for (int pass = 0; pass < PASSES; ++pass) {
            total = (total * 31 + fold(head)) % MOD;
            head = reverse(head);
            total = (total * 31 + fold(head)) % MOD;
        }
        System.out.println(NODES);
        System.out.println(total);
    }
}
