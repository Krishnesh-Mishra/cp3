// ast-interp (java entry) -- build a generated arithmetic AST of depth 10 in
// preorder from a xorshift64 stream, count its nodes, then evaluate it
// 2000 times and fold each result into a running total.
//
// Node kinds: 0 = const (value holds the constant, no children),
// 1 = neg (only left), 2 = add, 3 = mul, 4 = sub (left and right).
// Children are constructor-injected; eval normalizes every result with
// foldEval so the values stay in i64 (see README).
//
// Expected output: 742 then 35079.

public class Main {
    private static final long DEPTH = 10;
    private static final long REPEATS = 2000;
    private static final long MOD = 65521;
    private static final long SEED = 99991;

    private static long rngState = SEED;
    private static long createdNodes = 0;

    private static final class Node {
        final long kind;
        final long value;
        final Node left;
        final Node right;

        Node(long kind, long value, Node left, Node right) {
            this.kind = kind;
            this.value = value;
            this.left = left;
            this.right = right;
        }
    }

    private static long foldEval(long v) {
        return ((v % MOD) + MOD) % MOD;
    }

    private static long xsNext(long x) {
        x ^= x << 13;
        x ^= x >>> 7;
        x ^= x << 17;
        return x;
    }

    private static Node build(long depth) {
        rngState = xsNext(rngState);
        long r = rngState;
        createdNodes += 1;
        if (depth == 0) {
            long value = Long.remainderUnsigned(r, 100) - 50;
            return new Node(0, value, null, null);
        }
        long kind = Long.remainderUnsigned(r, 4) + 1;
        if (kind == 1) {
            Node left = build(depth - 1);
            return new Node(kind, 0, left, null);
        }
        Node left = build(depth - 1);
        Node right = build(depth - 1);
        return new Node(kind, 0, left, right);
    }

    private static long countNodes(Node node) {
        if (node == null) return 0;
        return 1 + countNodes(node.left) + countNodes(node.right);
    }

    private static long evalNode(Node node) {
        if (node == null) return 0;
        if (node.kind == 0) return foldEval(node.value);
        if (node.kind == 1) return foldEval(-evalNode(node.left));
        if (node.kind == 2) return foldEval(evalNode(node.left) + evalNode(node.right));
        if (node.kind == 3) return foldEval(evalNode(node.left) * evalNode(node.right));
        return foldEval(evalNode(node.left) - evalNode(node.right));
    }

    public static void main(String[] args) {
        Node root = build(DEPTH);
        long nodeCount = countNodes(root);
        long total = 0;
        for (long pass = 0; pass < REPEATS; ++pass) {
            total = (total * 31 + foldEval(evalNode(root))) % MOD;
        }
        System.out.println(nodeCount);
        System.out.println(total);
    }
}
