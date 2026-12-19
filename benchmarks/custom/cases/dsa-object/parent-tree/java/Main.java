public class Main {
    static final int DEPTH = 14;
    static final int PASSES = 4;
    static final int MOD = 65521;

    static class Node {
        long value;
        Node parent;
        Node left;
        Node right;

        Node(long value, Node parent) {
            this.value = value;
            this.parent = parent;
        }
    }

    static Node build(int depth, Node parent, long idx) {
        Node node = new Node(((idx * 31 + 7) % 10007) + 1, parent);
        if (depth > 0) {
            node.left = build(depth - 1, node, idx * 2);
            node.right = build(depth - 1, node, idx * 2 + 1);
        }
        return node;
    }

    static long visit(Node node, long total) {
        total = (total * 31 + node.value) % MOD;
        for (Node p = node.parent; p != null; p = p.parent) {
            total = (total * 31 + p.value) % MOD;
        }
        if (node.left != null) {
            total = visit(node.left, total);
        }
        if (node.right != null) {
            total = visit(node.right, total);
        }
        return total;
    }

    public static void main(String[] args) {
        Node root = build(DEPTH, null, 1);
        long total = 0;
        for (int pass = 0; pass < PASSES; ++pass) {
            total = visit(root, total);
        }
        System.out.println(32767);
        System.out.println(total);
    }
}
