// =============================================================================
// src/std/fs/codegen.cpp - `std/fs` lowering.
//
// OWNERSHIP: the std/fs family (src/std/fs/**). The namespace dispatch arms
// live in emit/std/common.cpp (emitBuiltinCall / emitBuiltinMember); everything
// lowers onto cp3/std/fs.hpp:
//
//   fs.<member>(...)        -> ::cp3::runtime::fs::<member>(...)  (the table
//                              below mirrors src/std/fs/sema.cpp 1:1)
//   stat.isDirectory        -> (stat).isDirectory            (FileStats reads,
//   stat.size               -> (stat).size (u64; static_cast<double> only in
//                              a TypeScript project) and the nullary
//                              `isFile()` / `isDirectory()` call form)
//   stat.modifiedAt         -> (stat).modifiedAt            (a std/date value)
//   rs.on("data", (chunk) => ...) -> (rs).on("data", [](Buffer chunk){...})
//   ws.write(chunk)         -> (ws).write(chunk)  (string or Buffer overload)
//   ws.end()                -> (ws).end()
//   chunk.toString()        -> ::cp3::runtime::buffer::toString(chunk)
//   fs.createReadStream     -> ::cp3::runtime::fs::readFileStream (the alias;
//                              createWriteStream likewise rides writeFileStream)
//   fs.cp/rm/glob/readdir   -> the options argument is rebuilt as the
//                              runtime's CpOptions/RmOptions aggregate (or
//                              the glob cwd / readdir withFileTypes bool)
//                              from a literal's fields, or read off a value
//                              shape's fields; unknown keys are ignored
//   fs.constants.F_OK       -> (::cp3::runtime::fs::constants()).F_OK
//   handle.read/write/...   -> (handle).<method>(...) verbatim (promise
//                              methods drive the event loop, like streams)
//   dir.read()/close()      -> (dir).<method>(...) verbatim
//   dirent.name/isFile/...  -> (entry).<field>   statfs.bsize -> (s).bsize
//                              (u64; static_cast<double> in TS projects)
//
// Receivers are recognised by the `$fs:` marker names sema publishes
// (src/std/fs/sema.cpp). The listener lambda is emitted with declared parameter
// types (contextParams), because sema keeps callback parameters permissive;
// its `chunk` is declared in a temporary scope as the nominal `Buffer` class,
// so member calls inside the body lower through the std/buffer unit.
//
// Every async member and every stream use sets needsEventLoop_: promise
// continuations and the stream pump are microtasks, so `main` must drive the
// loop even when the unit has no `await`.
//
// CROSS-FAMILY NOTES (see cp3/std/fs.hpp and the wave report): the round-3
// Buffer seam is closed - chunks are the nominal `Buffer` and every chunk
// member lowers through src/std/buffer/codegen.cpp.
// =============================================================================
#include "detail/generator/generator.h"

#include <cstddef>
#include <string>
#include <vector>

#include "cp3/diag/diagnostic_codes.hpp"
#include "detail/int/builtin_tables.h"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/type_map.h"
#include "cp3/diag/diagnostic_codes.hpp"

