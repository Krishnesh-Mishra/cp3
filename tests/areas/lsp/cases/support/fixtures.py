"""Source text used by the end-to-end LSP intelligence scenario."""

# -----------------------------------------------------------------------------
# Fixtures (ASCII only: byte, UTF-16 and character offsets then coincide).
# -----------------------------------------------------------------------------

MAIN = (
    'import Math from "std/math";\n'
    'import path from "std/path";\n'
    '\n'
    'const s = "x";\n'
    'let n = 1 + 2;\n'
    'function add(a: f64, b: f64): f64 {\n'
    '  return a + b;\n'
    '}\n'
    'const total = add(n, 3);\n'
    'const m = Math.abs(-1);\n'
    'const p = path.join("a", "b");\n'
    'const text = "hello";\n'
    'const up = text.toUpperCase();\n'
)

UTIL = (
    'export function combine(a: string, b: string): string {\n'
    '  return a + b;\n'
    '}\n'
)

IMPORT_MAIN = (
    'import { combine } from "./intel_util.cp3";\n'
    '\n'
    'const joined = combine("a", "b");\n'
)

# The probe lines are deliberately unfinished: completion is requested right
# after the dot. These are namespace/value checks; contextual server callbacks
# below use isolated files so one incomplete expression cannot corrupt another.
MEMBER = (
    'import Math from "std/math";\n'
    'import path from "std/path";\n'
    '\n'
    'const text = "hello";\n'
    'const probeMath = Math.\n'
    'const probePath = path.\n'
    'const probeText = text.\n'
)

CONCURRENCY_MEMBER = (
    'import { parallel, syncParallel, WorkerPool, PoolThread, WorkerRequest } from "std/concurrency";\n'
    'const probeAsync = parallel.isIdle([1, 2]);\n'
    'const probeSync = syncParallel.run(() => 42);\n'
    'interface Job { task: f64; result: f64; broadcast: string; event: f64; }\n'
    'const jobs = new WorkerPool((slot: PoolThread<Job>) => {\n'
    '    slot.onTask((data) => data);\n'
    '    const probeSlot = slot.id;\n'
    '});\n'
    'const probePool = jobs.info;\n'
    'const probeStatus = jobs.info.active;\n'
    'interface Query { request: f64; response: f64; }\n'
    'function answer(req: WorkerRequest<Query>) { const probeReply = req.settled; }\n'
)

OBJECT_MEMBER = "const Obj = { name: 'Rahul' };\nObj.\n"
OBJECT_PARTIAL_MEMBER = "const Obj = { name: 'Rahul' };\nObj.na\n"
OBJECT_SHADOW = "const Object = { name: 'Rahul' };\nconst label = Object.name;\n"
RESERVED_IDENTIFIER = "const const = 1;\n"
ASSIGNMENT_DIAGNOSTICS = (
    'const Obj = { name: "Rahul" };\n'
    'Obj.name = "Asha";\n'
    'Obj.name = 123;\n'
    'Obj = { name: "Other" };\n'
)
NETWORK_SERVER_MEMBER = (
    'import { createServer } from "std/network";\n'
    'const app = createServer();\n'
    'app.\n'
)
NETWORK_REQUEST_MEMBER = (
    'import { createServer } from "std/network";\n'
    'const app = createServer();\n'
    'app.post("/request", (req, res) => {\n'
    '  req.\n'
    '});\n'
)
NETWORK_RESPONSE_MEMBER = (
    'import { createServer } from "std/network";\n'
    'const app = createServer();\n'
    'app.get("/response", (req, res) => {\n'
    '  res.\n'
    '});\n'
)

BROKEN_DOT = 'const x = .\n'
BROKEN_STRING = 'const s = "abc\n'
STDLIB_PARTIAL = 'consol\n'
STDLIB_TYPE_PARTIAL = 'const x: Buf = 1;\n'
CONSOLE_EVENT_STRING = (
    'import console from "std/console";\n'
    'console.on("keyp", (key) => { console.log(key); });\n'
)
EMITTER_STRING_ARGUMENT = (
    'const ev = new EventEmitter();\n'
    'ev.emit(Strin);\n'
)
EMITTER_MEMBER = (
    'const ev = new EventEmitter();\n'
    'ev.\n'
)
CALLBACK_DIAGNOSTICS = (
    'import console from "std/console";\n'
    'const ev = new EventEmitter<string>();\n'
    'console.on("keypress", (key, aa) => { console.log(key); });\n'
)
IMPORT_SPEC = 'import Math from "std/'
LOCAL_SPEC = 'import x from "./'

