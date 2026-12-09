public class Main {
    static final int N = 100000;
    static final int MAXLVL = 12;
    static final int MOD = 65521;

    static class Node {
        long key;
        Node[] forward;

        Node(long key, int level) {
            this.key = key;
            this.forward = new Node[level];
        }
    }

    static Node head = new Node(-1, MAXLVL);
    static long size = 0;
    static long total = 0;

    static int levelOf(long key) {
        long z = ((key + 1) * 2654435761L) % 4294967296L;
        int level = 1;
        while (z >= 2147483648L && level < MAXLVL) {
            ++level;
            z = (z << 1) % 4294967296L;
        }
        return level;
    }

    static void descent(long key, Node[] update) {
        Node cur = head;
        for (int lvl = MAXLVL - 1; lvl >= 0; --lvl) {
            while (cur.forward[lvl] != null && cur.forward[lvl].key < key) {
                cur = cur.forward[lvl];
            }
            update[lvl] = cur;
        }
    }

    static void insert(long key) {
        Node[] update = new Node[MAXLVL];
        descent(key, update);
        int lev = levelOf(key);
        Node node = new Node(key, lev);
        for (int lvl = 0; lvl < lev; ++lvl) {
            node.forward[lvl] = update[lvl].forward[lvl];
            update[lvl].forward[lvl] = node;
        }
        ++size;
    }

    static void remove(long key) {
        Node[] update = new Node[MAXLVL];
        descent(key, update);
        Node found = update[0].forward[0];
        if (found != null && found.key == key) {
            int lev = levelOf(key);
            for (int lvl = 0; lvl < lev; ++lvl) {
                update[lvl].forward[lvl] = found.forward[lvl];
            }
            --size;
        }
    }

    static void search(long key) {
        Node cur = head;
        long steps = 0;
        for (int lvl = MAXLVL - 1; lvl >= 0; --lvl) {
            while (cur.forward[lvl] != null && cur.forward[lvl].key <= key) {
                cur = cur.forward[lvl];
                ++steps;
            }
        }
        total = (total * 31 + steps) % MOD;
        if (cur.key == key) {
            total = (total * 31 + 1) % MOD;
        }
    }

    public static void main(String[] args) {
        for (long key = 0; key < N; ++key) {
            insert(key);
        }
        for (long key = 0; key < N; ++key) {
            search(key);
        }
        for (long key = 0; key < N; key += 2) {
            remove(key);
        }
        for (long key = 0; key < N; ++key) {
            search(key);
        }
        System.out.println(size);
        System.out.println(total);
    }
}
