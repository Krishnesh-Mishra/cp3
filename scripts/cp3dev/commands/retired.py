"""Narrow cleanup for obsolete CP3 trees outside the managed compiler workspace."""
from cp3dev import workspace as w
from cp3dev.output_cleanup import test_outputs


OLD_BUILDS = (
    ".", "windows-release", "linux-release", "jsdoc-audit", "package-design",
    "windows-runtime-tests", "sr-runtime-tests", "linux-package", "shared-test",
    "workerfix-private", "windows-041-final", "dagcheck/fresh",
    "release040/build/windows-release", "v040/build/windows-release",
    "v040/build/linux-release", "windows-v0.2.6-src/build/windows-package",
)


def cmake_outputs(folder):
    marker = folder / "CMakeCache.txt"
    if not marker.is_file() or "CMAKE_PROJECT_NAME:STATIC=cp3c" not in marker.read_text(errors="replace"):
        return
    for name in ("CMakeFiles", "cmake_install.cmake", ".ninja_log", ".ninja_deps", "build.ninja"):
        yield folder / name
    makefile = folder / "Makefile"
    if makefile.is_file() and makefile.read_bytes().startswith(b"# CMAKE generated"):
        yield makefile
    for pattern in ("lib/libcp3*.a", "bin/cp3c", "bin/cp3c.exe", "bin/*_test.exe",
                    "src/**/CMakeFiles", "src/**/cmake_install.cmake", "src/cli/generated/cp3_docs_data.hpp"):
        yield from folder.glob(pattern)
    for path in (folder / "src").rglob("Makefile"):
        if path.read_bytes().startswith(b"# CMAKE generated"):
            yield path
    if folder.name == "windows-release":
        for pattern in ("bin/cp3c-*.exe", "bin/hintcheck.exe", "migration-*.obj", "migration-*.d"):
            yield from folder.glob(pattern)
    yield marker


def candidates():
    for name in OLD_BUILDS:
        yield from cmake_outputs(w.BUILD if name == "." else w.managed(name))
    for case in ("cache", "plain", "postgres"):
        yield w.managed("tech-empower-041", case, ".bench-build")
    for pattern in ("*.exe", "*.o"):
        yield from w.managed("dagcheck").glob(pattern)
    yield from w.managed("dev").glob("*.o")
    yield w.managed("cli-docs-stage", "bin", "cp3c.exe")
    for path in w.managed("legacy").glob("*/workspaces/package-cli-isolated/*/*/bin/cp3c.exe"):
        yield path
    for root in (w.managed("legacy"), w.managed("dagcheck"), w.managed("cli-docs-stage")):
        yield from test_outputs(root)


def completed_work():
    for receipt in w.managed("benchmarks", "runs").glob("*/cp3dev.json"):
        record = w.read_json(w.within(receipt, w.BUILD))
        if record.get("finished") and record.get("keep_output") is False:
            if "--build-only" not in record.get("arguments", []):
                yield receipt.parent / "work"


def clean_outputs(args, confirm):
    worktrees = w.protected_worktrees()
    paths = completed_work() if args.category == "benchmarks" else candidates()
    plan = {}
    total = 0
    for path in paths:
        if not path.exists():
            continue
        path = w.within(path, w.BUILD)
        if any(p.is_relative_to(path) or path.is_relative_to(p) for p in worktrees):
            raise w.DevError(f"Worktree protected: {path}")
        if path in plan or any(parent in plan for parent in path.parents):
            continue
        size = w.size_of(path)
        print(f"{w.human(size):>12}  {path.relative_to(w.ROOT)}")
        total += size
        plan[path] = size
    print(f"{len(plan)} generated entries, {w.human(total)}", flush=True)
    if not args.apply or not plan or not confirm("Remove these generated entries?", args.yes):
        return 0
    for path in plan:
        w.safe_remove(path, w.BUILD, worktrees=worktrees)
    for parent in sorted({p for path in plan for p in path.parents if w.BUILD in p.parents},
                         key=lambda p: len(p.parts), reverse=True):
        if parent.name in {"legacy", "runs", "benchmarks", "scratch", "compiler"} or "workspaces" in parent.parts and parent.name != ".cp3":
            continue
        if parent.is_dir() and not any(parent.iterdir()):
            parent.rmdir()
    return 0
