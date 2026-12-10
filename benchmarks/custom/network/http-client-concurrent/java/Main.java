// http-client-concurrent (java entry) -- JDK standard library only
// (java.net.http.HttpClient).
//
// Build:  javac -d <classes-dir> Main.java
// Run:    java -cp "<classes-dir>" Main <port>
//         (the runner-owned mock server's port)
//
// Workload (identical in every language, see ../README.md):
//   REQUESTS=5000 GET /item?i=N requests, in waves of 256 concurrent
//   (launch 256 async sends, join all, next wave).  chk(N) =
//   (N*31+7) % 1000003; the expected body is exactly
//   "item-<N>-<chk(N)>".  A mismatch or any error counts as a failure.
//   fold = sum(chk(N) for successes) % 1000000007.
//
// Output (two lines on full success):
//   <success count>
//   fold=<fold>
//   and, only when there were failures, a third line: ERR <failures>
//
// Mechanism: HttpClient.sendAsync per request, CompletableFuture
// results joined per wave; the JDK client's own executor/pool runs
// the concurrent sends.  The client is pinned to HTTP/1.1: HttpClient
// defaults to HTTP/2 (h2c upgrade attempts against this HTTP/1.1 mock
// produced connect/channel errors in verification), and the mock
// contract below is HTTP/1.1.

import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.time.Duration;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CompletableFuture;

public final class Main {
    static final int REQUESTS = 5000;
    static final int WAVE = 256;
    static final int CHK_MOD = 1000003;
    static final int FOLD_MOD = 1000000007;

    static int chk(int n) {
        return (n * 31 + 7) % CHK_MOD;
    }

    public static void main(String[] args) {
        int port = 8080;
        if (args.length > 0) {
            try {
                port = Integer.parseInt(args[0]);
            } catch (NumberFormatException e) {
                System.err.println("invalid port: " + args[0]);
                System.exit(2);
            }
        }
        String base = "http://127.0.0.1:" + port;
        HttpClient client = HttpClient.newBuilder()
                .version(HttpClient.Version.HTTP_1_1)
                .connectTimeout(Duration.ofSeconds(10))
                .build();

        long count = 0;
        long errs = 0;
        long fold = 0;
        for (int start = 0; start < REQUESTS; start += WAVE) {
            int end = Math.min(start + WAVE, REQUESTS);
            List<CompletableFuture<Integer>> futures = new ArrayList<>();
            for (int n = start; n < end; n++) {
                final int index = n;
                HttpRequest request = HttpRequest.newBuilder(
                                URI.create(base + "/item?i=" + index))
                        .timeout(Duration.ofSeconds(10))
                        .GET()
                        .build();
                CompletableFuture<Integer> future = client
                        .sendAsync(request,
                                HttpResponse.BodyHandlers.ofString())
                        .thenApply(response -> {
                            if (response.statusCode() != 200) {
                                return -1;
                            }
                            String expected = "item-" + index + "-" + chk(index);
                            return expected.equals(response.body())
                                    ? chk(index) : -1;
                        })
                        .exceptionally(error -> -1);
                futures.add(future);
            }
            for (CompletableFuture<Integer> future : futures) {
                int value = future.join();
                if (value >= 0) {
                    count++;
                    fold = (fold + value) % FOLD_MOD;
                } else {
                    errs++;
                }
            }
        }

        System.out.println(count);
        System.out.println("fold=" + fold);
        if (errs > 0) {
            System.out.println("ERR " + errs);
        }
    }
}
