public class Main {
    static final long ITERATIONS = 100_000;
    static final long KEY_MOD = 1_000_000;
    static final long MOD = 65521;

    static long size = 0;

    static class Node {
        long key;
        Node left;
        Node right;

        Node(long key, Node left, Node right) {
            this.key = key;
            this.left = left;
            this.right = right;
        }
    }

    static long xsNext(long x) {
        long y = x;
        y ^= y << 13;
        y ^= y >>> 7;
        y ^= y << 17;
        return y;
    }

    static Node insert(Node root, long key) {
        if (root == null) {
            size += 1;
            return new Node(key, null, null);
        }
        if (key < root.key) {
            root.left = insert(root.left, key);
        } else if (key > root.key) {
            root.right = insert(root.right, key);
        }
        return root;
    }

    // Search returns steps when found and -steps when not found (0 for an
    // empty tree); steps counts the nodes visited.
    static long search(Node root, long key) {
        if (root == null) return 0;
        if (key == root.key) return 1;
        long rest;
        if (key < root.key) {
            rest = search(root.left, key);
        } else {
            rest = search(root.right, key);
        }
        if (rest > 0) return rest + 1;
        if (rest < 0) return rest - 1;
        return -1;
    }

    static long minKey(Node root) {
        if (root.left == null) return root.key;
        return minKey(root.left);
    }

    static Node deleteNode(Node root, long key) {
        if (root == null) return null;
        if (key < root.key) {
            root.left = deleteNode(root.left, key);
            return root;
        }
        if (key > root.key) {
            root.right = deleteNode(root.right, key);
            return root;
        }
        if (root.left == null) {
            size -= 1;
            return root.right;
        }
        if (root.right == null) {
            size -= 1;
            return root.left;
        }
        long succ = minKey(root.right);
        root.key = succ;
        root.right = deleteNode(root.right, succ);
        return root;
    }

    public static void main(String[] args) {
        Node root = null;
        long r = 12345;
        for (long i = 0; i < ITERATIONS; ++i) {
            r = xsNext(r);
            long key = Long.remainderUnsigned(r, KEY_MOD);
            root = insert(root, key);
        }

        long total = 0;
        long foundCount2 = 0;
        r = 12345;
        for (long i = 0; i < ITERATIONS; ++i) {
            r = xsNext(r);
            long key = Long.remainderUnsigned(r, KEY_MOD);
            long result = search(root, key);
            long steps = result >= 0 ? result : -result;
            total = (total * 31 + steps) % MOD;
            if (result > 0) {
                total = (total * 31 + key) % MOD;
                foundCount2 += 1;
            }
        }

        r = 12345;
        for (long i = 0; i < ITERATIONS; ++i) {
            r = xsNext(r);
            long key = Long.remainderUnsigned(r, KEY_MOD);
            if (i % 2 == 0) {
                root = deleteNode(root, key);
            }
        }

        r = 12345;
        for (long i = 0; i < ITERATIONS; ++i) {
            r = xsNext(r);
            long key = Long.remainderUnsigned(r, KEY_MOD);
            long result = search(root, key);
            long steps = result >= 0 ? result : -result;
            total = (total * 31 + steps) % MOD;
            if (result > 0) {
                total = (total * 31 + key) % MOD;
            }
        }

        System.out.println(size);
        System.out.println(total);
    }
}
