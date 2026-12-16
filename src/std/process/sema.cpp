// =============================================================================
// src/std/process/sema.cpp - `std/process` member typing.
//
// OWNERSHIP: the std/process family (src/std/process/**). Moved here from
// src/sema/src/checks/std_check.cpp (D72 stage 2); that core unit keeps the
// namespace dispatch (stdNamespaceMember) and forwards here, so the rest of
// sema never needs to change for this family.
//
// The typed surface is the documented set (STDLIB docs §04, process section):
// kProcessRows/kSpawnHandleRows/kStdioStreamRows/kStdinStreamRows below.
// `exec`/`spawn` resolve to the `$process:ExecResult` /
// `$process:SpawnHandle` marker shapes below, which codegen
// (src/std/process/codegen.cpp) recognises by name. The shapes are
// CLOSED: the docs pin them as interfaces with exactly these fields, so
// `result.stdout` types as the string it is (an ambient field would silently
// compare unequal and could not take `.length`; see member_check.cpp) and an
// undocumented member is CP3305 with the documented names as candidates.
//
// `process.env` is `Map<string, string>` (docs §04). The collections family
// (src/std/collections/sema.cpp) owns that type's member table, so
// `env.get(missing)` types `string | undefined` - the pinned
// process_env_get_unset equality - and every member lookup flows through the
// shared Map inference (member_check.cpp's Class branch).
// =============================================================================
#include "detail/analyzer.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "cp3/host/std_integer.hpp"
#include "detail/std_tables.hpp"