namespace cp3 {

using namespace detail;

namespace {

constexpr const char* kFileStats = "$fs:FileStats";
constexpr const char* kReadStream = "$fs:ReadStream";
constexpr const char* kWriteStream = "$fs:WriteStream";
constexpr const char* kFsWatcher = "$fs:FsWatcher";
constexpr const char* kFileHandle = "$fs:FileHandle";
constexpr const char* kDir = "$fs:Dir";
constexpr const char* kDirent = "$fs:Dirent";
constexpr const char* kStatfs = "$fs:Statfs";
constexpr const char* kConstants = "$fs:Constants";

constexpr const char* kRuntimeNs = "::cp3::runtime::fs::";

// The documented member surface (keep in step with src/std/fs/sema.cpp).
// `constants` is deliberately absent: it is a property read
// (`fs.constants.F_OK` -> `fs::constants().F_OK`), lowered in
// emitFsMemberRead, never a call.
const char* const kFsMembers[] = {
    "readFileSync", "writeFileSync", "appendFileSync", "existsSync",
    "mkdirSync",    "readdirSync",   "statSync",       "unlinkSync",
    "renameSync",   "truncateSync",  "utimesSync",     "chmodSync",
    "linkSync",     "symlinkSync",   "readlinkSync",   "realpathSync",
    "mkdtempSync",  "copyFileSync",  "cpSync",         "rmSync",
    "rmdirSync",    "accessSync",    "lstatSync",      "statfsSync",
    "globSync",     "fsyncSync",     "fdatasyncSync",  "openSync",
    "opendirSync",  "readFile",      "writeFile",      "appendFile",
    "mkdir",        "readdir",       "stat",           "unlink",
    "rename",       "truncate",      "utimes",         "chmod",
    "link",         "symlink",       "readlink",       "realpath",
    "mkdtemp",      "copyFile",      "cp",             "rm",
    "rmdir",        "access",        "lstat",          "statfs",
    "glob",         "fsync",         "fdatasync",      "open",
    "opendir",      "readFileStream", "writeFileStream", "createReadStream",
    "createWriteStream", "watch",
};

/// The Promise-valued members: calling one schedules a continuation.
bool isPromiseMember(const std::string& prop) {
    return prop == "readFile" || prop == "writeFile" || prop == "appendFile" ||
           prop == "mkdir" || prop == "readdir" || prop == "stat" ||
           prop == "unlink" || prop == "rename" || prop == "truncate" ||
           prop == "utimes" || prop == "chmod" || prop == "link" ||
           prop == "symlink" || prop == "readlink" || prop == "realpath" ||
           prop == "mkdtemp" || prop == "copyFile" || prop == "cp" ||
           prop == "rm" || prop == "rmdir" || prop == "access" ||
           prop == "lstat" || prop == "statfs" || prop == "glob" ||
           prop == "fsync" || prop == "fdatasync" || prop == "open" ||
           prop == "opendir";
}

/// The stream entry points: the pump/close run through the event loop.
/// `watch` joins them: the uv event is posted as a microtask, so the loop
/// must be driven even when the program has no `await`.
bool isStreamMember(const std::string& prop) {
    return prop == "readFileStream" || prop == "writeFileStream" ||
           prop == "createReadStream" || prop == "createWriteStream" ||
           prop == "watch";
}

/// The sema marker behind a listener's first declared parameter, or Unknown.
Type listenerParamType(const std::string& event) {
    if (event == "data") return Type::named(TypeKind::Class, "Buffer");
    if (event == "error") return Type::string();
    return Type::unknown();
}

/// The documented members of one stream receiver (docs 04 §fs): the
/// `ReadStream` interface carries `on`, the `WriteStream` interface `write`,
/// `end` and `on`. A member outside the table is a member-not-found error
/// (CP3305) with these names as the candidate list - the fs family is closed,
/// so a member that is not documented is a typo, not a missing feature.
std::vector<std::string> streamMemberNames(const std::string& receiver) {
    if (receiver == kReadStream) return {"on"};
    if (receiver == kWriteStream) return {"write", "end", "on"};
    if (receiver == kFsWatcher) return {"close"};
    if (receiver == kFileHandle) {
        return {"read", "write", "readFile", "writeFile", "truncate", "sync",
                "datasync", "stat", "close", "createReadStream",
                "createWriteStream"};
    }
    if (receiver == kDir) return {"read", "close"};
    if (receiver == kDirent) {
        return {"name", "isFile", "isDirectory", "isSymbolicLink"};
    }
    if (receiver == kStatfs) {
        return {"type", "bsize", "blocks", "bfree", "bavail", "files", "ffree"};
    }
    if (receiver == kConstants) {
        return {"F_OK", "R_OK", "W_OK", "X_OK", "O_RDONLY", "O_WRONLY",
                "O_RDWR", "O_CREAT", "O_EXCL", "O_TRUNC", "O_APPEND", "O_SYNC",
                "COPYFILE_EXCL", "COPYFILE_FICLONE", "COPYFILE_FICLONE_FORCE"};
    }
    return {};
}

/// The cp3 name of a stream receiver (the marker names the family uses).
std::string streamReceiverName(const std::string& receiver) {
    if (receiver == kReadStream) return "ReadStream";
    if (receiver == kWriteStream) return "WriteStream";
    if (receiver == kFsWatcher) return "FsWatcher";
    if (receiver == kFileHandle) return "FileHandle";
    if (receiver == kDir) return "Dir";
    if (receiver == kDirent) return "Dirent";
    if (receiver == kStatfs) return "Statfs";
    if (receiver == kConstants) return "FsConstants";
    return receiver;
}

/// The candidate a typo most likely meant: the documented member that shares
/// the longest prefix with the name (the sema ranks the closed namespaces'
/// candidates the same way).
std::string streamMemberSuggestion(const std::string& prop,
                                   const std::vector<std::string>& candidates) {
    std::string best;
    std::size_t bestLen = 0;
    for (const std::string& candidate : candidates) {
        std::size_t common = 0;
        while (common < prop.size() && common < candidate.size() &&
               prop[common] == candidate[common]) {
            ++common;
        }
        if (common > bestLen) {
            bestLen = common;
            best = candidate;
        }
    }
    return bestLen >= 2 ? best : std::string();
}


/// The arity of a function-typed value (-1 when the type is not a function,
/// or not known yet).
int functionArity(const Type& t) {
    if (t.kind != TypeKind::Function || t.parts.empty()) return -1;
    return static_cast<int>(t.parts.size()) - 1;
}

/// The number of parameters a listener takes: an arrow's own parameter list,
/// or the arity of a function-typed value. -1 when it is not known.
int listenerArity(const Expr& listener, const Type& type) {
    if (listener.kind == NodeKind::ArrowFunction) {
        return static_cast<int>(
            static_cast<const ArrowFunction&>(listener).params.size());
    }
    return functionArity(type);
}

/// True when a listener can take the event's payload. A listener with no
/// parameters is fine for every event (the runtime's payload-less overload
/// fires on "data", "error" and "end"); a listener with a parameter must
/// take the payload's type.
bool listenerFits(const Type& listener, const Type& payload) {
    const int arity = functionArity(listener);
    if (arity < 0) return true;          // the shape is not known here
    if (arity == 0) return true;         // the payload-less overload
    if (arity > 1) return false;         // the runtime takes one payload
    if (payload.isUnknown()) return true;
    const Type& first = listener.parts.front();
    if (first.isUnknown() || first.isError()) return true;
    if (first.kind == TypeKind::Object && first.name == "$ambient") return true;
    if (payload.kind == TypeKind::Class || first.kind == TypeKind::Class) {
        return payload.kind == first.kind && payload.name == first.name;
    }
    return payload.kind == first.kind;
}

/// The diagnostic a listener value carries, or "" when it fits the event.
std::string listenerDiagnostic(const Type& listener, const Type& payload,
                               const std::string& event) {
    if (listener.kind != TypeKind::Function && !listener.isUnknown() &&
        !listener.isError()) {
        return "the stream listener must be a function";
    }
    if (!listenerFits(listener, payload)) {
        return "the stream listener does not take the payload of the \"" + event +
               "\" event";
    }
    return std::string();
}

/// The literal property name of an object-literal entry ("" when computed) -
/// the options-object key reader the network/buffer families use.
std::string fsObjectKey(const ObjectProperty& p) {
    if (p.computed || !p.key) return std::string();
    if (p.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*p.key).name;
    }
    if (p.key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*p.key).value;
    }
    if (p.key->kind == NodeKind::NumberLiteral) {
        return static_cast<const NumberLiteral&>(*p.key).raw;
    }
    return std::string();
}

