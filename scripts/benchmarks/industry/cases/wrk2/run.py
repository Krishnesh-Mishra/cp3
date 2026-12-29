#!/usr/bin/env python3
"""Bounded, loopback-only HTTP/1.1 plaintext benchmark using upstream wrk2."""
import argparse
from datetime import datetime, timezone
import hashlib
import http.client
import json
import os
from pathlib import Path
import platform
import re
import shutil
import signal
import socket
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from industry_results import record_receipt

HERE = Path(__file__).resolve().parents[5] / "benchmarks/industry/cases/wrk2"
UPSTREAM = '44a94c17d8e6a0bac8559b53da76848e430cb7a7'
BODY = b'hello, world!'
LISTEN = '127.0.0.1'
RATE_TOLERANCE = 0.05


def sha(path):
    with open(path, 'rb') as src:
        return hashlib.file_digest(src, 'sha256').hexdigest()


def current_utc():
    return datetime.now(timezone.utc).isoformat()


def terminate(proc):
    if proc.poll() is None:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
        try:
            proc.wait(timeout=1.5)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait(timeout=1)


def run_cli(command, seconds, deadline, env):
    budget = min(seconds, deadline - time.monotonic() - 3)
    if budget <= 0:
        raise TimeoutError('whole-case deadline reached')
    p = subprocess.Popen(command, stdin=subprocess.DEVNULL,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         start_new_session=True, env=env)
    try:
        stdout, stderr = p.communicate(timeout=budget)
    except subprocess.TimeoutExpired:
        terminate(p)
        stdout, stderr = p.communicate(timeout=1)
        return 124, stdout, stderr + b'\nwrk2 command deadline exceeded\n'
    finally:
        terminate(p)
    return p.returncode, stdout, stderr


def only(pattern, text):
    matches = re.findall(pattern, text, re.M)
    if len(matches) != 1:
        raise ValueError(f'missing or ambiguous wrk2 output: {pattern}')
    return matches[0]


def milliseconds(value, unit):
    return float(value) * {'us': .001, 'ms': 1, 's': 1000, 'm': 60000, 'h': 3600000}[unit]


def parse_run(raw, offered, length, threads, record_histogram):
    text = raw.decode('utf-8', 'strict')
    if re.search(r'Socket errors:|Non-2xx or 3xx responses:', text):
        raise ValueError('wrk2 reported transport or HTTP errors')
    checked, bad = map(int, only(r'^Response oracle: checked=(\d+) bad=(\d+)$', text))
    count, duration, unit = only(r'^\s+(\d+) requests in ([\d.]+)(us|ms|s|m|h),', text)
    measured_rate = float(only(r'^Requests/sec:\s+([\d.]+)$', text))
    measured_duration = milliseconds(duration, unit) / 1000
    if int(count) == 0 or checked != int(count) or bad:
        raise ValueError(f'response oracle mismatch: requests={count}, checked={checked}, bad={bad}')
    if abs(measured_duration - length) > 2:
        raise ValueError(f'actual duration {measured_duration}s differs from configured {length}s')
    if abs(measured_rate / offered - 1) > RATE_TOLERANCE:
        raise ValueError(f'achieved {measured_rate:.2f} RPS differs from offered {offered} by >5%')
    result = {'completed': int(count), 'checked': checked, 'bad': bad,
              'achieved_rps': measured_rate, 'observed_duration_s': measured_duration}
    if record_histogram:
        header = 'Latency Distribution (HdrHistogram - Recorded Latency)'
        if text.count(header) != 1 or 'Uncorrected Latency' in text:
            raise ValueError('expected exactly one corrected latency histogram')
        if text.count('Thread calibration:') != threads:
            raise ValueError('not all wrk2 threads completed calibration')
        histogram = text.split(header, 1)[1].split('---', 1)[0]
        samples = int(only(r'Total count\s*=\s*(\d+)', histogram))
        if samples < 10000:
            raise ValueError(f'corrected histogram contains only {samples} samples (<10000)')
        tails = {}
        for label, pattern in [('p99_ms', '99\\.000'), ('p99_9_ms', '99\\.900')]:
            value, unit = only(r'^\s+' + pattern + r'%\s+([\d.]+)(us|ms|s|m|h)\s*$', histogram)
            tails[label] = milliseconds(value, unit)
        if not (0 < tails['p99_ms'] <= tails['p99_9_ms']):
            raise ValueError('invalid corrected percentile order or non-positive latency')
        result |= {'corrected_histogram_count': samples, **tails}
    return result


def expect(port, path, status, body):
    c = http.client.HTTPConnection(LISTEN, port, timeout=.75)
    try:
        c.request('GET', path)
        r = c.getresponse()
        mime = (r.getheader('Content-Type') or '').split(';', 1)[0].lower().strip()
        if r.status != status or mime != 'text/plain' or r.read(len(body) + 1) != body:
            raise ValueError(f'local server HTTP contract mismatch at {path}')
    finally:
        c.close()


