public class Main {
    static final long N = 100_000;
    static final long MOD = 65521;

    static long g_size = 0;
    static long g_steps = 0;

    static class Node {
        long key;
        long height;
        Node left;
        Node right;

        Node(long key, long height, Node left, Node right) {
            this.key = key;
            this.height = height;
            this.left = left;
            this.right = right;
        }
    }

    static long height(Node node) {
        if (node == null) return 0;
        return node.height;
    }

    static long balance(Node node) {
        if (node == null) return 0;
        return height(node.left) - height(node.right);
    }

    static void updateHeight(Node node) {
        long lh = height(node.left);
        long rh = height(node.right);
        node.height = 1 + (lh > rh ? lh : rh);
    }

    static Node rotateRight(Node y) {
        Node x = y.left;
        Node t = x.right;
        x.right = y;
        y.left = t;
        updateHeight(y);
        updateHeight(x);
        return x;
    }

    static Node rotateLeft(Node x) {
        Node y = x.right;
        Node t = y.left;
        y.left = x;
        x.right = t;
        updateHeight(x);
        updateHeight(y);
        return y;
    }

    static Node insertKey(Node root, long key) {
        if (root == null) {
            g_size += 1;
            return new Node(key, 1, null, null);
        }
        if (key < root.key) {
            root.left = insertKey(root.left, key);
        } else if (key > root.key) {
            root.right = insertKey(root.right, key);
        } else {
            return root;
        }
        updateHeight(root);
        long bal = balance(root);
        if (bal > 1 && root.left != null) {
            if (key < root.left.key) return rotateRight(root);
            if (key > root.left.key) {
                root.left = rotateLeft(root.left);
                return rotateRight(root);
            }
        }
        if (bal < -1 && root.right != null) {
            if (key > root.right.key) return rotateLeft(root);
            if (key < root.right.key) {
                root.right = rotateRight(root.right);
                return rotateLeft(root);
            }
        }
        return root;
    }

    static long minKey(Node node) {
        Node cur = node;
        while (cur.left != null) {
            cur = cur.left;
        }
        return cur.key;
    }

    static Node deleteKey(Node root, long key) {
        if (root == null) return null;
        if (key < root.key) {
            root.left = deleteKey(root.left, key);
        } else if (key > root.key) {
            root.right = deleteKey(root.right, key);
        } else {
            if (root.left == null) {
                g_size -= 1;
                return root.right;
            }
            if (root.right == null) {
                g_size -= 1;
                return root.left;
            }
            root.key = minKey(root.right);
            root.right = deleteKey(root.right, root.key);
        }
        updateHeight(root);
        long bal = balance(root);
        if (bal > 1) {
            if (balance(root.left) < 0) {
                root.left = rotateLeft(root.left);
            }
            return rotateRight(root);
        }
        if (bal < -1) {
            if (balance(root.right) > 0) {
                root.right = rotateRight(root.right);
            }
            return rotateLeft(root);
        }
        return root;
    }

    static boolean searchKey(Node root, long key) {
        if (root == null) return false;
        g_steps += 1;
        if (key == root.key) return true;
        if (key < root.key) return searchKey(root.left, key);
        return searchKey(root.right, key);
    }

    public static void main(String[] args) {
        Node root = null;
        long total = 0;
        for (long k = 0; k < N; ++k) {
            root = insertKey(root, k);
        }
        total = (total * 31 + height(root)) % MOD;
        for (long k = 0; k < N; ++k) {
            g_steps = 0;
            boolean found = searchKey(root, k);
            total = (total * 31 + g_steps) % MOD;
            if (found) total = (total * 31 + k) % MOD;
        }
        for (long k = 0; k < N; k += 2) {
            root = deleteKey(root, k);
        }
        total = (total * 31 + height(root)) % MOD;
        for (long k = 0; k < N; ++k) {
            g_steps = 0;
            boolean found = searchKey(root, k);
            total = (total * 31 + g_steps) % MOD;
            if (found) total = (total * 31 + k) % MOD;
        }
        System.out.println(g_size);
        System.out.println(total);
    }
}
