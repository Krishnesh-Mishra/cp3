#!/usr/bin/env python3
"""Benchmark task registry (split from run_suite.py).

Adding a new benchmark is now: 1) create `cases/<category>/<task>/`
with per-language folders, 2) add one line to the matching category list
below. `run_suite.py` never needs to be edited, so concurrent agents
adding tasks cannot damage the main runner.

Categories mirror the folder layout under `cases/`:
    compute  -> cpu/math/string/loop kernels
    memory   -> allocation-heavy DSA (trees, graphs, lists, caches)
    network  -> HTTP server rows
    stdlib   -> one-row-per-stdlib-module probes
"""
from __future__ import annotations

from pathlib import Path

HERE = Path(__file__).resolve().parent
BENCHMARKS = HERE.parent
CASES = BENCHMARKS / "cases"

SERVER_TASKS = ["health-server", "health-server-multi",
                "json-post-route", "keepalive-connections", "large-response",
                "static-files", "websocket-echo", "latency-rss"]

COMPUTE_TASKS = [
    # compute (existing)
    "compute-single", "compute-single-int", "compute-multi",
    "hello-world", "dev-reload", "giant-repo-dev-reload", "string-churn", "sha256-churn", "buffer-copy",
    "typed-array-sum", "math-kernel", "word-frequency", "object-churn",
    "array-growth", "sparse-array-growth", "small-array-churn", "closure-capture", "interface-dispatch",
    "generics-mono", "json-roundtrip", "async-fanout", "env-injection",
    "file-roundtrip", "path-join", "date-format", "os-probe",
    "binary-trees", "borrow-chain", "map-churn", "small-map-churn", "ordered-map-churn",
    "set-growth", "ordered-set-churn", "utf8-text", "regex-scan", "string-switch",
    "json-parse-large", "deep-recursion", "exception-cost", "file-big", "substring-length", "substring-search",
    # memory/DSA (new, added in small commits; runner skips when dir absent)
    "tree-walk", "graph-bfs", "strlist", "lru", "interp", "blur",
    "calc", "particles", "push", "records", "scene", "sexp",
    "respond", "sum-array", "array-sort", "array-parallel-sort", "linked-list",
    "bst-ops", "avl-tree", "trie", "graph-adj-list", "union-find-objects", "skip-list", "parent-tree",
    "sort-comparator", "ast-interp", "map-filter-reduce", "iterators-generators", "megamorphic-calls",
    "callback-emitter", "sort-big", "binary-search-heap", "graph-big-traversal", "sieve",
    "matrix", "dp-algorithms", "backtracking", "hash-string-int",
    "nbody", "spectral-norm", "fannkuch-redux", "mandelbrot", "fasta",
    "k-nucleotide", "reverse-complement", "regex-redux",
    "strings-ops", "string-builder", "parse-numbers", "char-iteration",
    "kmp-search", "base64-hex", "unicode-upper", "template-format",
]
ALL_TASKS = SERVER_TASKS + COMPUTE_TASKS

CATEGORIES: dict[str, str] = {
    # network
    "health-server": "network", "health-server-multi": "network",
    "json-post-route": "network", "keepalive-connections": "network",
    "large-response": "network", "static-files": "network",
    "websocket-echo": "network", "latency-rss": "network",
    # compute (pure cpu / loops / dispatch)
    **{t: "compute" for t in [
        "compute-single", "compute-single-int", "compute-multi",
        "hello-world", "dev-reload", "giant-repo-dev-reload", "closure-capture", "interface-dispatch",
        "generics-mono", "async-fanout", "deep-recursion", "exception-cost",
        "sort-comparator", "map-filter-reduce", "iterators-generators", "megamorphic-calls",
        "callback-emitter", "binary-search-heap", "sieve", "matrix", "dp-algorithms", "backtracking",
        "nbody", "spectral-norm", "fannkuch-redux", "mandelbrot",
        "fasta", "k-nucleotide", "reverse-complement", "regex-redux",
    ]},
    # dsa-array (vectors, buffers, typed arrays)
    **{t: "dsa-array" for t in [
        "array-growth", "sparse-array-growth", "small-array-churn", "buffer-copy", "typed-array-sum", "sum-array", "file-big", "blur",
        "array-sort", "array-parallel-sort", "sort-big",
    ]},
    # dsa-object (objects, trees, scene)
    **{t: "dsa-object" for t in [
        "object-churn", "binary-trees", "borrow-chain", "tree-walk", "scene", "interp", "records", "linked-list",
        "bst-ops", "avl-tree", "parent-tree", "ast-interp",
    ]},
    # dsa-string (string/word scans)
    **{t: "dsa-string" for t in [
        "string-churn", "string-switch", "substring-length", "substring-search", "utf8-text",
        "regex-scan", "word-frequency", "strlist", "sexp", "trie",
        "strings-ops", "string-builder", "parse-numbers", "char-iteration",
        "kmp-search", "base64-hex", "unicode-upper", "template-format",
    ]},
    # dsa-map (hash maps, caches, graphs)
    **{t: "dsa-map" for t in [
        "map-churn", "small-map-churn", "ordered-map-churn", "set-growth", "ordered-set-churn",
        "lru", "graph-bfs", "push", "graph-adj-list", "union-find-objects", "skip-list",
        "graph-big-traversal", "hash-string-int",
    ]},
    # stdlib (one row per stdlib module)
    **{t: "stdlib" for t in [
        "sha256-churn", "math-kernel", "os-probe", "date-format", "env-injection",
        "file-roundtrip", "path-join", "json-roundtrip", "json-parse-large",
        "respond", "calc", "particles",
    ]},
    # memory (allocation-heavy fallback)
    **{t: "memory" for t in [
        "calc", "particles",
    ]},
}