namespace cp3 {

namespace {

const char* const kExecResult = "$process:ExecResult";
const char* const kSpawnHandle = "$process:SpawnHandle";
const char* const kMemoryUsage = "$process:MemoryUsage";
const char* const kStdioStream = "$process:StdioStream";
const char* const kStdinStream = "$process:StdinStream";

/// The documented lifecycle events of `process.on` (ledger L). A finite API
/// contract like console's event list, so completion/codegen share one list.
const char* const kProcessEvents[] = {"SIGINT", "SIGTERM", "exit",
                                      "unhandledRejection"};

/// `(p0, p1, ...) => void` with permissive parameters: the documented event
/// listener shapes share one grammar and the parameters are typed
/// contextually by codegen (the runtime callable's declared types).
Type callbackOf(std::size_t arity) {
    return Type::function(std::vector<Type>(arity, ambient()), Type::voidType());
}

/// The nominal std/buffer `Buffer` class (the fs family's spelling: the
/// string|Buffer writes thread through this one nominal type).
Type processBufferType() { return Type::named(TypeKind::Class, "Buffer"); }

/// `string | Buffer` - the `write` payloads of the stdio streams and the
/// spawn handle both accept text or raw bytes (fs.writeFile precedent);
/// codegen emits the argument as-is and the C++ overload set picks.
Type processStringOrBuffer() {
    return Type::unionOf({Type::string(), processBufferType()});
}

// The documented members of the `process` namespace
// (docs/standard-library/04-imported-std-modules.md, process section).
const DocRow kProcessRows[] = {
    {"argv", "argv: string[]",
     "The command-line arguments the program was started with."},
    {"env", "env: Map<string, string>",
     "The environment variables of the process, as a `Map` of names to "
     "values."},
    {"exit", "exit(code: i32): void",
     "Ends the program with the exit code `code`."},
    {"exec",
     "exec(cmd: string, args: string[], options?: { env?: Map<string, string>, cwd?: string, timeout?: number, signal?: AbortSignal }): Promise<ExecResult>",
     "Runs `cmd` with `args` and resolves once the process has finished, with "
     "its `ExecResult`.\n\n"
     "A non-zero exit code does not reject the promise - check "
     "`result.exitCode` yourself. A rejection is reserved for a command that "
     "cannot be launched at all. `options` (an object literal) may carry "
     "`env` (a `Map<string, string>` overlay on `process.env`; an "
     "empty-string value deletes the variable), `cwd` (the child's working "
     "directory), `timeout` (milliseconds; on expiry the child's tree is "
     "killed and exec still resolves with the captured output) and "
     "`signal` (an `AbortSignal`; already aborted rejects, a later abort "
     "kills the tree)."},
    {"spawn",
     "spawn(cmd: string, args: string[], options?: { env?: Map<string, string>, cwd?: string, timeout?: number, signal?: AbortSignal }): SpawnHandle",
     "Runs `cmd` with `args` and returns a live `SpawnHandle` right away, so "
     "the output can be consumed as it arrives. `options` takes the same "
     "`env` / `cwd` / `timeout` / `signal` fields as `exec` (an invalid "
     "`cwd` or an already-aborted `signal` throws synchronously)."},
    {"cwd", "cwd(): string",
     "The current working directory of the process."},
    {"chdir", "chdir(path: string): void",
     "Changes the current working directory to `path`. Throws an ordinary "
     "catchable error when the directory cannot be entered."},
    {"pid", "pid: u32",
     "The process id of the current process."},
    {"ppid", "ppid: u32",
     "The process id of the parent process."},
    {"uptime", "uptime(): f64",
     "How many seconds the process has been running (monotonic)."},
    {"memoryUsage", "memoryUsage(): MemoryUsage",
     "Returns the resident-set size of the process. The `heapTotal`, "
     "`heapUsed`, `external` and `arrayBuffers` fields keep the Node result "
     "shape but are always `0` because cp3 has no managed heap."},
    {"hrtime", "hrtime(): [number, number]",
     "Returns `[seconds, nanoseconds]` since an unspecified monotonic origin. "
     "Subtract two results to measure an interval."},
    {"platform", "platform: string",
     "The OS platform: `\"win32\"`, `\"darwin\"` or `\"linux\"`."},
    {"arch", "arch: string",
     "The CPU architecture: `\"x64\"` or `\"arm64\"`."},
    {"version", "version: string", "The CP3 runtime version string."},
    {"exitCode", "exitCode: i32",
     "The stored process exit code (default `0`). Assigning it does not exit."},
    {"nextTick", "nextTick(callback: () => void): void",
     "Queues `callback` on the next-tick queue: it runs before timers and "
     "promise continuations, in FIFO order."},
     {"stdout", "stdout: StdioStream",
      "A writable stream for the process standard output; `.write(s)` emits "
      "`s` (text or raw `Buffer` bytes) with no newline, then flushes. "
      "`.writev(buffers)` writes several `Buffer`s with one flush, and "
      "`flush()` flushes on demand. "
      "`.isTTY` / `.columns` / `.rows` describe the terminal (0 when not a "
      "TTY)."},
     {"stderr", "stderr: StdioStream",
      "A writable stream for the process standard error; `.write(s)` emits "
      "`s` (text or raw `Buffer` bytes) with no newline, then flushes. "
      "`.writev(buffers)` writes several `Buffer`s with one flush, and "
      "`flush()` flushes on demand. "
      "`.isTTY` / `.columns` / `.rows` describe the terminal (0 when not a "
      "TTY)."},
     {"on",
      "on(event: \"SIGINT\" | \"SIGTERM\" | \"exit\" | \"unhandledRejection\", "
      "listener: (value: string) => void): void",
      "Registers a lifecycle listener: `\"SIGINT\"` / `\"SIGTERM\"` deliver "
      "the signal name, `\"exit\"` delivers the exit code, "
      "`\"unhandledRejection\"` delivers the rejection reason text. "
      "Listeners are synchronous and run in registration order."},
     {"onShutdown", "onShutdown(listener: (code: i32) => void): void",
      "Registers a graceful-exit hook (sugar for `on(\"exit\", ...)`): it "
      "runs once, in registration order, before the process ends - on "
      "`process.exit`, on a SIGINT/SIGTERM, or on normal drain."},
     {"stdin", "stdin: StdinStream",
      "The process standard input: `.readAll()` resolves with every byte to "
      "EOF, `.readLines()` with every line to EOF, `.readLine()` with the "
      "next line (`\"\"` on EOF), and `.on(\"line\" | \"close\", ...)` "
      "observes lines as they arrive. "
      "`.read()` / `.readInto(buffer)` read raw bytes, and "
      "`.setRawMode(enabled)` toggles raw terminal mode."},
};

// The documented fields of an `ExecResult` value.
const DocRow kExecResultRows[] = {
    {"stdout", "stdout: string", "Everything the command wrote to stdout."},
    {"stderr", "stderr: string", "Everything the command wrote to stderr."},
    {"exitCode", "exitCode: i32", "The exit code the command finished with."},
};

// The documented members of a `SpawnHandle` value.
const DocRow kSpawnHandleRows[] = {
    {"on", "on(event: \"data\" | \"stderr\" | \"exit\", listener: (value: string) => void): void",
     "Registers a listener for the `\"data\"` (stdout chunks), `\"stderr\"` "
     "(stderr chunks) or `\"exit\"` (the exit code) event."},
    {"write", "write(input: string | Buffer): void",
     "Writes `input` (text or raw bytes) to the child's stdin. A no-op "
     "after `closeStdin()` or once the child has exited."},
    {"closeStdin", "closeStdin(): void",
     "Closes this end of the child's stdin, so a child reading stdin sees "
     "EOF. Idempotent; later writes are no-ops."},
    {"wait", "wait(): Promise<i32>",
     "Resolves with the child's exit code - immediately when the child has "
     "already exited. Every `wait()` call resolves with the same code."},
    {"kill", "kill(options?: { tree: boolean }): void",
     "Ends the child process. `{ tree: true }` terminates the whole "
     "descendant tree."},
};

// The documented members of a `process.stdout` / `process.stderr` value.
const DocRow kStdioStreamRows[] = {
    {"write", "write(data: string | Buffer): void",
     "Writes `data` with no newline, then flushes. A `Buffer`'s raw bytes "
     "are written as-is."},
    {"writev", "writev(buffers: Buffer[]): void",
     "Writes every buffer in order with a single flush at the end. An "
     "empty array is a no-op."},
    {"flush", "flush(): void", "Flushes the underlying stream."},
    {"isTTY", "isTTY: boolean",
     "Whether this stream is attached to a terminal."},
    {"columns", "columns: number",
     "The terminal width in columns (0 when not a TTY)."},
    {"rows", "rows: number", "The terminal height in rows (0 when not a TTY)."},
};

// The documented members of a `process.stdin` value (ledger L).
const DocRow kStdinStreamRows[] = {
    {"readAll", "readAll(): Promise<string>",
     "Resolves with every byte of stdin read to EOF (never rejects; EOF is "
     "the normal end)."},
    {"readLines", "readLines(): Promise<string[]>",
     "Resolves with every line of stdin read to EOF, terminators removed "
     "(`\\r\\n` counts as one terminator)."},
    {"readLine", "readLine(): Promise<string>",
     "Resolves with the next line of stdin, terminator removed; `\"\"` on "
     "EOF. Successive calls never lose bytes."},
    {"read", "read(): Promise<Buffer>",
     "Resolves with the next chunk of raw bytes; an empty `Buffer` at EOF. "
     "Successive calls never lose bytes. Raw reads use their own cursor - "
     "do not mix them with the line reads in one program."},
    {"readInto", "readInto(buffer: Buffer): Promise<number>",
     "Copies up to `buffer.length` bytes into `buffer` at offset 0 and "
     "resolves with the byte count (0 at EOF, and 0 immediately for a "
     "zero-length buffer)."},
    {"setRawMode", "setRawMode(enabled: boolean): void",
     "Switches the terminal on stdin to raw mode (no canonical line input, "
     "no echo), or restores the saved mode when `enabled` is falsy. A no-op "
     "when stdin is not a TTY."},
    {"on",
     "on(event: \"line\" | \"close\", listener: (value: string) => void): void",
     "Observes every completed line (`\"line\"`) or stdin EOF (`\"close\"`, "
     "once, with `\"\"`). A tap: it never consumes a line a pending "
     "`readLine` also sees."},
    {"close", "close(): void",
     "Stops accepting new stdin reads; already-pending reads settle normally."},
};

// The documented fields of a `memoryUsage()` value.
const DocRow kMemoryUsageRows[] = {
    {"rss", "rss: u64", "The resident set size of the process in bytes."},
    {"heapTotal", "heapTotal: u64", "Always `0`: cp3 has no managed heap."},
    {"heapUsed", "heapUsed: u64", "Always `0`: cp3 has no managed heap."},
    {"external", "external: u64", "Always `0`: not tracked by cp3."},
    {"arrayBuffers", "arrayBuffers: u64", "Always `0`: not tracked by cp3."},
};

}  // namespace

Type Analyzer::processObjectType(const std::string& name) {
    std::vector<Field> fields;
    if (name == kExecResult) {
        fields.push_back(Field{"stdout", Type::string(), false});
        fields.push_back(Field{"stderr", Type::string(), false});
        fields.push_back(Field{
            "exitCode",
            stdIntegerType(StdIntegerKind::ExitCode),
            false});
    } else if (name == kSpawnHandle) {
        // The three documented events ("data"/"stderr"/"exit") are call-site
        // arguments of `on`, so the field is the listener-taking method.
        fields.push_back(Field{"on",
                               Type::function({Type::string(), callbackOf(1)},
                                              Type::voidType()),
                               false});
        fields.push_back(Field{"write",
                               Type::function({processStringOrBuffer()},
                                              Type::voidType()),
                               false});
        fields.push_back(
            Field{"closeStdin", Type::function({}, Type::voidType()), false});
        fields.push_back(Field{"wait",
                               Type::function(
                                   {},
                                   promiseOf(stdIntegerType(
                                       StdIntegerKind::ExitCode))),
                               false});
        // `kill()` / `kill(options?)`: the trailing options object stays
        // ambient (its `tree` field is read by codegen from the literal).
        fields.push_back(Field{
            "kill",
            withOptionalTail(Type::function({ambient()}, Type::voidType())),
            false});
    } else if (name == kMemoryUsage) {
        const Type bytes =
            stdIntegerType(StdIntegerKind::FileSize);
        fields.push_back(Field{"rss", bytes, false});
        fields.push_back(Field{"heapTotal", bytes, false});
        fields.push_back(Field{"heapUsed", bytes, false});
        fields.push_back(Field{"external", bytes, false});
        fields.push_back(Field{"arrayBuffers", bytes, false});
    } else if (name == kStdioStream) {
        fields.push_back(Field{"write",
                               Type::function({processStringOrBuffer()},
                                              Type::voidType()),
                               false});
        fields.push_back(Field{"writev",
                               Type::function(
                                   {Type::array(processBufferType())},
                                   Type::voidType()),
                               false});
        fields.push_back(
            Field{"flush", Type::function({}, Type::voidType()), false});
        fields.push_back(Field{"isTTY", Type::boolean(), false});
        fields.push_back(Field{"columns", Type::f64(), false});
        fields.push_back(Field{"rows", Type::f64(), false});
    } else if (name == kStdinStream) {
        fields.push_back(Field{"readAll",
                               Type::function({}, promiseOf(Type::string())),
                               false});
        fields.push_back(
            Field{"readLines",
                  Type::function({}, promiseOf(Type::array(Type::string()))),
                  false});
        fields.push_back(Field{"readLine",
                               Type::function({}, promiseOf(Type::string())),
                               false});
        fields.push_back(Field{"read",
                               Type::function({}, promiseOf(processBufferType())),
                               false});
        fields.push_back(Field{"readInto",
                               Type::function({processBufferType()},
                                              promiseOf(Type::f64())),
                               false});
        fields.push_back(Field{"setRawMode",
                               Type::function({Type::boolean()}, Type::voidType()),
                               false});
        fields.push_back(Field{"on",
                               Type::function({Type::string(), callbackOf(1)},
                                              Type::voidType()),
                               false});
        fields.push_back(Field{"close", Type::function({}, Type::voidType()), false});
    } else {
        return Type::unknown();
    }
    Type object = makeObjectType(std::move(fields), false, false, {});
    // makeObjectType keys the shape by its structural label, while codegen
    // (src/std/process/codegen.cpp) recognises these markers by NAME and
    // memberOfProbe's shapeOf looks up by name, so the marker name needs the
    // same shape registered under it (the fields are identical).
    const auto label = shapes_.find(object.name);
    if (label != shapes_.end()) {
        Shape shape = label->second;
        object.name = name;
        shapes_[name] = std::move(shape);
    }
    return object;
}

std::optional<Type> Analyzer::processMember(const std::string& prop) {
    if (prop == "exit") {
        return Type::function(
            {stdIntegerType(StdIntegerKind::ExitCode)},
            Type::voidType());
    }
    if (prop == "argv") return Type::array(Type::string());
    if (prop == "exec") {
        // Buffered: resolves once with the full result. A rejection is
        // reserved for a command that cannot be launched at all (docs §04);
        // the exit code is a field, never a rejection. The trailing options
        // object (env/cwd/timeout/signal) stays ambient - codegen reads its
        // fields from the literal (the fs `cp` precedent) - and is optional
        // (`withOptionalTail`), so the two-argument form keeps working.
        return withOptionalTail(Type::function(
            {Type::string(), Type::array(Type::string()), ambient()},
            promiseOf(processObjectType(kExecResult))));
    }
    if (prop == "spawn") {
        return withOptionalTail(Type::function(
            {Type::string(), Type::array(Type::string()), ambient()},
            processObjectType(kSpawnHandle)));
    }
    if (prop == "env") {
        // docs §04 pins `Map<string, string>`; the collections family (D44)
        // owns the type and its members, so this is just the nominal `Map`
        // instance (the swap point recorded before the merge, now closed).
        Type env(TypeKind::Class, "Map");
        env.parts.push_back(Type::string());
        env.parts.push_back(Type::string());
        return env;
    }
    if (prop == "cwd") return Type::function({}, Type::string());
    if (prop == "chdir")
        return Type::function({Type::string()}, Type::voidType());
    if (prop == "pid") {
        return stdIntegerType(StdIntegerKind::Pid);
    }
    if (prop == "ppid") {
        return stdIntegerType(StdIntegerKind::Pid);
    }
    if (prop == "uptime") return Type::function({}, Type::f64());
    if (prop == "memoryUsage") {
        return Type::function({}, processObjectType(kMemoryUsage));
    }
    if (prop == "hrtime") {
        // v0.3.0 §6.2: `hrtime()` is `[i64, i64]` in native mode (seconds,
        // nanoseconds), `number` in TypeScript mode.
        const Type i64 = Type::native("i64");
        const Type t = makeObjectType({}, false, true, {i64, i64});
        return Type::function({}, t);
    }
    if (prop == "nextTick") {
        return Type::function(
            {Type::function({}, Type::voidType())}, Type::voidType());
    }
    if (prop == "platform" || prop == "arch" || prop == "version") {
        return Type::string();
    }
    if (prop == "exitCode") {
        return stdIntegerType(StdIntegerKind::ExitCode);
    }
    if (prop == "stdout" || prop == "stderr") {
        return processObjectType(kStdioStream);
    }
    if (prop == "on") {
        // The event name is a finite contract (kProcessEvents); the listener
        // stays permissive (payload or nullary, like the spawn listener).
        return Type::function({Type::string(), callbackOf(1)}, Type::voidType());
    }
    if (prop == "onShutdown") {
        return Type::function({callbackOf(1)}, Type::voidType());
    }
    if (prop == "stdin") {
        return processObjectType(kStdinStream);
    }
    return std::nullopt;
}

std::vector<std::string> processMemberNames() {
    return {"exit", "argv", "exec", "spawn", "env",
            "cwd",  "chdir", "pid",  "ppid",  "uptime", "memoryUsage", "hrtime",
            "stdout", "stderr", "nextTick", "platform", "arch", "version",
            "exitCode", "on", "onShutdown", "stdin"};
}

std::vector<std::string> processMemberArgumentValues(const std::string& prop,
                                                       std::size_t argumentIndex) {
    if (argumentIndex == 0 && prop == "on") {
        return {"SIGINT", "SIGTERM", "exit", "unhandledRejection"};
    }
    return {};
}

StdMemberDoc processMemberDoc(const std::string& prop) {
    return memberDoc(kProcessRows, prop);
}

StdMemberDoc processExecResultDoc(const std::string& prop) {
    return memberDoc(kExecResultRows, prop);
}

StdMemberDoc processSpawnHandleDoc(const std::string& prop) {
    return memberDoc(kSpawnHandleRows, prop);
}

StdMemberDoc processMemoryUsageDoc(const std::string& prop) {
    return memberDoc(kMemoryUsageRows, prop);
}

StdMemberDoc processStdinStreamDoc(const std::string& prop) {
    return memberDoc(kStdinStreamRows, prop);
}

// The stdin/stdio doc fns are defined here (the SpawnHandle pattern) and
// declared in detail/analyzer.h, but not yet dispatched in
// src/sema/src/checks/type/std_check.cpp (stdInstanceMemberDoc has no
// $process:StdinStream/$process:StdioStream arm) - that dispatch is outside
// this family's files, so the rows ride along as the family's own record
// until the lead adds the dispatch.
StdMemberDoc processStdioStreamDoc(const std::string& prop) {
    return memberDoc(kStdioStreamRows, prop);
}

std::vector<std::string> processExecResultMemberNames() {
    return docRowNames(kExecResultRows);
}

std::vector<std::string> processSpawnHandleMemberNames() {
    return docRowNames(kSpawnHandleRows);
}

std::vector<std::string> processMemoryUsageMemberNames() {
    return docRowNames(kMemoryUsageRows);
}

std::vector<std::string> processStdinStreamMemberNames() {
    return docRowNames(kStdinStreamRows);
}

std::vector<std::string> processStdioStreamMemberNames() {
    return docRowNames(kStdioStreamRows);
}

}  // namespace cp3
