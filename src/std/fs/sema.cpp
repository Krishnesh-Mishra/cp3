// =============================================================================
// src/std/fs/sema.cpp - `std/fs` surface typing and documentation.
//
// OWNERSHIP: the std/fs family (src/std/fs/**). One per-module check unit; the
// rest of sema never needs to change for this module (std_check.cpp carries the
// namespace dispatch row and forwards here).
//
// The table mirrors docs/standard-library/04 section fs, the pinned signature
// surface the cases exercise:
//   sync  - readFileSync(path, encoding?): string
//           writeFileSync(path, data): void
//           appendFileSync(path, data): void
//           existsSync(path): boolean
//           mkdirSync(path, recursive?): void
//           readdirSync(path, options?): string[] (Dirent[] at a literal
//           `withFileTypes: true` call site; union fallback otherwise -
//           `tryInferFsMemberCall` below)
//           statSync(path): FileStats
//           unlinkSync(path): void
//           renameSync / truncateSync / utimesSync / chmodSync / linkSync /
//           symlinkSync / readlinkSync / realpathSync / mkdtempSync /
//           copyFileSync / cpSync / rmSync / rmdirSync / accessSync /
//           lstatSync / statfsSync / globSync / fsyncSync / fdatasyncSync /
//           openSync / opendirSync (the Node-parity extras)
//   async - the promise form of every sync member above (same parameters,
//           Promise-wrapped results; Promise-only, no callback forms)
//   stream - readFileStream(path, chunkSize?): ReadStream
//            writeFileStream(path): WriteStream
//            createReadStream / createWriteStream: the Node stream aliases,
//            typed exactly like the two factory streams. FileHandle answers
//            the same two names (`handle.createReadStream()`), typed in
//            `fsReceiverMember` below.
//   constants - `fs.constants` is a PROPERTY (the FsConstants marker object),
//           not a call: the row factory returns the marker itself.
//
// The same table drives member typing, the CP3305 candidate list and the
// editor documentation, so the three can never drift apart. fs is a CLOSED
// family (std_check.cpp isClosedStdNamespace): a member outside the table is
// CP3305 with these names as candidates, never an untyped fallthrough.
//
// The three receiver objects (FileStats / ReadStream / WriteStream) are named
// permissive markers, exactly like std/network's documented objects: the shape
// is open on purpose, so a member the codegen half does not lower yet keeps the
// old permissive behavior instead of cascading. Codegen recognises receivers by
// these marker names, which are shared with src/std/fs/codegen.cpp.
//
// CROSS-FAMILY NOTES (round 3 launched before std/buffer and std/date landed;
// the marked seams closed in the finish phase):
//   * `FileStats.modifiedAt: Date` types as the nominal `Date` class below, so
//     Date methods chain on the read; codegen lowers the field read.
//   * `ReadStream`'s `data` listener parameter is `chunk: Buffer` in the docs,
//     but sema never consults callback parameter types (codegen types the
//     lambda's own parameter name with the nominal `Buffer` class).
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

// The receiver markers (shared with src/std/fs/codegen.cpp).
const char* kFileStats = "$fs:FileStats";
const char* kReadStream = "$fs:ReadStream";
const char* kWriteStream = "$fs:WriteStream";
const char* kFsWatcher = "$fs:FsWatcher";
const char* kFileHandle = "$fs:FileHandle";
const char* kDir = "$fs:Dir";
const char* kDirent = "$fs:Dirent";
const char* kStatfs = "$fs:Statfs";
const char* kConstants = "$fs:Constants";

// -----------------------------------------------------------------------------
// Receiver objects
// -----------------------------------------------------------------------------
//
// A named open object: no shape is registered, so member access on it stays
// permissive (the std/network convention) and codegen can recognise the
// receiver by name. The documented `FileStats` fields are typed by
// `fsReceiverMember` below; every other member keeps the permissive ambient
// fallthrough, exactly like the network receivers.

Type fsStatsObject() { return Type::named(TypeKind::Object, kFileStats); }
Type fsReadStreamObject() { return Type::named(TypeKind::Object, kReadStream); }
Type fsWriteStreamObject() { return Type::named(TypeKind::Object, kWriteStream); }
Type fsWatcherObject() { return Type::named(TypeKind::Object, kFsWatcher); }
Type fsFileHandleObject() { return Type::named(TypeKind::Object, kFileHandle); }
Type fsDirObject() { return Type::named(TypeKind::Object, kDir); }
Type fsDirentObject() { return Type::named(TypeKind::Object, kDirent); }
Type fsStatfsObject() { return Type::named(TypeKind::Object, kStatfs); }
Type fsConstantsObject() { return Type::named(TypeKind::Object, kConstants); }

// The nominal classes the extras thread through: a whole-read `Buffer`
// (std/data) and a `Date` (std/date), spelled exactly as
// `FileStats.modifiedAt` spells its Date.
Type fsBufferType() { return Type::named(TypeKind::Class, "Buffer"); }
Type fsDateType() { return Type::named(TypeKind::Class, "Date"); }