TASK_OMIT_LANGUAGES = {
    "giant-repo-dev-reload": {
        "goose": "goose entry not authored for this task yet",
    },
    "dev-reload": {
        "goose": "goose entry not authored for this task yet",
    },
    # Placeholder goose files exist in these tasks (constant-print stubs or an
    # `import rng` the vendored goose std does not provide), so they are not
    # working benchmark entries yet. Omit them until they are authored for real.
    "blur": {
        "goose": "goose entry not authored for this task yet",
    },
    "sum-array": {
        "goose": "goose entry not authored for this task yet",
    },
    "graph-bfs": {
        "goose": "goose entry not authored for this task yet",
    },
    "push": {
        "goose": "goose entry not authored for this task yet",
    },
    "tree-walk": {
        "goose": "goose entry not authored for this task yet",
    },
    "sexp": {
        "goose": "goose entry not authored for this task yet",
    },
    "strlist": {
        "goose": "goose entry not authored for this task yet",
    },
    "json-roundtrip": {
        "cpp": "no JSON in the C++ standard library; a dependency-free file would vendor a parser",
        "rust": "no JSON in Rust std without a crate; adding serde_json compares dependencies",
    },
    "async-fanout": {
        "cpp": "no timers or event loop in the C++ standard library; a file would hand-roll both",
        "rust": "no timers or executor in Rust std; adding tokio/async-std compares dependencies",
    },
    "sha256-churn": {
        "cpp": "no SHA-256 in the C++ standard library; vendoring a hash implementation compares dependencies",
        "rust": "no SHA-256 in Rust std without a crate; adding sha2 compares dependencies",
    },
    "date-format": {
        "rust": "no timezone-aware date formatting in Rust std without a crate; adding chrono compares dependencies",
    },
    "os-probe": {
        "rust": "no hostname/platform probe in Rust std without libc or a crate; hand-rolling it compares bindings",
    },
    "regex-scan": {
        "rust": "no regex engine in Rust std; adding the regex crate compares dependencies",
    },
    "json-parse-large": {
        "cpp": "no JSON in the C++ standard library; a dependency-free file would vendor a parser",
        "rust": "no JSON in Rust std without a crate; adding serde_json compares dependencies",
    },
    "exception-cost": {
        "rust": "no exceptions in Rust; Result is the returned-value path, not throw/catch",
        "go": "no exceptions in Go; error values are the returned-value path, not throw/catch",
    },
    "interp": {
        "rust": "no virtual dispatch in Rust; enum + match is the idiomatic analogue (kept for cross-language comparison but listed here to match exception-cost)",
        "go": "no inheritance in Go; interface + type-switch is the idiomatic analogue",
        "goose": "goose entry not authored for this task yet",
    },
}