# The reported screenshot: a small file whose cursor sits in an EXPRESSION
# position inside a function body. The completion must offer the names in
# scope (the locals `a` and `b`, the imported `console`) and only the
# keywords that can legally appear there.
SCOPE = (
    'import console from "std/console";\n'
    '\n'
    'function main(): undefined {\n'
    '  const a = 1;\n'
    '  const b = a + 1;\n'
    '  console.log();\n'
    '}\n'
)

# The same file with a `try` block: inside it `catch` and `finally` belong.
TRY_BLOCK = (
    'function main(): undefined {\n'
    '  try {\n'
    '    \n'
    '  } catch (e) {\n'
    '  }\n'
    '}\n'
)

# The same file without a `try` block: `catch` and `finally` cannot appear.
NO_TRY = (
    'function main(): undefined {\n'
    '  \n'
    '}\n'
)

PARTIAL_STATEMENT = (
    'function main(): undefined {\n'
    '  re\n'
    '}\n'
)

# A class body: the member modifiers belong there, the statement keywords do
# not.
CLASS_BODY = (
    'class Counter {\n'
    '  \n'
    '}\n'
)

# A parameter list: only `ref` may start there.
PARAM_LIST = (
    'function add(a: f64, b: f64): f64 {\n'
    '  return a + b;\n'
    '}\n'
)

# A type position: only the names that name a type belong there.
TYPE_POS = (
    'class Counter {\n'
    '  count: f64 = 0;\n'
    '}\n'
    '\n'
    'interface Shape {\n'
    '}\n'
    '\n'
    'function use(c: ): undefined {\n'
    '}\n'
)

# A nested block: the inner local is closer to the cursor than the outer one.
NESTED = (
    'function main(): undefined {\n'
    '  const outer = 1;\n'
    '  if (true) {\n'
    '    const inner = 2;\n'
    '    \n'
    '  }\n'
    '}\n'
)

# CRLF line endings, trailing spaces, uneven indentation, extra blank lines.
MESSY = (
    'import Math from "std/math";\r\n'
    '\r\n'
    'function f(n: f64): f64 {\r\n'
    '     return n + 1;   \r\n'
    '}\r\n'
    '\r\n'
    '\r\n'
    'const x = f(1);\r\n'
    '\r\n'
)

# A documented program: a JSDoc-style block comment above a function, a `///`
# line comment above another one, and a documented class with a documented
# method.
DOCUMENTED = (
    'import console from "std/console";\n'
    '\n'
    '/**\n'
    ' * Adds two numbers.\n'
    ' * @param a The first number.\n'
    ' * @param b The second number.\n'
    ' * @returns The sum of a and b.\n'
    ' */\n'
    'function add(a: f64, b: f64): f64 {\n'
    '  return a + b;\n'
    '}\n'
    '\n'
    '/// Greets the world.\n'
    'function greet(): string {\n'
    '  return "hello";\n'
    '}\n'
    '\n'
    '/// A greeter.\n'
    'class Greeter {\n'
    '  /// Greets the given name.\n'
    '  speak(name: string): string {\n'
    '    return "hi " + name;\n'
    '  }\n'
    '}\n'
    '\n'
    'const total = add(1, 2);\n'
    'console.log(total);\n'
    'console.log(greet());\n'
)

# The same program without a single doc comment: a doc comment must never
# change what a program does.
UNDOCUMENTED = (
    'import console from "std/console";\n'
    '\n'
    'function add(a: f64, b: f64): f64 {\n'
    '  return a + b;\n'
    '}\n'
    '\n'
    'function greet(): string {\n'
    '  return "hello";\n'
    '}\n'
    '\n'
    'class Greeter {\n'
    '  speak(name: string): string {\n'
    '    return "hi " + name;\n'
    '  }\n'
    '}\n'
    '\n'
    'const total = add(1, 2);\n'
    'console.log(total);\n'
    'console.log(greet());\n'
)

# The std surfaces whose members must all carry documentation.
DOC_STD = (
    'import console from "std/console";\n'
    'import Math from "std/math";\n'
    'import path from "std/path";\n'
    '\n'
    'const probeConsole = console.log("probe");\n'
    'const probeMath = Math.abs(0);\n'
    'const probePath = path.join("a", "b");\n'
    'const useConsole = console.log("x");\n'
    'const useMath = Math.abs(-1);\n'
)
