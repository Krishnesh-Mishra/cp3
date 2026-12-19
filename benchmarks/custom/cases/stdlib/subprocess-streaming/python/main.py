"""subprocess-streaming (python entry) -- 96 concurrent-batch child processes.

Run:   python main.py

Same workload, tokens, batching, fold definitions and output line in every
language entry (see ../README.md).

Mechanism: plain ``subprocess.Popen`` children plus one reader thread per
child stream. Each reader folds bytes with raw ``os.read`` chunks as they
arrive, so the fold is chunk-boundary independent. Windows suite machine:
the token children are spelled through ``cmd /c`` (``echo`` is a cmd builtin,
and ``exit 3`` is a cmd builtin); the sleeper is the ``ping`` executable
spawned directly, for the orphan reason documented in ../README.md.
"""

import os
import subprocess
import threading
import time

BATCHES = 6
BATCH = 16


class StreamFold:
    """One stream's running totals (plain object, no __slots__)."""

    def __init__(self):
        self.bytes = 0
        self.fold = 0


def read_stream(stream, fold):
    fd = stream.fileno()
    while True:
        chunk = os.read(fd, 4096)
        if not chunk:
            break
        fold.bytes += len(chunk)
        for byte in chunk:
            if byte != 13 and byte != 10:  # CR/LF terminator is not a token byte
                fold.fold += byte


def kill_and_reap(processes, threads):
    for proc in processes:
        if proc.poll() is None:
            try:
                proc.kill()
            except OSError:
                pass
    for thread in threads:
        thread.join()
    for proc in processes:
        proc.wait()


def main():
    stdout_bytes = 0
    stderr_bytes = 0
    byte_fold = 0
    exit3_count = 0

    for batch in range(BATCHES):
        processes = []
        threads = []
        folds = []  # (is_stderr, StreamFold) in reader-start order
        try:
            for i in range(BATCH):
                g = batch * BATCH + i
                if g % 2 == 0:
                    script = f"echo tok{g}"
                else:
                    script = f"echo tok{g}>&2&exit 3"
                proc = subprocess.Popen(
                    ["cmd", "/c", script],
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                )
                processes.append(proc)
                for is_stderr, stream in enumerate((proc.stdout, proc.stderr)):
                    fold = StreamFold()
                    folds.append((is_stderr, fold))
                    thread = threading.Thread(
                        target=read_stream, args=(stream, fold))
                    thread.start()
                    threads.append(thread)
        except BaseException:
            kill_and_reap(processes, threads)
            raise

        for thread in threads:
            thread.join()
        for proc in processes:
            if proc.wait() == 3:
                exit3_count += 1
        for is_stderr, fold in folds:
            byte_fold += fold.fold
            if is_stderr:
                stderr_bytes += fold.bytes
            else:
                stdout_bytes += fold.bytes

    sleeper = subprocess.Popen(
        ["ping", "-n", "30", "127.0.0.1"],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        time.sleep(0.05)
        if sleeper.poll() is None:
            sleeper.kill()
    finally:
        sleeper_code = sleeper.wait()
    killed_nonzero = 1 if sleeper_code != 0 else 0

    print(
        f"stdout_bytes={stdout_bytes} stderr_bytes={stderr_bytes} "
        f"byte_fold={byte_fold} exit3_count={exit3_count} "
        f"killed_nonzero={killed_nonzero}"
    )


if __name__ == "__main__":
    main()
