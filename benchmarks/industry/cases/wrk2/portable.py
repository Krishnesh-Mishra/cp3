"""Portable fixed-arrival-rate HTTP profile for the wrk2 workloads."""
from pathlib import Path
import argparse
import http.client
import os
import queue
import socket
import statistics
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "runner"))
from peer import build_peer, kill_process_tree, windows_peak_rss
from industry_results import record_receipt


def check_response(connection, path, expected, status=200):
    connection.request("GET", path)
    response = connection.getresponse()
    body = response.read()
    if response.status != status or body != expected or response.getheader("Content-Type", "").split(";")[0].strip() != "text/plain":
        raise RuntimeError(f"HTTP oracle mismatch for {path}")


def load(port, rate, seconds, connections):
    tasks = queue.Queue()
    samples, failures = [], []
    def worker():
        connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        while True:
            scheduled = tasks.get()
            try:
                if scheduled is None:
                    break
                check_response(connection, "/plaintext", b"hello, world!")
                samples.append((time.perf_counter()-scheduled)*1000)
            except (OSError, http.client.HTTPException, RuntimeError) as error:
                failures.append(str(error))
                connection.close()
                connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
            finally:
                tasks.task_done()
        connection.close()
    workers = [threading.Thread(target=worker) for _ in range(connections)]
    for worker_thread in workers:
        worker_thread.start()
    start = time.perf_counter()
    for i in range(rate*seconds):
        scheduled = start + i/rate
        remaining = scheduled-time.perf_counter()
        if remaining>0:
            time.sleep(remaining)
        tasks.put(scheduled)
    tasks.join()
    elapsed = max(seconds, time.perf_counter()-start)
    for _ in workers:
        tasks.put(None)
    for worker_thread in workers:
        worker_thread.join()
    ordered=sorted(samples)
    def percentile(percent):
        return round(ordered[max(0, min(len(ordered)-1, (len(ordered)*percent+999)//1000-1))],3) if ordered else None
    return {"completed":len(samples),"checked":len(samples),"bad":len(failures),
            "achieved_rps":round(len(samples)/elapsed,2),"observed_duration_s":round(elapsed,3),
            "p50_ms":percentile(500),"p95_ms":percentile(950),"p99_ms":percentile(990),
            "p99_9_ms":percentile(999)}


def main(argv):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c",type=Path,required=True)
    parser.add_argument("--cp3-root",type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--server",action="append",choices=("cp3","cpp","go","js","python"))
    parser.add_argument("--rate",type=int,default=500)
    parser.add_argument("--warmup",type=int,default=15)
    parser.add_argument("--duration",type=int,default=35)
    args=parser.parse_args(argv)
    if min(args.rate,args.warmup,args.duration)<1 or args.rate>1500 or args.duration>90:
        parser.error("positive rate, warmup and duration required")
    work=args.out.resolve();work.mkdir(parents=True)
    env={**os.environ,"CP3_ROOT":str(args.cp3_root.resolve())}
    commands={}
    case=HERE/"plain"
    import shutil
    for language in args.server or ["cp3","cpp","go","js","python"]:
        project=work/language
        if language=="cp3":
            shutil.copytree(case/language,project,ignore=shutil.ignore_patterns(".cp3"))
            subprocess.run([str(args.cp3c.resolve()),"build","src/index.cp3","--release"],
                           cwd=project,env=env,check=True,timeout=300)
            name="index.exe" if os.name=="nt" else "index"
            commands[language]=[str(project/".cp3/out"/name)]
        else:
            def invoke(command):
                subprocess.run(command,cwd=project,env=env,check=True,timeout=180)
            commands[language]=build_peer(language,case/language,project,invoke,
                                         cpp_flags=["-lws2_32"] if language=="cpp" and os.name=="nt" else ())
    failures=0
    for language,command in commands.items():
        project=work/language
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0));port=sock.getsockname()[1]
        server_env={**env,"GOMAXPROCS":"1"}
        result={"driver":"portable-open-loop","host":sys.platform,"server":language,"status":"failed",
                "offered_rps":args.rate,"duration_s":args.duration,"connections":16}
        with (project/"server.stdout").open("wb") as out,(project/"server.stderr").open("wb") as err:
            process=subprocess.Popen([*command,str(port)],cwd=project,env=server_env,stdout=out,stderr=err,
                                     start_new_session=True)
            try:
                deadline=time.monotonic()+10
                while f"READY {port}".encode() not in (project/"server.stdout").read_bytes():
                    if process.poll() is not None or time.monotonic()>=deadline:
                        raise RuntimeError("server failed readiness")
                    time.sleep(.025)
                connection=http.client.HTTPConnection("127.0.0.1",port,timeout=5)
                for path,body,status in (("/healthz",b"ok",200),("/plaintext",b"hello, world!",200),("/unknown",b"not found",404)):
                    check_response(connection,path,body,status)
                connection.close()
                warmup=load(port,args.rate,args.warmup,16)
                result["warmup"]=warmup
                if warmup["bad"]:raise RuntimeError("warmup response oracle failed")
                measured=load(port,args.rate,args.duration,16)
                result["measured"]=measured
                rss=windows_peak_rss(process)
                if rss is None and sys.platform.startswith("linux"):
                    for line in Path(f"/proc/{process.pid}/status").read_text().splitlines():
                        if line.startswith("VmHWM:"):
                            rss=int(line.split()[1])/1024
                result["peak_rss_mb"]=round(rss,2) if rss is not None else None
                if measured["bad"] or measured["completed"]!=args.rate*args.duration:
                    raise RuntimeError("measured response oracle failed")
                result["status"]="complete"
            except (RuntimeError,OSError) as exc:
                result["invalid_reason"]=str(exc);failures+=1
            finally:
                if process.poll() is None:
                    kill_process_tree(process)
                process.wait()
        record_receipt("wrk2-portable-"+language,result)
        print(language,result,flush=True)
    return bool(failures)