// `utimes` accepts a `Date` or a seconds-since-epoch count per argument
// (Node's numeric-time unit; the runtime converts Date values from ms).
Type fsDateOrNumber() { return Type::unionOf({fsDateType(), Type::number()}); }
// `FileHandle.write` / `writeFile` accept text or bytes.
Type fsStringOrBuffer() { return Type::unionOf({Type::string(), fsBufferType()}); }
// `open` accepts a flag string ("r", "w", ...) or a numeric flag word.
Type fsStringOrNumber() { return Type::unionOf({Type::string(), Type::number()}); }
// `glob` accepts one pattern or a pattern list.
Type fsStringOrStringArray() {
    return Type::unionOf({Type::string(), Type::array(Type::string())});
}

// -----------------------------------------------------------------------------
// Member type factories
// -----------------------------------------------------------------------------

Type promiseVoid() { return promiseOf(Type::voidType()); }
Type promiseString() { return promiseOf(Type::string()); }
Type promiseNames() { return promiseOf(Type::array(Type::string())); }
Type promiseStats() { return promiseOf(fsStatsObject()); }
Type promiseStatfs() { return promiseOf(fsStatfsObject()); }
Type promiseHandle() { return promiseOf(fsFileHandleObject()); }
Type promiseDir() { return promiseOf(fsDirObject()); }
Type promiseBuffer() { return promiseOf(fsBufferType()); }
Type promiseNumber() { return promiseOf(Type::number()); }

// `(path, encoding?)` - the trailing parameter is optional.
Type readFileParams(Type result) {
    return withOptionalTail(Type::function({Type::string(), Type::string()}, result));
}

// `(path, data)` - both required.
Type writeParams(Type result) {
    return Type::function({Type::string(), Type::string()}, result);
}

Type mkdirParams(Type result) {
    return withOptionalTail(Type::function({Type::string(), Type::boolean()}, result));
}

// `(path)` - one required string.
Type oneStringParams(Type result) {
    return Type::function({Type::string()}, result);
}

// `(oldPath, newPath)` / `(target, path)` - rename, link and symlink.
Type twoStringParams(Type result) {
    return Type::function({Type::string(), Type::string()}, result);
}

// `(path, len?)` for truncate and `(path, mode?)` for access. The length of
// `truncate` is re-typed to the native Length width in `fsMember` (the
// readFileStream chunkSize trick); the access mode stays a plain number.
Type pathNumberParams(Type result) {
    return withOptionalTail(Type::function({Type::string(), Type::number()}, result));
}

// `(path, atime, mtime)` - both times are `Date | number` (the runtime has a
// Date overload and a seconds overload; mix the kinds freely at the type
// level and the C++ overload set picks the matching pair).
Type utimesParams(Type result) {
    return Type::function({Type::string(), fsDateOrNumber(), fsDateOrNumber()}, result);
}

// `(path, mode)` - chmod.
Type chmodParams(Type result) {
    return Type::function({Type::string(), Type::number()}, result);
}

// `(src, dest, mode?)` - copyFile.
Type copyFileParams(Type result) {
    return withOptionalTail(
        Type::function({Type::string(), Type::string(), Type::number()}, result));
}

// `(src, dest, options?)` - cp. The options object stays ambient: its fields
// (recursive / force / dereference / verbatimSymlinks) are read by codegen
// from the literal or the value shape, never by a typed member table.
Type cpParams(Type result) {
    return withOptionalTail(
        Type::function({Type::string(), Type::string(), ambient()}, result));
}

// `(path, options?)` - rm (recursive / force stay ambient, like cp's).
Type rmParams(Type result) {
    return withOptionalTail(Type::function({Type::string(), ambient()}, result));
}

// `(patterns, options?)` - glob. `cwd` rides inside the ambient options.
Type globParams(Type result) {
    return withOptionalTail(
        Type::function({fsStringOrStringArray(), ambient()}, result));
}

// `(path, flags?, mode?)` - open. The last TWO parameters are optional.
Type openParams(Type result) {
    return withOptionalTail2(Type::function(
        {Type::string(), fsStringOrNumber(), Type::number()}, result));
}

