"""Single authority for managed paths, exclusive operations and artifact receipts."""
from __future__ import annotations

from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import stat
import subprocess
import sys
import uuid

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"
NAME = re.compile(r"[a-zA-Z0-9][a-zA-Z0-9_-]{0,79}\Z")


class DevError(RuntimeError):
    pass


def now():
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def run_id():
    return datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S") + "-" + uuid.uuid4().hex[:8]


def host_target():
    machine = platform.machine().lower()
    arch = {"amd64": "x64", "x86_64": "x64", "arm64": "arm64", "aarch64": "arm64"}.get(machine)
    system = platform.system().lower()
    if not arch or system not in {"windows", "linux"}:
        raise DevError(f"Unsupported native target: {system}-{machine}")
    return f"{system}-{arch}"


def named(value):
    if not NAME.fullmatch(value) or value.upper() in {"CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1, 10)), *(f"LPT{i}" for i in range(1, 10))}:
        raise DevError(f"Invalid workspace name: {value!r}")
    return value


def within(path, parent):
    """Reject traversal, symlinks/junctions and the containing directory itself."""
    path, parent = Path(path).absolute(), Path(parent).absolute()
    if path == parent or not path.is_relative_to(parent):
        raise DevError(f"Path outside managed location: {path}")
    if parent.resolve() != parent or path.resolve() != path:
        raise DevError(f"Refusing redirected path: {path}")
    return path


def managed(*parts):
    return within(BUILD.joinpath(*parts), BUILD)


def compiler_dir(target, config, scratch=None):
    if target not in {"windows-x64", "windows-arm64", "linux-x64", "linux-arm64"}:
        raise DevError(f"Unsupported target: {target}")
    if config not in {"release", "debug", "relwithdebinfo"}:
        raise DevError(f"Unknown configuration: {config}")
    if scratch:
        base = managed("scratch", named(scratch))
        if not (base / ".cp3dev.json").is_file():
            raise DevError(f"Create scratch workspace first: cp3dev scratch create {scratch}")
        return within(base / "compiler" / target / config, base)
    return managed("compiler", target, config)


def executable(directory, target):
    return directory / "bin" / ("cp3c.exe" if target.startswith("windows-") else "cp3c")


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp-" + uuid.uuid4().hex)
    temporary.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
    os.replace(temporary, path)


def execute(argv, *, cwd=ROOT, env=None, dry_run=False, quiet=False, stdout=None, stderr=None):
    argv = [str(a) for a in argv]
    if not quiet or dry_run:
        print("+ " + subprocess.list2cmdline(argv), flush=True, file=sys.stderr)
    if dry_run:
        return 0
    try:
        return subprocess.run(argv, cwd=cwd, env=env, stdout=stdout, stderr=stderr).returncode
    except OSError as exc:
        raise DevError(str(exc)) from exc


def checked(argv, **kwargs):
    result = execute(argv, **kwargs)
    if result:
        raise DevError(f"Command failed (exit {result}): {argv[0]}")


def command(name):
    value = shutil.which(name)
    if not value:
        raise DevError(f"Missing prerequisite: {name} (run cp3dev doctor)")
    return str(Path(value).resolve())


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest() if hasattr(hashlib, "file_digest") else _hash(source)


def _hash(source):
    digest = hashlib.sha256()
    for chunk in iter(lambda: source.read(1024 * 1024), b""):
        digest.update(chunk)
    return digest.hexdigest()


def git(*args):
    result = subprocess.run(["git", "--no-optional-locks", *args], cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if result.returncode:
        raise DevError(result.stderr.strip() or "Git inspection failed")
    return result.stdout.strip()


def protected_worktrees():
    return [Path(line[9:]).resolve() for line in git("worktree", "list", "--porcelain").splitlines() if line.startswith("worktree ")][1:]


def size_of(path):
    """Logical bytes, without following links or Windows junctions."""
    try:
        info = path.stat(follow_symlinks=False)
        if getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            return 0
        if stat.S_ISREG(info.st_mode):
            return info.st_size
        if stat.S_ISDIR(info.st_mode):
            with os.scandir(path) as entries:
                return sum(size_of(entry) for entry in entries)
    except FileNotFoundError:
        pass  # A concurrent build may replace a file mid-scan.
    return 0


def human(n):
    for unit in ("B", "KiB", "MiB", "GiB"):
        if n < 1024 or unit == "GiB":
            return f"{n:,} B" if unit == "B" else f"{n:,.2f} {unit}"
        n /= 1024


def safe_remove(path, parent, *, worktrees=None):
    """Delete an explicitly managed leaf; never remove source or a worktree."""
    path = within(path, parent)
    if not path.exists():
        return
    if parent.resolve() != parent.absolute():
        raise DevError(f"Unsafe cleanup root: {parent}")
    for worktree in (protected_worktrees() if worktrees is None else worktrees):
        if worktree == path or worktree.is_relative_to(path) or path.is_relative_to(worktree):
            raise DevError(f"Registered Git worktree protected: {worktree}")
    if path.is_dir():
        for directory, dirs, files in os.walk(path, followlinks=False):
            if ".git" in dirs or ".git" in files:
                raise DevError(f"Nested Git repository protected: {directory}")
            for name in dirs + files:
                child = Path(directory) / name
                if child.is_symlink() or child.resolve() != child:
                    raise DevError(f"Redirected child protected: {child}")
        shutil.rmtree(path)
    elif path.is_file():
        path.unlink()


@contextmanager
def lock():
    """One OS-owned repository mutation lock, automatically released on exit."""
    state = managed(".cp3dev")
    state.mkdir(parents=True, exist_ok=True)
    file = (state / "operation.lock").open("a+b")
    try:
        if os.name == "nt":
            import msvcrt
            file.seek(0, os.SEEK_END)
            if file.tell() == 0:
                file.write(b"\0")
                file.flush()
            file.seek(0)
            try:
                msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError as exc:
                raise DevError("Another cp3dev operation is running; retry when it finishes.") from exc
        else:
            import fcntl
            try:
                fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except OSError as exc:
                raise DevError("Another cp3dev operation is running; retry when it finishes.") from exc
        yield
    finally:
        file.close()
