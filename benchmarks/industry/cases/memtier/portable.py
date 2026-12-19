"""Cross-platform, matched sequential RESP2 client comparison."""
from contextlib import contextmanager
from pathlib import Path
import argparse
import os
import shutil
import statistics
import subprocess
import sys
import time
import uuid

import run as upstream
from industry_results import record_section, table
from peer import build_peer, kill_process_tree, normalized_text, windows_peak_rss

HERE = Path(__file__).resolve().parent


@contextmanager
def redis_instance(work, binary, image):
    if binary:
        port=upstream.free_port()
        with (work/"redis.log").open("wb") as log:
            process=subprocess.Popen([str(binary),"--bind","127.0.0.1","--port",str(port),"--save","",
                                     "--appendonly","no","--dir",str(work)],stdout=log,stderr=log,
                                     start_new_session=True)
            try:
                yield port
            finally:
                if process.poll() is None:
                    kill_process_tree(process)
                process.wait()
    else:
        name="cp3-resp2-"+uuid.uuid4().hex[:10]
        subprocess.run(["docker","run","-d","--rm","--name",name,"-p","127.0.0.1::6379",image,
                        "--save","","--appendonly","no"],check=True,capture_output=True,timeout=60)
        try:
            address=subprocess.check_output(["docker","port",name,"6379/tcp"],text=True).strip()
            yield int(address.rsplit(":",1)[1])
        finally:
            subprocess.run(["docker","rm","-f",name],capture_output=True,timeout=30)


def ready(port):
    deadline=time.monotonic()+15
    while time.monotonic()<deadline:
        try:
            if upstream.resp(port,"PING")==b"PONG" and upstream.resp(port,"DBSIZE")==0:
                return
        except (OSError,RuntimeError):
            pass
        time.sleep(.05)
    raise RuntimeError("private Redis fixture failed readiness")


def main(argv):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c",type=Path,required=True)
    parser.add_argument("--cp3-root",type=Path,required=True)
    parser.add_argument("--redis-package",type=Path,required=True,help="pinned redis-cp3 checkout")
    parser.add_argument("--redis-server-bin",type=Path,help="native Redis executable; otherwise use an isolated Docker fixture")
    parser.add_argument("--docker-image",default="redis:7-alpine")
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--reps",type=int,default=3)
    parser.add_argument("--language",action="append",choices=("cp3","cpp","go","js","python"))
    args=parser.parse_args(argv)
    if not 1<=args.reps<=10:parser.error("reps must be 1..10")
    work=args.out.resolve();work.mkdir(parents=True)
    case=HERE/"resp2"
    env={**os.environ,"CP3_ROOT":str(args.cp3_root.resolve())}
    commands={}
    for language in args.language or ["cp3","cpp","go","js","python"]:
        project=work/language
        if language=="cp3":
            shutil.copytree(case/language,project,ignore=shutil.ignore_patterns(".cp3"))
            subprocess.run([str(args.cp3c.resolve()),"link",str(args.redis_package.resolve())],cwd=project,env=env,check=True,timeout=120)
            subprocess.run([str(args.cp3c.resolve()),"build","src/index.cp3","--release"],cwd=project,env=env,check=True,timeout=300)
            commands[language]=[str(project/".cp3/out"/("index.exe" if os.name=="nt" else "index"))]
        else:
            def invoke(command):
                subprocess.run(command,cwd=project,env=env,check=True,timeout=180)
            commands[language]=build_peer(language,case/language,project,invoke,
                                         cpp_flags=["-lws2_32"] if language=="cpp" and os.name=="nt" else ())
    rows=[]
    for language,command in commands.items():
        result={"language":language,"status":"failed","median_ms":None,"best_ms":None,"p95_ms":None,"peak_rss_mb":None,
                "sets":0,"gets":0,"keys_verified":0,"runs":0,"note":""}
        rows.append(result)
        times,memory=[],[]
        try:
            for repetition in range(args.reps):
                trial=work/language/f"trial-{repetition}"
                trial.mkdir()
                with redis_instance(trial,args.redis_server_bin.resolve() if args.redis_server_bin else None,args.docker_image) as port:
                    ready(port);before=upstream.counter(port)
                    child_env={**env,"CP3_MEMTIER_PORT":str(port)}
                    start=time.perf_counter()
                    process=subprocess.Popen(command,cwd=trial,env=child_env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,start_new_session=True)
                    try:
                        stdout,stderr=process.communicate(timeout=30)
                    except subprocess.TimeoutExpired:
                        kill_process_tree(process);process.communicate();raise RuntimeError("client timed out")
                    elapsed=(time.perf_counter()-start)*1000
                    rss=windows_peak_rss(process)
                    if process.returncode or stderr or normalized_text(stdout)!=b"sets=64 gets=192 verified=192\n":
                        raise RuntimeError("client response oracle failed")
                    after=upstream.counter(port)
                    observed={name:after[name]-before[name] for name in upstream.COUNTS}
                    if observed!=upstream.COUNTS or upstream.resp(port,"DBSIZE")!=upstream.KEYS:
                        raise RuntimeError("Redis command count or final key count mismatch")
                    if not all(upstream.resp(port,"GET",upstream.PREFIX+str(i))==upstream.VALUE.encode("ascii") for i in range(1,65)):
                        raise RuntimeError("Redis final-state oracle failed")
                    times.append(elapsed)
                    if rss is not None:memory.append(rss)
            result.update(status="pass",median_ms=round(statistics.median(times),3),best_ms=round(min(times),3),
                          p95_ms=round(max(times),3),peak_rss_mb=round(max(memory),2) if memory else None,
                          sets=64,gets=192,keys_verified=64,runs=len(times))
        except (OSError,RuntimeError,subprocess.SubprocessError) as exc:
            result.update(note=str(exc),runs=len(times))
        print(language,result,flush=True)
    header=f"Host: {sys.platform}; driver: portable RESP2 client; pipeline: 1; repetitions: {args.reps}\n\nEach sample uses an isolated Redis instance and verifies all 256 operations and final keys. Timing covers the client process; build and Redis startup are excluded.\n\n"
    record_section("memtier-portable-pipeline-1",header+table(rows,
                   ("language","status","median_ms","best_ms","p95_ms","peak_rss_mb","sets","gets","keys_verified","runs","note")))
    return 0 if all(row["status"]=="pass" for row in rows) else 1