const MemberRow kFsRows[] = {
    {"readFileSync", [] { return readFileParams(Type::string()); },
     "readFileSync(path: string, encoding?: string): string",
     "Reads the whole file at `path` and returns its contents. Throws a "
     "catchable error when the file cannot be read."},
    {"writeFileSync", [] { return writeParams(Type::voidType()); },
     "writeFileSync(path: string, data: string): void",
     "Writes `data` to the file at `path`, replacing it. Throws a catchable "
     "error when the file cannot be written."},
    {"appendFileSync", [] { return writeParams(Type::voidType()); },
     "appendFileSync(path: string, data: string): void",
     "Appends `data` to the file at `path`."},
    {"existsSync", [] { return Type::function({Type::string()}, Type::boolean()); },
     "existsSync(path: string): boolean",
     "True when a file or a directory exists at `path`."},
    {"mkdirSync", [] { return mkdirParams(Type::voidType()); },
     "mkdirSync(path: string, recursive?: boolean): void",
     "Creates the directory at `path`; with `recursive`, the missing parent "
     "directories are created too."},
    {"readdirSync",
     [] {
         return withOptionalTail(Type::function(
             {Type::string(), ambient()}, Type::array(Type::string())));
     },
     "readdirSync(path: string, options?: { withFileTypes?: boolean } | string): string[]",
     "Returns the names of the entries of the directory at `path`. With an "
     "options object carrying the literal `withFileTypes: true` it returns "
     "`Dirent` values instead (name plus isFile/isDirectory/isSymbolicLink); "
     "a string second argument is the encoding spelling and behaves like no "
     "options. The result type is refined at the call site "
     "(`tryInferFsMemberCall`): a literal `withFileTypes: true` types as "
     "`Dirent[]`, a literal `false` (or no options / an encoding string) as "
     "`string[]`, and anything else (a variable options object, a "
     "non-literal `withFileTypes`) falls back to the union `string[] | "
     "Dirent[]`. A detached read of this member types as the plain "
     "`string[]` signature."},
    {"statSync", [] { return Type::function({Type::string()}, fsStatsObject()); },
     "statSync(path: string): FileStats",
     "Returns the `FileStats` of the file at `path` (its size, its kind and "
     "its modification time)."},
    {"unlinkSync", [] { return Type::function({Type::string()}, Type::voidType()); },
     "unlinkSync(path: string): void",
     "Removes the file at `path`."},
    // --- the Node-parity extras (sync forms) ---------------------------------
    {"renameSync", [] { return twoStringParams(Type::voidType()); },
     "renameSync(oldPath: string, newPath: string): void",
     "Renames the file or directory at `oldPath` to `newPath`."},
    {"truncateSync", [] { return pathNumberParams(Type::voidType()); },
     "truncateSync(path: string, len?: number): void",
     "Truncates the file at `path` to `len` bytes (default 0)."},
    {"utimesSync", [] { return utimesParams(Type::voidType()); },
     "utimesSync(path: string, atime: Date | number, mtime: Date | number): void",
     "Sets the access and modification times of `path`; each time is a `Date` "
     "or a seconds-since-epoch count."},
    {"chmodSync", [] { return chmodParams(Type::voidType()); },
     "chmodSync(path: string, mode: number): void",
     "Sets the permission bits of `path` to `mode` where the platform honours "
     "them."},
    {"linkSync", [] { return twoStringParams(Type::voidType()); },
     "linkSync(existingPath: string, newPath: string): void",
     "Creates a hard link at `newPath` referring to `existingPath`."},
    {"symlinkSync", [] { return twoStringParams(Type::voidType()); },
     "symlinkSync(target: string, path: string): void",
     "Creates a symbolic link at `path` pointing to `target`."},
    {"readlinkSync", [] { return oneStringParams(Type::string()); },
     "readlinkSync(path: string): string",
     "Returns the target of the symbolic link at `path`."},
    {"realpathSync", [] { return oneStringParams(Type::string()); },
     "realpathSync(path: string): string",
     "Returns the canonical absolute path of `path`, resolving every link."},
    {"mkdtempSync", [] { return oneStringParams(Type::string()); },
     "mkdtempSync(prefix: string): string",
     "Creates a unique directory whose name begins with `prefix` and returns "
     "its path."},
    {"copyFileSync", [] { return copyFileParams(Type::voidType()); },
     "copyFileSync(src: string, dest: string, mode?: number): void",
     "Copies the file at `src` to `dest` (the copy mode defaults to 0)."},
    {"cpSync", [] { return cpParams(Type::voidType()); },
     "cpSync(src: string, dest: string, options?: { recursive?: boolean, force?: boolean, dereference?: boolean, verbatimSymlinks?: boolean }): void",
     "Copies `src` to `dest`; with `recursive`, a directory tree is copied. "
     "`force` overwrites the destination, `dereference` copies link targets "
     "instead of the links, and `verbatimSymlinks` keeps relative link "
     "targets as written."},
    {"rmSync", [] { return rmParams(Type::voidType()); },
     "rmSync(path: string, options?: { recursive?: boolean, force?: boolean }): void",
     "Removes `path`; with `recursive`, a directory tree is removed. Without "
     "`force`, a missing path is an error."},
    {"rmdirSync", [] { return oneStringParams(Type::voidType()); },
     "rmdirSync(path: string): void",
     "Removes the (empty) directory at `path`."},
    {"accessSync", [] { return pathNumberParams(Type::voidType()); },
     "accessSync(path: string, mode?: number): void",
     "Throws when `path` is not accessible with `mode` (default 0); combine "
     "the bits from `fs.constants` (F_OK / R_OK / W_OK / X_OK)."},
    {"lstatSync", [] { return oneStringParams(fsStatsObject()); },
     "lstatSync(path: string): FileStats",
     "Like `statSync`, but describes the link itself when `path` is a "
     "symbolic link (`isSymbolicLink`, and the link's own timestamps)."},
    {"statfsSync", [] { return oneStringParams(fsStatfsObject()); },
     "statfsSync(path: string): Statfs",
     "Returns the filesystem statistics of the volume holding `path` (its "
     "type name and block/inode counts)."},
    {"globSync", [] { return globParams(Type::array(Type::string())); },
     "globSync(patterns: string | string[], options?: { cwd?: string }): string[]",
     "Returns the paths matching `patterns` (a glob string or a list of "
     "them), relative to `options.cwd` when given."},
    {"fsyncSync", [] { return oneStringParams(Type::voidType()); },
     "fsyncSync(path: string): void",
     "Flushes the file at `path` to stable storage."},
    {"fdatasyncSync", [] { return oneStringParams(Type::voidType()); },
     "fdatasyncSync(path: string): void",
     "Flushes the file data at `path` to stable storage (metadata may lag)."},
    {"openSync", [] { return openParams(fsFileHandleObject()); },
     "openSync(path: string, flags?: string | number, mode?: number): FileHandle",
     "Opens `path` and returns a `FileHandle` for positioned reads and "
     "writes. `flags` is a Node flag string (\"r\", \"w\", ...) or a numeric "
     "flag word; the handle's methods are all promise-based."},
    {"opendirSync", [] { return oneStringParams(fsDirObject()); },
     "opendirSync(path: string): Dir",
     "Opens the directory at `path`; `read()` resolves with its `Dirent` "
     "entries and `close()` releases it."},
    {"readFile", [] { return readFileParams(promiseString()); },
     "readFile(path: string, encoding?: string): Promise<string>",
     "Reads the whole file at `path` and resolves with its contents. The "
     "promise rejects when the file cannot be read."},
    {"writeFile", [] { return writeParams(promiseVoid()); },
     "writeFile(path: string, data: string): Promise<void>",
     "Writes `data` to the file at `path`, replacing it."},
    {"appendFile", [] { return writeParams(promiseVoid()); },
     "appendFile(path: string, data: string): Promise<void>",
     "Appends `data` to the file at `path`."},
    {"mkdir", [] { return mkdirParams(promiseVoid()); },
     "mkdir(path: string, recursive?: boolean): Promise<void>",
     "Creates the directory at `path`; with `recursive`, the missing parent "
     "directories are created too."},
    {"readdir",
     [] {
         return withOptionalTail(Type::function(
             {Type::string(), ambient()}, promiseNames()));
     },
     "readdir(path: string, options?: { withFileTypes?: boolean } | string): Promise<string[]>",
     "Resolves with the names of the entries of the directory at `path` (or "
     "with `Dirent` values when the literal `withFileTypes: true` is passed "
     "- see `readdirSync`; a variable options argument falls back to the "
     "union `Promise<string[] | Dirent[]>`)."},
    {"stat", [] { return Type::function({Type::string()}, promiseStats()); },
     "stat(path: string): Promise<FileStats>",
     "Resolves with the `FileStats` of the file at `path`."},
    {"unlink", [] { return Type::function({Type::string()}, promiseVoid()); },
     "unlink(path: string): Promise<void>",
     "Removes the file at `path`."},
    // --- the Node-parity extras (promise forms; no callback forms anywhere) --
    {"rename", [] { return twoStringParams(promiseVoid()); },
     "rename(oldPath: string, newPath: string): Promise<void>",
     "Renames the file or directory at `oldPath` to `newPath`."},
    {"truncate", [] { return pathNumberParams(promiseVoid()); },
     "truncate(path: string, len?: number): Promise<void>",
     "Truncates the file at `path` to `len` bytes (default 0)."},
    {"utimes", [] { return utimesParams(promiseVoid()); },
     "utimes(path: string, atime: Date | number, mtime: Date | number): Promise<void>",
     "Sets the access and modification times of `path`; each time is a `Date` "
     "or a seconds-since-epoch count."},
    {"chmod", [] { return chmodParams(promiseVoid()); },
     "chmod(path: string, mode: number): Promise<void>",
     "Sets the permission bits of `path` to `mode` where the platform honours "
     "them."},
    {"link", [] { return twoStringParams(promiseVoid()); },
     "link(existingPath: string, newPath: string): Promise<void>",
     "Creates a hard link at `newPath` referring to `existingPath`."},
    {"symlink", [] { return twoStringParams(promiseVoid()); },
     "symlink(target: string, path: string): Promise<void>",
     "Creates a symbolic link at `path` pointing to `target`."},
    {"readlink", [] { return oneStringParams(promiseString()); },
     "readlink(path: string): Promise<string>",
     "Resolves with the target of the symbolic link at `path`."},
    {"realpath", [] { return oneStringParams(promiseString()); },
     "realpath(path: string): Promise<string>",
     "Resolves with the canonical absolute path of `path`."},
    {"mkdtemp", [] { return oneStringParams(promiseString()); },
     "mkdtemp(prefix: string): Promise<string>",
     "Creates a unique directory whose name begins with `prefix` and "
     "resolves with its path."},
    {"copyFile", [] { return copyFileParams(promiseVoid()); },
     "copyFile(src: string, dest: string, mode?: number): Promise<void>",
     "Copies the file at `src` to `dest` (the copy mode defaults to 0)."},
    {"cp", [] { return cpParams(promiseVoid()); },
     "cp(src: string, dest: string, options?: { recursive?: boolean, force?: boolean, dereference?: boolean, verbatimSymlinks?: boolean }): Promise<void>",
     "Copies `src` to `dest`; with `recursive`, a directory tree is copied."},
    {"rm", [] { return rmParams(promiseVoid()); },
     "rm(path: string, options?: { recursive?: boolean, force?: boolean }): Promise<void>",
     "Removes `path`; with `recursive`, a directory tree is removed. Without "
     "`force`, a missing path is an error."},
    {"rmdir", [] { return oneStringParams(promiseVoid()); },
     "rmdir(path: string): Promise<void>",
     "Removes the (empty) directory at `path`."},
    {"access", [] { return pathNumberParams(promiseVoid()); },
     "access(path: string, mode?: number): Promise<void>",
     "Rejects when `path` is not accessible with `mode` (default 0)."},
    {"lstat", [] { return oneStringParams(promiseStats()); },
     "lstat(path: string): Promise<FileStats>",
     "Resolves with the `FileStats` of the entry at `path` itself (no link "
     "following)."},
    {"statfs", [] { return oneStringParams(promiseStatfs()); },
     "statfs(path: string): Promise<Statfs>",
     "Resolves with the filesystem statistics of the volume holding `path`."},
    {"glob", [] { return globParams(promiseNames()); },
     "glob(patterns: string | string[], options?: { cwd?: string }): Promise<string[]>",
     "Resolves with the paths matching `patterns`, relative to `options.cwd` "
     "when given."},
    {"fsync", [] { return oneStringParams(promiseVoid()); },
     "fsync(path: string): Promise<void>",
     "Flushes the file at `path` to stable storage."},
    {"fdatasync", [] { return oneStringParams(promiseVoid()); },
     "fdatasync(path: string): Promise<void>",
     "Flushes the file data at `path` to stable storage (metadata may lag)."},
    {"open", [] { return openParams(promiseHandle()); },
     "open(path: string, flags?: string | number, mode?: number): Promise<FileHandle>",
     "Opens `path` and resolves with a `FileHandle` for positioned reads and "
     "writes."},
    {"opendir", [] { return oneStringParams(promiseDir()); },
     "opendir(path: string): Promise<Dir>",
     "Opens the directory at `path` and resolves with a `Dir`."},
    {"readFileStream",
     [] { return withOptionalTail(Type::function({Type::string(), Type::number()},
                                                 fsReadStreamObject())); },
     "readFileStream(path: string, chunkSize?: number): ReadStream",
     "Opens the file at `path` for streaming reads; with `chunkSize`, that is "
     "the size of the chunks the `data` event delivers."},
    {"writeFileStream",
     [] { return Type::function({Type::string()}, fsWriteStreamObject()); },
     "writeFileStream(path: string): WriteStream",
     "Opens the file at `path` for streaming writes."},
    // `fs.watch(path, callback)`: the callback takes (eventType, filename);
    // both are strings. The FsWatcher receiver's `close()` is typed by
    // `fsReceiverMember` below (the documented-member typing lives with the
    // FileStats fields).
    {"watch",
     [] {
         const Type cb =
             Type::function({Type::string(), Type::string()}, Type::voidType());
         return Type::function({Type::string(), cb}, fsWatcherObject());
     },
     "watch(path: string, callback: (eventType: string, filename: string) => void): FsWatcher",
     "Watches the file or directory at `path` and calls `callback(eventType, filename)` "
     "on every change, where `eventType` is \"change\" or \"rename\". The returned "
     "FsWatcher stops delivery when `close()` is called; the watcher keeps the "
     "program alive until then."},
    // The Node stream aliases: same factories as readFileStream /
    // writeFileStream (codegen maps them onto those runtime entry points).
    {"createReadStream",
     [] { return withOptionalTail(Type::function({Type::string(), Type::number()},
                                                 fsReadStreamObject())); },
     "createReadStream(path: string, chunkSize?: number): ReadStream",
     "Alias of `readFileStream`: opens the file at `path` for streaming "
     "reads; with `chunkSize`, that is the size of the chunks the `data` "
     "event delivers."},
    {"createWriteStream",
     [] { return Type::function({Type::string()}, fsWriteStreamObject()); },
     "createWriteStream(path: string): WriteStream",
     "Alias of `writeFileStream`: opens the file at `path` for streaming "
     "writes."},
    // `fs.constants` is a property, not a call: the factory returns the
    // FsConstants marker object itself, and `fsReceiverMember` types its
    // numeric fields. Codegen lowers the read to `fs::constants()`.
    {"constants",
     [] { return fsConstantsObject(); },
     "constants: FsConstants",
     "The access-mode and open-flag constants as numbers (`F_OK`, `R_OK`, "
     "`W_OK`, `X_OK`, `O_RDONLY`, ...). Read them as properties - "
     "`fs.constants.F_OK` - never as a call."},
};

