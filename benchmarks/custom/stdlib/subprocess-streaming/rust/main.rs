// subprocess-streaming (rust entry) -- 96 concurrent-batch child processes.
//
// Build:  rustc -C opt-level=3 -o subprocess-streaming.exe main.rs
// Run:    subprocess-streaming.exe
//
// Same workload, tokens, batching, fold definitions and output line in every
// language entry (see ../README.md).
//
// Mechanism: std::process::Command with piped stdout/stderr. One reader
// thread per stream folds bytes as they arrive (std::io::Read chunks); the
// batch joins by waiting each child and then joining its reader threads
// (pipes reach EOF when the child exits; cmd's echo children spawn no
// grandchildren). Windows suite machine: token children are spelled through
// cmd /c; the sleeper is the ping executable spawned directly, for the
// orphan reason documented in ../README.md.

use std::io::Read;
use std::process::{Child, Command, Stdio};
use std::thread::{self, JoinHandle};
use std::time::Duration;

const BATCHES: i64 = 6;
const BATCH: i64 = 16;

/// (bytes, fold) for one stream, folded chunk by chunk as they arrive.
fn read_stream(mut pipe: impl Read) -> (u64, u64) {
    let mut bytes: u64 = 0;
    let mut fold: u64 = 0;
    let mut buf = [0u8; 4096];
    loop {
        match pipe.read(&mut buf) {
            Ok(0) => break,
            Ok(n) => {
                bytes += n as u64;
                for &b in &buf[..n] {
                    if b != 13 && b != 10 {
                        // CR/LF terminator is not a token byte.
                        fold += u64::from(b);
                    }
                }
            }
            Err(_) => break,
        }
    }
    (bytes, fold)
}

struct Running {
    child: Child,
    out_thread: JoinHandle<(u64, u64)>,
    err_thread: JoinHandle<(u64, u64)>,
}

fn kill_and_reap(mut running: Vec<Running>) {
    for r in &mut running {
        let _ = r.child.kill();
    }
    for mut r in running {
        let _ = r.child.wait();
        let _ = r.out_thread.join();
        let _ = r.err_thread.join();
    }
}

fn run() -> Result<(), Box<dyn std::error::Error>> {
    let mut stdout_bytes: u64 = 0;
    let mut stderr_bytes: u64 = 0;
    let mut byte_fold: u64 = 0;
    let mut exit3_count: u64 = 0;

    for batch in 0..BATCHES {
        let mut running: Vec<Running> = Vec::with_capacity(BATCH as usize);
        let mut start: Result<(), Box<dyn std::error::Error>> = Ok(());
        for i in 0..BATCH {
            let g = batch * BATCH + i;
            let script = if g % 2 == 0 {
                format!("echo tok{g}")
            } else {
                format!("echo tok{g}>&2&exit 3")
            };
            let spawned = Command::new("cmd")
                .args(["/c", &script])
                .stdin(Stdio::null())
                .stdout(Stdio::piped())
                .stderr(Stdio::piped())
                .spawn();
            match spawned {
                Ok(mut child) => {
                    let out_pipe = child.stdout.take().expect("piped stdout");
                    let err_pipe = child.stderr.take().expect("piped stderr");
                    running.push(Running {
                        child,
                        out_thread: thread::spawn(move || read_stream(out_pipe)),
                        err_thread: thread::spawn(move || read_stream(err_pipe)),
                    });
                }
                Err(e) => {
                    start = Err(Box::new(e));
                    break;
                }
            }
        }
        if let Err(e) = start {
            kill_and_reap(running);
            return Err(e);
        }

        for mut r in running {
            let status = r.child.wait()?;
            let (out_bytes, out_fold) = r.out_thread.join().unwrap_or((0, 0));
            let (err_bytes, err_fold) = r.err_thread.join().unwrap_or((0, 0));
            stdout_bytes += out_bytes;
            stderr_bytes += err_bytes;
            byte_fold += out_fold + err_fold;
            if status.code() == Some(3) {
                exit3_count += 1;
            }
        }
    }

    let mut sleeper = Command::new("ping")
        .args(["-n", "30", "127.0.0.1"])
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()?;
    thread::sleep(Duration::from_millis(50));
    let _ = sleeper.kill();
    let status = sleeper.wait()?;
    let killed_nonzero = if status.success() { 0 } else { 1 };

    println!(
        "stdout_bytes={stdout_bytes} stderr_bytes={stderr_bytes} \
         byte_fold={byte_fold} exit3_count={exit3_count} killed_nonzero={killed_nonzero}"
    );
    Ok(())
}

fn main() {
    if let Err(e) = run() {
        eprintln!("{e}");
        std::process::exit(1);
    }
}
