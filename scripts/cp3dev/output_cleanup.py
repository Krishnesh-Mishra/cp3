"""Discovery and guarded deletion of generated test outputs."""

import os
from pathlib import Path

from cp3dev import workspace as w


def test_outputs(root):
    if not root.is_dir():
        return []
    found = []
    for directory, dirs, files in os.walk(root, followlinks=False):
        if ".git" in dirs or ".git" in files:
            dirs.clear()
            continue
        if os.name == "nt" and hasattr(os.path, "isjunction"):
            dirs[:] = [name for name in dirs if not os.path.isjunction(os.path.join(directory, name))]
        if ".cp3" in dirs:
            dirs.remove(".cp3")
            state = Path(directory) / ".cp3"
            if state.resolve() != state:
                continue
            for child in ("build", "cache", "out"):
                path = state / child
                if path.is_dir() and path.resolve() == path:
                    found.append(path)
    return found


def discard_outputs(paths, root, *, worktrees=None):
    if worktrees is None:
        worktrees = w.protected_worktrees()
    for path in paths:
        w.safe_remove(path, root, worktrees=worktrees)
    for state in {path.parent for path in paths}:
        if state.is_dir() and not any(state.iterdir()):
            state.rmdir()


def clean_tests(apply=False, root=None):
    root = root or w.ROOT / "tests" / "areas"
    paths = test_outputs(root)
    total = sum(w.size_of(path) for path in paths)
    print(f"Generated test outputs: {len(paths)} directories, {w.human(total)}")
    if apply:
        discard_outputs(paths, root)
    return total