// The documented fields of a `FileStats` value.
const DocRow kFsStatsRows[] = {
    {"size", "size: number", "The size of the file in bytes."},
    {"isFile", "isFile: boolean", "True when the entry is a regular file."},
    {"isDirectory", "isDirectory: boolean", "True when the entry is a directory."},
    {"isSymbolicLink", "isSymbolicLink: boolean",
     "True when the entry is a symbolic link (only `lstat` reports the link "
     "itself; `stat` follows it)."},
    {"modifiedAt", "modifiedAt: Date", "The time the file was last modified."},
    {"accessedAt", "accessedAt: Date", "The time the file was last accessed."},
    {"createdAt", "createdAt: Date", "The time the file was created."},
};

// The documented members of the newer receivers. These tables are the
// signature/body documentation for editor surfaces; the instance-doc
// dispatch in the core (std_check.cpp) routes only the FileStats marker to
// `fsStatsMemberDoc` today, so the tables ride along as the family's own
// record of the surface `fsReceiverMember` types (marked maybe_unused so
// the record costs no warning).
[[maybe_unused]] const DocRow kFsFileHandleRows[] = {
    {"read", "read(len: number, position?: number): Promise<Buffer>",
     "Reads up to `len` bytes (at `position` when given, without moving the "
     "file pointer) and resolves with the bytes read."},
    {"write", "write(data: string | Buffer, position?: number): Promise<number>",
     "Writes `data` (at `position` when given) and resolves with the byte "
     "count written."},
    {"readFile", "readFile(): Promise<Buffer>",
     "Reads from the current offset to EOF and resolves with the bytes "
     "(the handle is not rewound)."},
    {"writeFile", "writeFile(data: string | Buffer): Promise<void>",
     "Writes `data` at the current offset without truncating; bytes past "
     "the written data survive."},
    {"truncate", "truncate(len?: number): Promise<void>",
     "Truncates the file to `len` bytes (default 0)."},
    {"sync", "sync(): Promise<void>", "Flushes the file to stable storage."},
    {"datasync", "datasync(): Promise<void>",
     "Flushes the file data to stable storage (metadata may lag)."},
    {"stat", "stat(): Promise<FileStats>",
     "Resolves with the `FileStats` of the open file."},
    {"close", "close(): Promise<void>", "Closes the handle."},
    {"writeSync", "writeSync(data: string | Buffer, position?: number): number",
     "Synchronous write (see `write`), on the calling thread."},
    {"fsyncSync", "fsyncSync(): void",
     "Synchronous flush (see `sync`), on the calling thread."},
    {"datasyncSync", "datasyncSync(): void",
     "Synchronous data flush (see `datasync`), on the calling thread."},
    {"closeSync", "closeSync(): void", "Synchronous close (see `close`)."},
    {"createReadStream", "createReadStream(): ReadStream",
     "Returns a `ReadStream` over the open file (from the current position)."},
    {"createWriteStream", "createWriteStream(): WriteStream",
     "Returns a `WriteStream` over the open file."},
};