/// The value expression of an object literal's `name` field (nullptr when
/// the literal does not carry it).
const Expr* fsLiteralField(const ObjectLiteral& lit, const char* name) {
    for (const auto& prop : lit.properties) {
        if (!prop || !prop->value) continue;
        if (fsObjectKey(*prop) == name) return prop->value.get();
    }
    return nullptr;
}

}  // namespace

bool Generator::isFsReceiver(const Expr* e) const {
    if (e == nullptr) return false;
    const std::string& name = effectiveType(*e).name;
    return name == kFileStats || name == kReadStream || name == kWriteStream ||
           name == kFsWatcher || name == kFileHandle || name == kDir ||
           name == kDirent || name == kStatfs || name == kConstants;
}

// =============================================================================
// The namespace table: `fs.<member>(...)`
// =============================================================================
std::string Generator::emitFsCall(const CallExpr& c, const MemberExpr& m) {
    if (!CP3_IN_TABLE(m.property, kFsMembers)) return std::string();
    needsFs_ = true;
    if (isPromiseMember(m.property) || isStreamMember(m.property)) {
        needsEventLoop_ = true;
    }
    if (m.property == "watch") {
        // `fs.watch(path, callback)`: the callback is an
        // `(eventType: string, filename: string) => void` listener. An arrow
        // is emitted with those two parameter types (the forEach pattern);
        // a function value lowers unchanged.
        if (c.arguments.size() != 2 || !c.arguments[0] || !c.arguments[1]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: fs.watch(path, callback) takes two arguments");
            return "0.0";
        }
        const Expr& listener = *c.arguments[1];
        std::string callback;
        if (listener.kind == NodeKind::ArrowFunction) {
            callback = emitArrow(static_cast<const ArrowFunction&>(listener),
                                 {"std::string", "std::string"});
        } else {
            callback = expr(listener);
        }
        return std::string(kRuntimeNs) + "watch(" + expr(*c.arguments[0]) +
               ", " + callback + ")";
    }
    // The Node stream aliases ride the existing stream factories.
    if (m.property == "createReadStream") {
        return std::string(kRuntimeNs) + "readFileStream(" +
               joinStrings(emitPlainArgs(c), ", ") + ")";
    }
    if (m.property == "createWriteStream") {
        return std::string(kRuntimeNs) + "writeFileStream(" +
               joinStrings(emitPlainArgs(c), ", ") + ")";
    }
    // Builds the runtime options aggregate (`CpOptions` / `RmOptions`) from
    // an options argument: literal fields by name (unknown keys ignored -
    // the fetchInit precedent), or - for a value held in a binding - the
    // generated shape's fields read off the object (fetchInitFromFields).
    // Omitting the argument and passing `undefined`/`null` both spell the
    // default aggregate.
    auto optionsText = [&, this](const Expr& arg, const char* structName,
                                 const std::vector<std::string>& fields)
        -> std::string {
        const std::string nsStruct = std::string(kRuntimeNs) + structName;
        if (arg.kind == NodeKind::UndefinedLiteral ||
            arg.kind == NodeKind::NullLiteral) {
            return nsStruct + "{}";
        }
        std::string assign;
        const auto knownField = [&fields](const std::string& key) {
            for (const std::string& f : fields) {
                if (f == key) return true;
            }
            return false;
        };
        if (arg.kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(arg);
            for (const auto& p : lit.properties) {
                if (!p || !p->value) continue;
                const std::string key = fsObjectKey(*p);
                if (!knownField(key)) continue;
                assign += "o." + mapIdent(key) + " = " + expr(*p->value) + "; ";
            }
        } else {
            const Type shape = effectiveType(arg);
            std::string shapeName;
            std::vector<ObjectField> shapeFields;
            if (shape.kind == TypeKind::Object &&
                objectShapeOf(shape, shapeName, shapeFields)) {
                const std::string recv = "(" + expr(arg) + ")";
                for (const ObjectField& field : shapeFields) {
                    if (!knownField(field.name)) continue;
                    if (field.cpp.find("bool") == std::string::npos) {
                        reportTypeError(
                            arg, "type mismatch: the fs options field '" +
                                     field.name + "' must be boolean");
                        return nsStruct + "{}";
                    }
                    assign += "o." + mapIdent(field.name) + " = " + recv +
                              "->" + mapIdent(field.name) + "; ";
                }
            } else {
                reportTypeError(
                    arg, "type mismatch: the fs options must be an object "
                         "literal");
                return nsStruct + "{}";
            }
        }
        return "[&] { " + nsStruct + " o; " + assign + "return o; }()";
    };
    if (m.property == "cpSync" || m.property == "cp") {
        if (c.arguments.size() < 2 || !c.arguments[0] || !c.arguments[1]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: fs." + m.property +
                    " takes a source/destination and optional options");
            return "0.0";
        }
        std::string options = std::string(kRuntimeNs) + "CpOptions{}";
        if (c.arguments.size() >= 3 && c.arguments[2]) {
            options = optionsText(
                *c.arguments[2], "CpOptions",
                std::vector<std::string>{"recursive", "force",
                                         "dereference",
                                         "verbatimSymlinks"});
        }
        return std::string(kRuntimeNs) + m.property + "(" +
               expr(*c.arguments[0]) + ", " + expr(*c.arguments[1]) + ", " +
               options + ")";
    }
    if (m.property == "rmSync" || m.property == "rm") {
        if (c.arguments.empty() || !c.arguments[0]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: fs." + m.property +
                    " takes a path and optional options");
            return "0.0";
        }
        std::string options = std::string(kRuntimeNs) + "RmOptions{}";
        if (c.arguments.size() >= 2 && c.arguments[1]) {
            options = optionsText(
                *c.arguments[1], "RmOptions",
                std::vector<std::string>{"recursive", "force"});
        }
        return std::string(kRuntimeNs) + m.property + "(" +
               expr(*c.arguments[0]) + ", " + options + ")";
    }
    if (m.property == "readdirSync" || m.property == "readdir") {
        // The runtime picks the arm by the second argument: no argument (or
        // the encoding-string spelling) reads names; a boolean reads
        // Dirents. An options literal's `withFileTypes` value is emitted
        // verbatim; a variable options object's field is read off its shape.
        if (c.arguments.empty() || !c.arguments[0]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: fs." + m.property + " takes a path");
            return "0.0";
        }
        const std::string path = expr(*c.arguments[0]);
        if (c.arguments.size() < 2 || !c.arguments[1] ||
            c.arguments[1]->kind == NodeKind::UndefinedLiteral) {
            return std::string(kRuntimeNs) + m.property + "(" + path + ")";
        }
        const Expr& second = *c.arguments[1];
        std::string withTypes;
        if (second.kind == NodeKind::StringLiteral ||
            effectiveType(second).kind == TypeKind::String) {
            withTypes = "false";  // the encoding spelling: names, as before
        } else if (second.kind == NodeKind::ObjectLiteral) {
            const auto& lit = static_cast<const ObjectLiteral&>(second);
            withTypes = "false";
            if (const Expr* value = fsLiteralField(lit, "withFileTypes")) {
                withTypes = expr(*value);
            }
        } else {
            const Type shape = effectiveType(second);
            std::string shapeName;
            std::vector<ObjectField> shapeFields;
            if (shape.kind == TypeKind::Object &&
                objectShapeOf(shape, shapeName, shapeFields)) {
                withTypes = "false";
                for (const ObjectField& field : shapeFields) {
                    if (field.name == "withFileTypes") {
                        withTypes = "(" + expr(second) + ")->" +
                                    mapIdent(field.name);
                    }
                }
            } else {
                reportTypeError(
                    second, "type mismatch: the fs.readdir options must be "
                            "an object literal or an encoding string");
                withTypes = "false";
            }
        }
        return std::string(kRuntimeNs) + m.property + "(" + path + ", " +
               withTypes + ")";
    }
    if (m.property == "globSync" || m.property == "glob") {
        // Only `cwd` rides out of the runtime contract: a string pattern (or
        // a string[] pattern list) plus the cwd string. The pattern
        // expression is emitted verbatim and the C++ overload set picks the
        // matching runtime arm.
        if (c.arguments.empty() || !c.arguments[0]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: fs." + m.property + " takes a pattern");
            return "0.0";
        }
        std::string cwd = "\"\"";
        if (c.arguments.size() >= 2 && c.arguments[1] &&
            c.arguments[1]->kind != NodeKind::UndefinedLiteral &&
            c.arguments[1]->kind != NodeKind::NullLiteral) {
            const Expr& opts = *c.arguments[1];
            if (opts.kind == NodeKind::ObjectLiteral) {
                const auto& lit = static_cast<const ObjectLiteral&>(opts);
                if (const Expr* value = fsLiteralField(lit, "cwd")) {
                    cwd = expr(*value);
                }
            } else {
                const Type shape = effectiveType(opts);
                std::string shapeName;
                std::vector<ObjectField> shapeFields;
                bool read = false;
                if (shape.kind == TypeKind::Object &&
                    objectShapeOf(shape, shapeName, shapeFields)) {
                    for (const ObjectField& field : shapeFields) {
                        if (field.name == "cwd") {
                            cwd = "(" + expr(opts) + ")->" +
                                  mapIdent(field.name);
                            read = true;
                        }
                    }
                }
                if (!read) {
                    reportTypeError(
                        opts, "type mismatch: the fs.glob options must be "
                              "an object literal");
                }
            }
        }
        std::string call = std::string(kRuntimeNs) + m.property + "(" +
                           expr(*c.arguments[0]) + ", " + cwd + ")";
        // The sync runtime glob returns `std::vector<std::string>` where
        // every other string-list producer returns the cp3 `Array`; wrap it
        // so the result is a plain `string[]` value (the async form already
        // returns Promise<Array<string>> and takes no wrap).
        if (m.property == "globSync") {
            call = "::cp3::runtime::makeArray<std::string>(" + call + ")";
        }
        return call;
    }
    if (m.property == "openSync" || m.property == "open") {
        // Fill the omitted trailing arguments with the Node defaults
        // (flags "r", mode 0o666 = 438): the runtime's own mode default is
        // 0, which the platform open rejects when creating a file on
        // Windows (permission denied), so the default is spelled here.
        if (c.arguments.empty() || !c.arguments[0]) {
            reportCodegenError(
                c, diagcode::kArityMismatch,
                "arity mismatch: fs." + m.property + " takes a path");
            return "0.0";
        }
        std::string args = expr(*c.arguments[0]);
        args += ", " + (c.arguments.size() >= 2 && c.arguments[1]
                            ? expr(*c.arguments[1])
                            : std::string("\"r\""));
        args += ", " + (c.arguments.size() >= 3 && c.arguments[2]
                            ? expr(*c.arguments[2])
                            : std::string("438.0"));
        return std::string(kRuntimeNs) + m.property + "(" + args + ")";
    }
    // Everything else (rename/truncate/utimes/chmod/link/symlink/readlink/
    // realpath/mkdtemp/copyFile/rmdir/access/lstat/statfs/fsync/fdatasync/
    // open/opendir and their promise forms, plus the original surface) is a
    // verbatim runtime call under the member's own name; the runtime
    // overloads absorb the optional trailing arguments (truncate len,
    // copyFile/access mode, open flags - string or numeric - and mode) and
    // the Date-vs-number `utimes` times.
    return std::string(kRuntimeNs) + m.property + "(" +
           joinStrings(emitPlainArgs(c), ", ") + ")";
}