def main():
    start = time.monotonic()
    cap = start + 600
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--wrk2', type=Path, required=True)
    p.add_argument('--wrk2-sha256', required=True, help='fingerprint of the client produced by the pinned build')
    p.add_argument('--server', choices=('cp3', 'cpp', 'go', 'node', 'python'), required=True)
    p.add_argument('--program', type=Path, help='prebuilt CP3, C++ or Go server binary')
    p.add_argument('--out', type=Path, required=True, help='new output directory outside the repository')
    p.add_argument('--rate', type=int, default=500)
    p.add_argument('--warmup', type=int, default=15)
    p.add_argument('--duration', type=int, default=35)
    a = p.parse_args()
    if not (500 <= a.rate <= 1500 and 12 <= a.warmup <= 30 and 35 <= a.duration <= 90):
        p.error('rate 500–1500, warm-up 12–30s, duration 35–90s')
    if (a.server in ('node', 'python')) == (a.program is not None):
        p.error('pass --program for compiled servers only')
    wrk = a.wrk2.resolve(strict=True)
    digest = sha(wrk)
    if digest != a.wrk2_sha256.lower():
        p.error('wrk2 executable hash mismatch')
    if a.server == 'node':
        launcher = shutil.which('node')
        if launcher is None:
            p.error('Node is unavailable')
        program = HERE / 'plain/js/server.mjs'
        command = [launcher, str(program)]
    elif a.server == 'python':
        program = HERE / 'plain/python/main.py'
        command = [sys.executable, str(program)]
    else:
        program = a.program.resolve(strict=True)
        command = [str(program)]
    a.out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, LC_ALL='C')
    env.pop('GOMAXPROCS', None)
    if a.server == 'go':
        env['GOMAXPROCS'] = '1'
    # All server and client traffic is constrained by literals; the CLI accepts no URL/host.
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as choose:
        choose.bind((LISTEN, 0))
        port = choose.getsockname()[1]
    threads, connections = 2, 16
    receipt = {
        'status': 'running', 'purpose': 'local smoke, no comparative rank', 'started_utc': current_utc(), 'limit_s': 600,
        'server': a.server, 'server_path': str(program), 'server_sha256': sha(program),
        'server_launcher_sha256': sha(command[0]), 'wrk2_upstream_commit': UPSTREAM,
        'wrk2_sha256': digest, 'host': platform.uname()._asdict(),
        'payload': BODY.decode('ascii'), 'protocol': 'HTTP/1.1', 'host_port': f'{LISTEN}:{port}',
        'warmup_s': a.warmup, 'duration_s': a.duration, 'offered_rps': a.rate,
        'connections': connections, 'client_threads': threads, 'go_gomaxprocs': 1 if a.server == 'go' else None,
    }
    server = None
    checked = False
    save = lambda: (a.out / 'receipt.json').write_text(json.dumps(receipt, indent=2) + '\n')
    save()
    try:
        _, wout, werr = run_cli([str(wrk), '--help'], 5, cap, env)
        if b'--rate' not in wout + werr:
            raise ValueError('client does not recognize wrk2 fixed rate option')
        with (a.out / 'server.stdout').open('wb') as so, (a.out / 'server.stderr').open('wb') as se:
            server = subprocess.Popen(command + [str(port)], stdin=subprocess.DEVNULL,
                                      stdout=so, stderr=se, start_new_session=True, env=env)
            ready_by = min(cap - 4, time.monotonic() + 10)
            marker = f'READY {port}'.encode()
            while marker not in (a.out / 'server.stdout').read_bytes().splitlines():
                if server.poll() is not None or time.monotonic() >= ready_by:
                    raise RuntimeError('selected local server did not emit its ready signal')
                time.sleep(.05)
            expect(port, '/healthz', 200, b'ok')
            expect(port, '/plaintext', 200, BODY)
            expect(port, '/unknown', 404, b'not found')
            for phase, seconds in [('warmup', a.warmup), ('measured', a.duration)]:
                argv = [str(wrk), '-t', str(threads), '-c', str(connections),
                        '-d', f'{seconds}s', '-R', str(a.rate), '--timeout', '2s',
                        '--latency', '-s', str(HERE / 'plain/check_response.lua'),
                        f'http://{LISTEN}:{port}/plaintext']
                receipt[phase + '_argv'] = argv
                receipt[phase + '_started_utc'] = current_utc()
                save()
                rc, raw, err = run_cli(argv, seconds + 8, cap, env)
                receipt[phase + '_exit'] = rc
                receipt[phase + '_finished_utc'] = current_utc()
                (a.out / (phase + '.stdout')).write_bytes(raw)
                (a.out / (phase + '.stderr')).write_bytes(err)
                if rc or err:
                    raise ValueError(f'{phase} client exit {rc}; see raw log')
                receipt[phase] = parse_run(raw, a.rate, seconds, threads, phase == 'measured')
                save()
            expect(port, '/healthz', 200, b'ok')
            checked = True
    except (ValueError, OSError, RuntimeError, TimeoutError, KeyboardInterrupt, subprocess.SubprocessError) as e:
        receipt['invalid_reason'] = str(e)
    finally:
        if server is not None:
            terminate(server)
        receipt.update(status='complete' if checked else 'invalid',
                       ended_utc=current_utc(), elapsed_s=round(time.monotonic() - start, 3),
                       server_stopped=server is None or server.poll() is not None)
        save()
    record_receipt('wrk2-' + a.server, {key: receipt.get(key) for key in (
        'server', 'status', 'offered_rps', 'duration_s', 'connections', 'measured', 'invalid_reason')})
    print(json.dumps(receipt, indent=2))
    return 0 if checked else 1


if __name__ == '__main__':
    if '--portable' in sys.argv:
        import portable
        sys.exit(portable.main([arg for arg in sys.argv[1:] if arg != '--portable']))
    signal.signal(signal.SIGTERM, lambda *_: (_ for _ in ()).throw(KeyboardInterrupt('terminated')))
    sys.exit(main())