[[maybe_unused]] const DocRow kFsDirRows[] = {
    {"read", "read(): Promise<Dirent[]>",
     "Resolves with the next batch of `Dirent` entries (all of them here)."},
    {"close", "close(): Promise<void>", "Closes the directory."},
};

[[maybe_unused]] const DocRow kFsDirentRows[] = {
    {"name", "name: string", "The entry name (no directory prefix)."},
    {"isFile", "isFile: boolean", "True when the entry is a regular file."},
    {"isDirectory", "isDirectory: boolean", "True when the entry is a directory."},
    {"isSymbolicLink", "isSymbolicLink: boolean",
     "True when the entry is a symbolic link."},
};

[[maybe_unused]] const DocRow kFsStatfsRows[] = {
    {"type", "type: string",
     "The filesystem type code as a decimal string (\"0\" where the platform "
     "reports none)."},
    {"bsize", "bsize: number", "The fundamental block size in bytes."},
    {"blocks", "blocks: number", "The total number of blocks."},
    {"bfree", "bfree: number", "The number of free blocks."},
    {"bavail", "bavail: number", "The number of blocks free for unprivileged use."},
    {"files", "files: number", "The total number of inodes."},
    {"ffree", "ffree: number", "The number of free inodes."},
};

[[maybe_unused]] const DocRow kFsConstantsRows[] = {
    {"F_OK", "F_OK: number", "Existence check bit for `access`."},
    {"R_OK", "R_OK: number", "Readability bit for `access`."},
    {"W_OK", "W_OK: number", "Writability bit for `access`."},
    {"X_OK", "X_OK: number", "Executability bit for `access`."},
    {"O_RDONLY", "O_RDONLY: number", "Open flag: read-only."},
    {"O_WRONLY", "O_WRONLY: number", "Open flag: write-only."},
    {"O_RDWR", "O_RDWR: number", "Open flag: read/write."},
    {"O_CREAT", "O_CREAT: number", "Open flag: create when missing."},
    {"O_EXCL", "O_EXCL: number", "Open flag: fail when the file exists."},
    {"O_TRUNC", "O_TRUNC: number", "Open flag: truncate on open."},
    {"O_APPEND", "O_APPEND: number", "Open flag: append writes."},
    {"O_SYNC", "O_SYNC: number", "Open flag: synchronous writes."},
    {"COPYFILE_EXCL", "COPYFILE_EXCL: number",
     "copyFile mode bit: fail when the destination exists."},
    {"COPYFILE_FICLONE", "COPYFILE_FICLONE: number",
     "copyFile mode bit: clone the file when possible."},
    {"COPYFILE_FICLONE_FORCE", "COPYFILE_FICLONE_FORCE: number",
     "copyFile mode bit: require the clone copy."},
};