// =============================================================================
// Receiver members
// =============================================================================
std::string Generator::emitFsMemberCall(const CallExpr& c, const MemberExpr& m) {
    if (m.object == nullptr) return std::string();
    const std::string& receiver = effectiveType(*m.object).name;
    needsFs_ = true;
    if (receiver == kFileStats) {
        // `isFile` / `isDirectory` are interface fields (docs 04); the call
        // form lowers to the same field read for surface tolerance.
        if ((m.property == "isFile" || m.property == "isDirectory" ||
             m.property == "isSymbolicLink") &&
            c.arguments.empty()) {
            return "(" + expr(*m.object) + ")." + m.property;
        }
        return std::string();
    }
    if (receiver == kFileHandle) {
        // The FileHandle surface is verbatim member calls on the runtime
        // handle (its promise methods schedule continuations and its two
        // stream factories start pumps, so both drive the event loop).
        static const char* const kHandleMethods[] = {
            "read", "write", "readFile", "writeFile", "truncate", "sync",
            "datasync", "stat", "close", "createReadStream",
            "createWriteStream", "writeSync", "fsyncSync", "datasyncSync",
            "closeSync"};
        if (CP3_IN_TABLE(m.property, kHandleMethods)) {
            needsEventLoop_ = true;
            return "(" + expr(*m.object) + ")." + m.property + "(" +
                   joinStrings(emitPlainArgs(c), ", ") + ")";
        }
    }
    if (receiver == kDir) {
        if (m.property == "read" || m.property == "close") {
            needsEventLoop_ = true;
            return "(" + expr(*m.object) + ")." + m.property + "(" +
                   joinStrings(emitPlainArgs(c), ", ") + ")";
        }
    }
    if (receiver == kDirent && c.arguments.empty() &&
        (m.property == "isFile" || m.property == "isDirectory" ||
         m.property == "isSymbolicLink")) {
        // The Node call spelling of the Dirent fields, tolerated exactly
        // like the FileStats one above.
        return "(" + expr(*m.object) + ")." + m.property;
    }
    if ((receiver == kReadStream || receiver == kWriteStream) && m.property == "on") {
        return emitFsStreamOn(c, m);
    }
    if (receiver == kWriteStream && m.property == "write") {
        return "(" + expr(*m.object) + ").write(" +
               joinStrings(emitPlainArgs(c), ", ") + ")";
    }
    if (receiver == kWriteStream && m.property == "end" && c.arguments.empty()) {
        return "(" + expr(*m.object) + ").end()";
    }
    if (receiver == kFsWatcher && m.property == "close" && c.arguments.empty()) {
        return "(" + expr(*m.object) + ").close()";
    }
    // A member outside the documented stream interface (docs 04 §fs): the
    // documented members are the candidate list for a typo (CP3305), the same
    // shape the closed std namespaces report.
    const std::vector<std::string> candidates = streamMemberNames(receiver);
    std::string message = "'" + streamReceiverName(receiver) + "' has no member '" +
                          m.property + "'";
    const std::string suggestion =
        streamMemberSuggestion(m.property, candidates);
    if (!suggestion.empty()) message += "; did you mean '" + suggestion + "'?";
    reportCodegenError(c, diagcode::kMemberNotFound, message);
    return "0.0";
}