# Expected outputs for fixed-value tasks (verified by oracle.py).
EXPECTED = {
    "compute-single": "131434424",
    "compute-single-int": "131434424",
    "compute-multi": "131434424",
    "hello-world": "Hello, world!",
    "dev-reload": "Hello, world!",
    "giant-repo-dev-reload": "Hello, world!",
    "sexp": "56938\n13287444230854067034",
    "sha256-churn": "218229",
    "buffer-copy": "688024",
    "typed-array-sum": "135618465",
    "math-kernel": "177047762",
    "word-frequency": "37425343",
    "object-churn": "90641269",
    "array-growth": "200000010000000",
    "small-array-churn": "13500004500000",
    "closure-capture": "16666688333331 998521500000",
    "interface-dispatch": "37999986 66000000",
    "generics-mono": "998986007 998986007",
    "json-roundtrip": "664346",
    "async-fanout": "99898",
    "env-injection": "133644",
    "file-roundtrip": "698140",
    "path-join": "425577",
    "date-format": "796897",
    "os-probe": "208981",
    "binary-trees": "1348958",
    "borrow-chain": "12499997500000",
    "string-switch": "17999992",
    "substring-length": "4219996490",
    "substring-search": "1052472546",
    "sparse-array-growth": "15565\n31129595310",
    "map-churn": "942471769",
    "small-map-churn": "174080512000",
    "ordered-map-churn": "150000\n246706973",
    "set-growth": "200000\n19999900000",
    "ordered-set-churn": "10000\n856660265",
    "utf8-text": "78156718",
    "regex-scan": "735703090",
    "json-parse-large": "613781",
    "deep-recursion": "292249866",
    "exception-cost": "446742259 446742259",
    "file-big": "779913",
    "sum-array": "4000000\n15987891712",
    "array-sort": "240000\n25016",
    "array-parallel-sort": "240000\n25016",
    "linked-list": "500000\n922",
    "trie": "264534\n25805",
    "avl-tree": "50000\n33029",
    "union-find-objects": "10779\n856",
    "graph-adj-list": "50000\n57288",
    "bst-ops": "46406\n45716",
    "parent-tree": "32767\n44205",
    "skip-list": "50000\n18096",
    "sieve": "348513\n58728",
    "graph-big-traversal": "200000\n38831",
    "matrix": "128\n12922",
    "megamorphic-calls": "200000\n6693",
    "dp-algorithms": "4\n22759",
    "binary-search-heap": "20000\n28904",
    "sort-comparator": "200000\n54705",
    "map-filter-reduce": "1000000\n39277",
    "ast-interp": "742\n35079",
    "iterators-generators": "742858\n28501",
    "callback-emitter": "20000\n30895",
    "sort-big": "1000000\n22110",
    "backtracking": "14200\n27860",
    "hash-string-int": "181169\n34992",
    "nbody": "5\n56247",
    "spectral-norm": "400\n31062",
    "fannkuch-redux": "51\n1648",
    "mandelbrot": "600\n3284",
    "fasta": "750000\n1919",
    "k-nucleotide": "200000\n32755",
    "reverse-complement": "200000\n41347",
    "regex-redux": "200000\n12364",
    "strings-ops": "20000\n29925",
    "string-builder": "600000\n26015",
    "parse-numbers": "200000\n61894",
    "char-iteration": "1000000\n40484",
    "kmp-search": "4\n48080",
    "base64-hex": "300003\n29759",
    "unicode-upper": "200000\n60754",
    "template-format": "20000\n28308",
    "tree-walk": "16383\n66134180",
    "push": "1000000\n15625\n499758894813\n750050",
    "blur": "256\n7734030",
    "strlist": "100000\n92177148",
    "interp": "24\n914237",
    "calc": "3750\n1250\n580458",
    "particles": "5000\n28315536",
    "records": "100000\n17463411840",
    "scene": "23\n4747",
    "respond": "578079\n3348416444655930007",
    # DSA/memory tasks: expected values filled in per-task commit (oracle.py).
}
CHURN_EXPECTED = {50000: "852167", 300000: "254546"}
CHURN_DEFAULT_ITERATIONS = 50000
CHURN_STRESS_ITERATIONS = 300000
CHURN_SCALE_PRESETS = {"default": CHURN_DEFAULT_ITERATIONS, "stress": CHURN_STRESS_ITERATIONS}
ENV_INJECTION_VARIABLE = "CP3_BENCH_ENV"
ENV_INJECTION_VALUE = "cp3-benchmark-value"


def find_task_dir(task: str) -> Path:
    """Locate <task> under cases/<category>/ or legacy cases/<task>/."""
    cached = find_task_dir.__dict__.get("_cache", {})
    if task in cached:
        return cached[task]
    category = CATEGORIES.get(task)
    candidates = []
    if category:
        candidates.append(CASES / category / task)
    candidates.append(CASES / task)
    for cand in candidates:
        if cand.is_dir():
            cached[task] = cand
            return cand
    found = next((p for p in CASES.rglob(task) if p.is_dir()), None)
    if found is not None:
        cached[task] = found
        return found
    cached[task] = candidates[0]
    return candidates[0]


def category_of(task: str) -> str:
    return CATEGORIES.get(task, "compute")


def task_exists(task: str) -> bool:
    return find_task_dir(task).is_dir()