// The documented `fs.constants` field names (the access bits plus the core
// open flags). The runtime `FsConstants` struct owns the values; this list
// is only the sema-side typing mirror (`fsReceiverMember` types these as
// numbers, anything else keeps the ambient fallthrough).
bool fsConstantName(const std::string& prop) {
    for (const DocRow& row : kFsConstantsRows) {
        if (prop == row.name) return true;
    }
    return false;
}

/// The literal property name of an object-literal entry ("" when computed).
std::string readdirOptionKey(const ObjectProperty& p) {
    if (p.computed || !p.key) return std::string();
    if (p.key->kind == NodeKind::Identifier) {
        return static_cast<const Identifier&>(*p.key).name;
    }
    if (p.key->kind == NodeKind::StringLiteral) {
        return static_cast<const StringLiteral&>(*p.key).value;
    }
    return std::string();
}

}  // namespace

std::optional<Type> Analyzer::fsMember(const std::string& prop) {
    std::optional<Type> member = lookupMember(kFsRows, prop);
    if (!member) return member;
    // The stream accepts a byte count per chunk, with the native Length width.
    if ((prop == "readFileStream" || prop == "createReadStream") &&
        member->parts.size() > 1) {
        member->parts[1] =
            stdIntegerType(StdIntegerKind::Length, options_.typeSystem);
    }
    // `truncate`'s length is a byte count too: the same Length width.
    if ((prop == "truncateSync" || prop == "truncate") &&
        member->parts.size() > 1) {
        member->parts[1] =
            stdIntegerType(StdIntegerKind::Length, options_.typeSystem);
    }
    // `readdir` / `readdirSync`: the declared (detached-read) signature is
    // the plain `string[]` row above. The result kind of a direct call
    // depends on an argument VALUE (`withFileTypes`), which a single static
    // signature cannot see, so `tryInferFsMemberCall` refines the call-site
    // result (literal `true` -> `Dirent[]`, literal `false`/encoding ->
    // `string[]`, anything else -> the union fallback).
    return member;
}