std::string Generator::emitFsMemberRead(const MemberExpr& m) {
    if (m.object == nullptr) return std::string();
    // `fs.constants` is a property read on the namespace, lowered to the
    // runtime factory call; its fields then read off the returned struct
    // through the kConstants arm below.
    if (m.property == "constants" && isNamespaceObject(m.object.get(), "fs")) {
        needsFs_ = true;
        return std::string(kRuntimeNs) + "constants()";
    }
    const std::string& receiver = effectiveType(*m.object).name;
    if (receiver == kFileStats) {
        if (m.property != "size" && m.property != "isFile" &&
            m.property != "isDirectory" && m.property != "isSymbolicLink" &&
            m.property != "modifiedAt" && m.property != "accessedAt" &&
            m.property != "createdAt") {
            return std::string();
        }
        needsFs_ = true;
        const std::string field = "(" + expr(*m.object) + ")." + m.property;
        // `size` is the exact `u64` byte count; a TypeScript project sees it
        // as `number`, exactly as the std integer table says.
        if (m.property == "size" &&
            options_.typeSystem == TypeSystem::TypeScript) {
            return "static_cast<double>(" + field + ")";
        }
        return field;
    }
    if (receiver == kDirent) {
        if (m.property != "name" && m.property != "isFile" &&
            m.property != "isDirectory" && m.property != "isSymbolicLink") {
            return std::string();
        }
        needsFs_ = true;
        return "(" + expr(*m.object) + ")." + m.property;
    }
    if (receiver == kStatfs) {
        if (m.property != "type" && m.property != "bsize" &&
            m.property != "blocks" && m.property != "bfree" &&
            m.property != "bavail" && m.property != "files" &&
            m.property != "ffree") {
            return std::string();
        }
        needsFs_ = true;
        const std::string field = "(" + expr(*m.object) + ")." + m.property;
        // The count fields are exact `u64`s; a TypeScript project sees them
        // as `number`, like `FileStats.size`.
        if (m.property != "type" &&
            options_.typeSystem == TypeSystem::TypeScript) {
            return "static_cast<double>(" + field + ")";
        }
        return field;
    }
    if (receiver == kConstants) {
        static const char* const kConstantFields[] = {
            "F_OK", "R_OK", "W_OK", "X_OK", "O_RDONLY", "O_WRONLY", "O_RDWR",
            "O_CREAT", "O_EXCL", "O_TRUNC", "O_APPEND", "O_SYNC",
            "COPYFILE_EXCL", "COPYFILE_FICLONE", "COPYFILE_FICLONE_FORCE"};
        if (!CP3_IN_TABLE(m.property, kConstantFields)) return std::string();
        needsFs_ = true;
        return "(" + expr(*m.object) + ")." + m.property;
    }
    return std::string();
}

