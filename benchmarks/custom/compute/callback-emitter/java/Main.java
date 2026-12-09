import java.util.ArrayList;
import java.util.List;

public class Main {
    static final long LISTENERS = 20000;
    static final long ROUNDS = 1000;
    static final long MOD = 65521;

    interface Listener {
        void onEvent(long payload);
    }

    // Java lambdas capture effectively-final values only, so the shared
    // mutable total lives in this cell; every listener captures the same
    // Cell reference plus its own k.
    static final class Cell {
        long value;
    }

    static final class Emitter {
        final List<Listener>[] lists;

        @SuppressWarnings("unchecked")
        Emitter() {
            lists = new ArrayList[4];
            for (int i = 0; i < 4; ++i) {
                lists[i] = new ArrayList<>();
            }
        }

        void on(int code, Listener listener) {
            lists[code].add(listener);
        }

        void emit(int code, long payload) {
            for (Listener listener : lists[code]) {
                listener.onEvent(payload);
            }
        }
    }

    static Listener makeListener(long k, Cell total) {
        return payload -> {
            total.value = (total.value * 31 + (payload + k)) % MOD;
        };
    }

    public static void main(String[] args) {
        Cell total = new Cell();
        Emitter emitter = new Emitter();
        for (long k = 0; k < LISTENERS; ++k) {
            int code = (int) (k % 4);
            emitter.on(code, makeListener(k, total));
        }
        for (long r = 0; r < ROUNDS; ++r) {
            for (int code = 0; code < 4; ++code) {
                emitter.emit(code, r);
            }
        }
        System.out.println(LISTENERS);
        System.out.println(total.value);
    }
}
