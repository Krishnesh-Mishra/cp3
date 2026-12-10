// durable-checkpoint (java entry) -- kill-and-recover checkpointing.
//
// Modes (args[0]):
//   write    append records 0..COMMIT_FIRST-1 to checkpoint.log in the cwd,
//            one commit per record (append line + FileChannel.force(true)),
//            print "READY 10000" (flushed), then block forever.
//   recover  read checkpoint.log, verify seqs are contiguous 0..k-1 and
//            every checksum is valid, append records k..TOTAL-1 with the
//            same commit, then print the final count and fold (two lines).
//
// Record line: seq,value,checksum
//   value    = (seq * 37 + 11) % 10007
//   checksum = (seq * 1009 + value * 917 + 13) % 1000003
// Fold: sum(values over all TOTAL records) % 1000003.

import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.util.List;
import java.util.concurrent.CountDownLatch;

public class Main {
    private static final long TOTAL = 20000;
    private static final long COMMIT_FIRST = 10000;
    private static final long PRIME = 1000003;
    private static final Path LOG = Paths.get("checkpoint.log");
    private static final Path TMP = Paths.get("checkpoint.log.tmp");

    private static long value(long seq) {
        return (seq * 37 + 11) % 10007;
    }

    private static long checksum(long seq, long val) {
        return (seq * 1009 + val * 917 + 13) % PRIME;
    }

    private static String line(long seq) {
        long val = value(seq);
        return seq + "," + val + "," + checksum(seq, val) + "\n";
    }

    private static void initLog() throws IOException {
        // Atomic truncate: force an empty tmp file, then Files.move it
        // over the log, so the log is never observed half-truncated.
        try (FileOutputStream tmp = new FileOutputStream(TMP.toFile())) {
            tmp.getChannel().force(true);
        }
        Files.move(TMP, LOG, StandardCopyOption.REPLACE_EXISTING);
    }

    private static void commit(FileOutputStream out, long seq) throws IOException {
        out.write(line(seq).getBytes(StandardCharsets.UTF_8));
        out.flush();
        out.getChannel().force(true);
    }

    private static void doWrite() throws IOException, InterruptedException {
        initLog();
        try (FileOutputStream out = new FileOutputStream(LOG.toFile(), true)) {
            for (long seq = 0; seq < COMMIT_FIRST; seq++) {
                commit(out, seq);
            }
            System.out.println("READY " + COMMIT_FIRST);
            System.out.flush();
            new CountDownLatch(1).await();
        }
    }

    private static void doRecover() throws IOException {
        long fold = 0;
        long count = 0;
        if (Files.exists(LOG)) {
            List<String> lines = Files.readAllLines(LOG, StandardCharsets.UTF_8);
            for (String raw : lines) {
                String trimmed = raw.trim();
                if (trimmed.isEmpty()) {
                    continue;
                }
                String[] parts = trimmed.split(",");
                if (parts.length != 3) {
                    throw new IOException("bad record: " + trimmed);
                }
                long seq = Long.parseLong(parts[0].trim());
                long val = Long.parseLong(parts[1].trim());
                long chk = Long.parseLong(parts[2].trim());
                if (seq != count) {
                    throw new IOException("seq gap: expected " + count + ", got " + seq);
                }
                if (val != value(seq) || chk != checksum(seq, val)) {
                    throw new IOException("checksum mismatch at seq " + seq);
                }
                fold = (fold + val) % PRIME;
                count++;
            }
        }
        if (count > TOTAL) {
            throw new IOException("log has " + count + " records, more than TOTAL=" + TOTAL);
        }
        try (FileOutputStream out = new FileOutputStream(LOG.toFile(), true)) {
            for (long seq = count; seq < TOTAL; seq++) {
                commit(out, seq);
                fold = (fold + value(seq)) % PRIME;
            }
        }
        System.out.println(TOTAL);
        System.out.println(fold);
    }

    public static void main(String[] args) {
        if (args.length < 1 || (!args[0].equals("write") && !args[0].equals("recover"))) {
            System.err.println("usage: Main write|recover");
            System.exit(2);
        }
        try {
            if (args[0].equals("write")) {
                doWrite();
            } else {
                doRecover();
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            System.err.println(e);
            System.exit(1);
        } catch (IOException | RuntimeException e) {
            System.err.println(e);
            System.exit(1);
        }
    }
}