// =============================================================================
// `stream.on(event, listener)`
// =============================================================================
std::string Generator::emitFsStreamOn(const CallExpr& c, const MemberExpr& m) {
    if (c.arguments.size() < 2 || !c.arguments[0] || !c.arguments[1]) {
        // The documented surface is `on(event, listener)`: a call with fewer
        // arguments is a program error, not a missing feature.
        reportCodegenError(c, diagcode::kArityMismatch,
                           "stream.on(event, listener) takes two arguments");
        return "0.0";
    }
    const Expr& first = *c.arguments[0];
    const Expr& listener = *c.arguments[1];
    const bool literal = first.kind == NodeKind::StringLiteral;
    const std::string event =
        literal ? static_cast<const StringLiteral&>(first).value : std::string();
    // The payload type depends on the event name ("data" -> Buffer, "error"
    // -> string, "end" -> nothing), so a computed name carries a listener
    // that takes no payload: the runtime dispatches it on the name it sees.
    const Type payload = literal ? listenerParamType(event) : Type::unknown();
    if (!literal && listenerArity(listener, effectiveType(listener)) != 0) {
        reportTypeError(first, "the stream event name must be a string literal "
                                "(\"data\", \"end\" or \"error\"): the listener's "
                                "payload type depends on it");
        return "0.0";
    }
    std::vector<std::string> context;
    if (!payload.isUnknown()) {
        // The chunk is the nominal std/buffer `Buffer`; the error message is
        // a string. The spelling types the lambda's parameter.
        context = {classify(payload).cpp};
    } else if (literal && event != "end") {
        // A stream event outside the documented set (docs 04 §fs: "data",
        // "end", "error"): a program error at the use site, not a missing
        // feature.
        reportTypeError(c, "type mismatch: stream event '" + event +
                              "' is not one of 'data', 'end', 'error'");
        return "0.0";
    }
    needsEventLoop_ = true;
    const std::string call = "(" + expr(*m.object) + ").on(" + expr(first) + ", ";
    if (listener.kind != NodeKind::ArrowFunction) {
        // A function value: a named function, or a binding holding one. The
        // runtime's overloads pick the shape that fits the event.
        const std::string problem =
            listenerDiagnostic(effectiveType(listener), payload, event);
        if (!problem.empty()) {
            reportTypeError(listener, problem);
            return "0.0";
        }
        return call + expr(listener) + ")";
    }
    const auto& arrow = static_cast<const ArrowFunction&>(listener);
    // Type the lambda's own parameter names for the body emission only:
    // sema keeps callback parameters permissive, so `chunk.toString()`
    // inside the body needs this declaration to lower through std/buffer.
    pushScope();
    const Parameter* p =
        arrow.params.empty() ? nullptr : arrow.params.front().get();
    if (p && p->name && p->name->kind == NodeKind::Identifier &&
        !payload.isUnknown()) {
        declare(static_cast<const Identifier&>(*p->name).name, payload);
    }
    const std::string lambda = emitArrow(arrow, context);
    popScope();
    return call + lambda + ")";
}

}  // namespace cp3
