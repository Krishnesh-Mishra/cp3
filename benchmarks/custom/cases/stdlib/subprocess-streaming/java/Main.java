// subprocess-streaming (java entry) -- 96 concurrent-batch child processes.
//
// Same workload, tokens, batching, fold definitions and output line in every
// language entry (see ../README.md).
//
// Mechanism: ProcessBuilder with piped streams; one reader thread per child
// stream folds bytes in read() chunks as they arrive. A batch joins by
// waitFor() on every child and then joining its reader threads (the pipes
// reach EOF at child exit; cmd's echo children spawn no grandchildren).
// Windows suite machine: token children are spelled through cmd /c; the
// sleeper is the ping executable spawned directly, for the orphan reason
// documented in ../README.md.

import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;

public class Main {
    private static final int BATCHES = 6;
    private static final int BATCH = 16;

    // One stream's running totals, written by its single reader thread.
    private static final class Counts {
        long bytes;
        long fold;
    }

    private static Thread startReader(InputStream in, Counts counts) {
        Thread thread = new Thread(() -> {
            byte[] buf = new byte[4096];
            try {
                int n;
                while ((n = in.read(buf)) != -1) {
                    counts.bytes += n;
                    for (int i = 0; i < n; i++) {
                        int b = buf[i] & 0xFF;
                        if (b != 13 && b != 10) { // CR/LF is not a token byte
                            counts.fold += b;
                        }
                    }
                }
            } catch (IOException ignored) {
                // A broken pipe ends this stream's fold, like EOF.
            }
        });
        thread.start();
        return thread;
    }

    private static void reap(List<Process> processes) throws InterruptedException {
        for (Process process : processes) {
            process.destroyForcibly();
        }
        for (Process process : processes) {
            process.waitFor();
        }
    }

    public static void main(String[] args) throws Exception {
        long stdoutBytes = 0;
        long stderrBytes = 0;
        long byteFold = 0;
        long exit3Count = 0;

        for (int batch = 0; batch < BATCHES; batch++) {
            List<Process> processes = new ArrayList<>(BATCH);
            List<Counts> outCounts = new ArrayList<>(BATCH);
            List<Counts> errCounts = new ArrayList<>(BATCH);
            List<Thread> threads = new ArrayList<>(2 * BATCH);
            try {
                for (int i = 0; i < BATCH; i++) {
                    int g = batch * BATCH + i;
                    String script = g % 2 == 0
                            ? "echo tok" + g
                            : "echo tok" + g + ">&2&exit 3";
                    Process process = new ProcessBuilder("cmd", "/c", script).start();
                    processes.add(process);
                    Counts out = new Counts();
                    Counts err = new Counts();
                    outCounts.add(out);
                    errCounts.add(err);
                    threads.add(startReader(process.getInputStream(), out));
                    threads.add(startReader(process.getErrorStream(), err));
                }
            } catch (Exception e) {
                reap(processes);
                for (Thread thread : threads) {
                    thread.join();
                }
                throw e;
            }

            for (Process process : processes) {
                if (process.waitFor() == 3) {
                    exit3Count++;
                }
            }
            for (Thread thread : threads) {
                thread.join();
            }
            for (int i = 0; i < BATCH; i++) {
                stdoutBytes += outCounts.get(i).bytes;
                stderrBytes += errCounts.get(i).bytes;
                byteFold += outCounts.get(i).fold + errCounts.get(i).fold;
            }
        }

        // Stdin stays the default unused pipe (ping never reads it); the two
        // output streams are discarded.
        Process sleeper = new ProcessBuilder("ping", "-n", "30", "127.0.0.1")
                .redirectOutput(ProcessBuilder.Redirect.DISCARD)
                .redirectError(ProcessBuilder.Redirect.DISCARD)
                .start();
        int sleeperCode;
        try {
            Thread.sleep(50);
            sleeper.destroyForcibly();
        } finally {
            sleeperCode = sleeper.waitFor();
        }
        long killedNonzero = sleeperCode != 0 ? 1 : 0;

        System.out.printf(
                "stdout_bytes=%d stderr_bytes=%d byte_fold=%d exit3_count=%d killed_nonzero=%d%n",
                stdoutBytes, stderrBytes, byteFold, exit3Count, killedNonzero);
    }
}
