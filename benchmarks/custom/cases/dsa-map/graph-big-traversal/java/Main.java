import java.util.ArrayList;

public class Main {
    static final int VERTICES = 200000;
    static final int MOD = 65521;

    @SuppressWarnings("unchecked")
    public static void main(String[] args) {
        ArrayList<Integer>[] adj = new ArrayList[VERTICES];
        for (int i = 0; i < VERTICES; ++i) {
            adj[i] = new ArrayList<>();
        }
        boolean[] visited = new boolean[VERTICES];

        // Undirected edges, appended in the same order in every entry.
        for (int i = 0; i < VERTICES; ++i) {
            int[] targets = {(i + 1) % VERTICES, (i * 3 + 7) % VERTICES,
                             (i * 7 + 3) % VERTICES, (i * 13 + 29) % VERTICES,
                             (i * 31 + 101) % VERTICES};
            for (int j : targets) {
                if (j != i) {
                    adj[i].add(j);
                    adj[j].add(i);
                }
            }
        }

        long total = 0;
        long visitedCount = 0;

        // BFS from 0: mark visited when enqueued, fold when dequeued.
        {
            ArrayList<Integer> queue = new ArrayList<>();
            visited[0] = true;
            queue.add(0);
            int qh = 0;
            while (qh < queue.size()) {
                int cur = queue.get(qh);
                total = (total * 31 + (cur + 1)) % MOD;
                ++visitedCount;
                for (int nb : adj[cur]) {
                    if (!visited[nb]) {
                        visited[nb] = true;
                        queue.add(nb);
                    }
                }
                ++qh;
            }
        }

        for (int i = 0; i < VERTICES; ++i) {
            visited[i] = false;
        }

        // Iterative DFS from 0: mark visited on push, fold on pop;
        // neighbours are pushed in adj order, so they pop in reverse.
        {
            ArrayList<Integer> stack = new ArrayList<>();
            visited[0] = true;
            stack.add(0);
            while (!stack.isEmpty()) {
                int cur = stack.remove(stack.size() - 1);
                total = (total * 31 + (cur + 1)) % MOD;
                ++visitedCount;
                for (int nb : adj[cur]) {
                    if (!visited[nb]) {
                        visited[nb] = true;
                        stack.add(nb);
                    }
                }
            }
        }

        for (int i = 0; i < VERTICES; ++i) {
            visited[i] = false;
        }

        // Components pass: BFS (same queue discipline, no folding) from every
        // unvisited start node; fold the component count once at the end.
        long components = 0;
        for (int s = 0; s < VERTICES; ++s) {
            if (!visited[s]) {
                ++components;
                ArrayList<Integer> queue = new ArrayList<>();
                visited[s] = true;
                queue.add(s);
                int qh = 0;
                while (qh < queue.size()) {
                    int cur = queue.get(qh);
                    for (int nb : adj[cur]) {
                        if (!visited[nb]) {
                            visited[nb] = true;
                            queue.add(nb);
                        }
                    }
                    ++qh;
                }
            }
        }
        total = (total * 31 + components) % MOD;

        System.out.println(VERTICES);
        System.out.println(total);
    }
}
