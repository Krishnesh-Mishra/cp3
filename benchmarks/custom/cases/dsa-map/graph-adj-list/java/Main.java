import java.util.ArrayList;

public class Main {
    static final int VERTICES = 50000;
    static final int MOD = 65521;

    static class Node {
        long id;
        ArrayList<Node> adj = new ArrayList<>();
        boolean visited;

        Node(long id) {
            this.id = id;
        }
    }

    public static void main(String[] args) {
        ArrayList<Node> nodes = new ArrayList<>(VERTICES);
        for (int i = 0; i < VERTICES; ++i) {
            nodes.add(new Node(i));
        }

        for (int i = 0; i < VERTICES; ++i) {
            Node a = nodes.get(i);
            int[] targets = {(i + 1) % VERTICES, (i * 7 + 3) % VERTICES,
                             (i * 13 + 29) % VERTICES, (i * 31 + 101) % VERTICES};
            for (int j : targets) {
                if (j != i) {
                    Node b = nodes.get(j);
                    a.adj.add(b);
                    b.adj.add(a);
                }
            }
        }

        long total = 0;
        long visitedCount = 0;

        // BFS from nodes[0]: mark visited when enqueued, fold when dequeued.
        {
            ArrayList<Node> queue = new ArrayList<>();
            Node root = nodes.get(0);
            root.visited = true;
            queue.add(root);
            int qh = 0;
            while (qh < queue.size()) {
                Node cur = queue.get(qh);
                total = (total * 31 + (cur.id + 1)) % MOD;
                ++visitedCount;
                for (Node nb : cur.adj) {
                    if (!nb.visited) {
                        nb.visited = true;
                        queue.add(nb);
                    }
                }
                ++qh;
            }
        }

        for (Node n : nodes) {
            n.visited = false;
        }

        // Iterative DFS from nodes[0]: mark visited on push, fold on pop;
        // neighbours are pushed in adj order, so they pop in reverse.
        {
            ArrayList<Node> stack = new ArrayList<>();
            Node root = nodes.get(0);
            root.visited = true;
            stack.add(root);
            while (!stack.isEmpty()) {
                Node cur = stack.remove(stack.size() - 1);
                total = (total * 31 + (cur.id + 1)) % MOD;
                ++visitedCount;
                for (Node nb : cur.adj) {
                    if (!nb.visited) {
                        nb.visited = true;
                        stack.add(nb);
                    }
                }
            }
        }

        System.out.println(VERTICES);
        System.out.println(total);
    }
}