// =============================================================================
// Receiver field reads
// =============================================================================
// The documented FileStats fields (docs 04). A known field gets its real type,
// so `stats.modifiedAt.toISOString()` chains into the date family; any other
// property returns nullopt and keeps the permissive ambient fallthrough. The
// matching codegen read is emitFsMemberRead (src/std/fs/codegen.cpp).
std::optional<Type> Analyzer::fsReceiverMember(const Type& recv,
                                               const std::string& prop) {
    if (recv.kind != TypeKind::Object) return std::nullopt;
    if (recv.name == kFsWatcher) {
        // The FsWatcher's one documented member (docs/ledger H §fs.watch).
        if (prop == "close") return Type::function({}, Type::voidType());
        return std::nullopt;
    }
    if (recv.name == kFileStats) {
        if (prop == "size") {
            return stdIntegerType(StdIntegerKind::FileSize, options_.typeSystem);
        }
        if (prop == "isFile" || prop == "isDirectory" ||
            prop == "isSymbolicLink") {
            return Type::boolean();
        }
        if (prop == "modifiedAt" || prop == "accessedAt" || prop == "createdAt") {
            return Type::named(TypeKind::Class, "Date");
        }
        return std::nullopt;
    }
    if (recv.name == kFileHandle) {
        // FileHandle methods are promise-based, apart from the `*Sync`
        // forms, which return plain values; `read`'s byte count takes
        // the native Length width.
        const Type lenW =
            stdIntegerType(StdIntegerKind::Length, options_.typeSystem);
        if (prop == "read") {
            return withOptionalTail(Type::function(
                {lenW, Type::number()}, promiseBuffer()));
        }
        if (prop == "write") {
            return withOptionalTail(Type::function(
                {fsStringOrBuffer(), Type::number()}, promiseNumber()));
        }
        if (prop == "writeSync") {
            return withOptionalTail(Type::function(
                {fsStringOrBuffer(), Type::number()}, Type::number()));
        }
        if (prop == "fsyncSync" || prop == "datasyncSync" ||
            prop == "closeSync") {
            return Type::function({}, Type::voidType());
        }
        if (prop == "readFile") return Type::function({}, promiseBuffer());
        if (prop == "writeFile") {
            return Type::function({fsStringOrBuffer()}, promiseVoid());
        }
        if (prop == "truncate") {
            return withOptionalTail(Type::function({lenW}, promiseVoid()));
        }
        if (prop == "sync" || prop == "datasync" || prop == "close") {
            return Type::function({}, promiseVoid());
        }
        if (prop == "stat") return Type::function({}, promiseStats());
        if (prop == "createReadStream") {
            return Type::function({}, fsReadStreamObject());
        }
        if (prop == "createWriteStream") {
            return Type::function({}, fsWriteStreamObject());
        }
        return std::nullopt;
    }
    if (recv.name == kDir) {
        if (prop == "read") {
            return Type::function(
                {}, promiseOf(Type::array(fsDirentObject())));
        }
        if (prop == "close") return Type::function({}, promiseVoid());
        return std::nullopt;
    }
    if (recv.name == kDirent) {
        if (prop == "name") return Type::string();
        if (prop == "isFile" || prop == "isDirectory" ||
            prop == "isSymbolicLink") {
            return Type::boolean();
        }
        return std::nullopt;
    }
    if (recv.name == kStatfs) {
        if (prop == "type") return Type::string();
        if (prop == "bsize" || prop == "blocks" || prop == "bfree" ||
            prop == "bavail" || prop == "files" || prop == "ffree") {
            return stdIntegerType(StdIntegerKind::FileSize,
                                  options_.typeSystem);
        }
        return std::nullopt;
    }
    if (recv.name == kConstants) {
        if (fsConstantName(prop)) return Type::number();
        return std::nullopt;
    }
    return std::nullopt;
}

