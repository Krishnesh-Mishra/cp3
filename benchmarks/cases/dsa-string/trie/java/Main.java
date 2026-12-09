public class Main {
    static final int WORDS = 50000;
    static final int LEN = 8;
    static final int MOD = 65521;

    static class Node {
        long ch;
        Node child;
        Node sibling;
        boolean terminal;

        Node(long ch, Node child, Node sibling, boolean terminal) {
            this.ch = ch;
            this.child = child;
            this.sibling = sibling;
            this.terminal = terminal;
        }
    }

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static Node findChild(Node start, long code) {
        Node cur = start;
        while (cur != null) {
            if (cur.ch == code) return cur;
            cur = cur.sibling;
        }
        return null;
    }

    static void appendChild(Node parent, Node node) {
        if (parent.child == null) {
            parent.child = node;
            return;
        }
        Node cur = parent.child;
        while (cur.sibling != null) {
            cur = cur.sibling;
        }
        cur.sibling = node;
    }

    public static void main(String[] args) {
        Node root = new Node(-1, null, null, false);
        long nodeCount = 0;

        long r = 12345;
        for (int w = 0; w < WORDS; ++w) {
            Node cur = root;
            Node finalNode = root;
            for (int p = 0; p < LEN; ++p) {
                r = xsNext(r);
                long code = Long.remainderUnsigned(r, 26);
                Node found = findChild(cur.child, code);
                if (found != null) {
                    cur = found;
                } else {
                    Node node = new Node(code, null, null, false);
                    ++nodeCount;
                    appendChild(cur, node);
                    cur = node;
                }
                finalNode = cur;
            }
            finalNode.terminal = true;
        }

        long total = 0;

        r = 12345;
        for (int w = 0; w < WORDS; ++w) {
            Node cur = root;
            boolean alive = true;
            long lastCode = 0;
            for (int p = 0; p < LEN; ++p) {
                r = xsNext(r);
                long code = Long.remainderUnsigned(r, 26);
                lastCode = code;
                if (alive) {
                    Node found = findChild(cur.child, code);
                    if (found != null) {
                        cur = found;
                    } else {
                        alive = false;
                    }
                }
            }
            boolean foundWord = alive && cur.terminal;
            total = (total * 31 + (foundWord ? 1 : 0)) % MOD;
            total = (total * 31 + lastCode) % MOD;
        }

        r = 12345;
        for (int w = 0; w < WORDS; ++w) {
            Node cur = root;
            boolean alive = true;
            long lastCode = 0;
            for (int p = 0; p < LEN; ++p) {
                r = xsNext(r);
                long code = Long.remainderUnsigned(r, 26);
                if (p == LEN - 1) code = (code + 1) % 26;
                lastCode = code;
                if (alive) {
                    Node found = findChild(cur.child, code);
                    if (found != null) {
                        cur = found;
                    } else {
                        alive = false;
                    }
                }
            }
            boolean foundWord = alive && cur.terminal;
            total = (total * 31 + (foundWord ? 1 : 0)) % MOD;
            total = (total * 31 + lastCode) % MOD;
        }

        System.out.println(nodeCount);
        System.out.println(total);
    }
}