// =============================================================================
// `fs.readdir` / `fs.readdirSync` call-site result typing
// =============================================================================
// The result kind depends on the options argument VALUE, so the declared
// row signature (plain `string[]`, used for detached reads) cannot type a
// direct call on its own. This hook - dispatched from
// `Analyzer::tryInferMemberCall` (call_check.cpp), like the env/network
// hooks - refines the result per call site:
//
//   * no second argument, an encoding string (literal or variable), or an
//     options literal whose `withFileTypes` is the literal `false` (or
//     absent)  ->  `string[]` (names);
//   * an options literal whose `withFileTypes` is the literal `true`
//     ->  `Dirent[]`;
//   * anything else (a variable options object, a non-literal
//     `withFileTypes`)  ->  the union `string[] | Dirent[]` fallback.
//
// The namespace object is recognised the way the other std hooks recognise
// theirs (network/dns in src/std/network/codegen/sema.cpp and
// src/std/network/dns/sema.cpp): the `fs` identifier spelling plus a
// binding lookup that must resolve to the ambient std binding, so a user
// value named `fs` shadowing the module is never claimed. (The ambient
// binding carries no module identity and codegen dispatches on the same
// `fs` spelling, so this is the strongest detection available.)
bool Analyzer::tryInferFsMemberCall(CallExpr& call, MemberExpr& m,
                                     Type& out) {
    if (m.property != "readdirSync" && m.property != "readdir") return false;
    if (!m.object || m.object->kind != NodeKind::Identifier) return false;
    const auto& id = static_cast<const Identifier&>(*m.object);
    if (id.name != "fs") return false;
    Binding binding;
    if (!lookup(id.name, binding) || !binding.isAmbient) return false;
    setType(id, binding.type);

    // Arity and argument types first, so the diagnostics a direct call
    // always produced (path must be a string, at most two arguments) are
    // preserved; the ambient second parameter accepts both the encoding
    // string and an options object (codegen reads the shape).
    FuncSig sig;
    sig.annotatedReturn = true;
    sig.name = "fs." + m.property;
    sig.params = {Type::string(), ambient()};
    sig.optional = std::vector<bool>{false, true};
    sig.ret = ambient();
    checkArgs(sig, call);

    const bool isAsync = m.property == "readdir";
    const Type names = Type::array(Type::string());
    const Type dirents = Type::array(fsDirentObject());
    // 0 = names, 1 = dirents, 2 = union fallback.
    int kind = 0;
    Expr* second =
        call.arguments.size() > 1 ? call.arguments[1].get() : nullptr;
    if (second == nullptr ||
        second->kind == NodeKind::UndefinedLiteral ||
        second->kind == NodeKind::NullLiteral ||
        second->kind == NodeKind::StringLiteral) {
        kind = 0;
    } else if (second->kind == NodeKind::ObjectLiteral) {
        const auto& literal = static_cast<const ObjectLiteral&>(*second);
        kind = 0;
        for (const auto& p : literal.properties) {
            if (!p || !p->value) continue;
            const std::string key = readdirOptionKey(*p);
            if (key == "withFileTypes") {
                if (p->value->kind == NodeKind::BoolLiteral) {
                    kind = static_cast<const BoolLiteral&>(*p->value)
                               .value
                               ? 1
                               : 0;
                } else {
                    kind = 2;
                }
                break;
            }
            if (key.empty()) {
                // A computed key could be `withFileTypes`: do not guess.
                kind = 2;
                break;
            }
        }
    } else if (isStringish(typeOfExpr(*second))) {
        kind = 0;  // an encoding variable
    } else {
        kind = 2;  // variable options / anything else: union fallback
    }
    Type result = kind == 1 ? dirents
                : kind == 2 ? Type::unionOf({names, dirents})
                            : names;
    if (isAsync) result = promiseOf(result);
    out = withType(call, result);
    return true;
}

std::vector<std::string> fsMemberNames() { return memberNames(kFsRows); }

StdMemberDoc fsMemberDoc(const std::string& prop) {
    return memberDoc(kFsRows, prop);
}

StdMemberDoc fsStatsMemberDoc(const std::string& prop) {
    return memberDoc(kFsStatsRows, prop);
}

std::vector<std::string> fsStatsMemberNames() {
    return docRowNames(kFsStatsRows);
}

}  // namespace cp3
