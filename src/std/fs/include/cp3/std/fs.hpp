// =============================================================================
// cp3/std/fs.hpp - `std/fs` backing surface.
//
// OWNERSHIP: the std/fs family (src/std/fs/**). Header is the generated-code
// contract, so keep it additive like every cp3/std header (D14).
//
// -----------------------------------------------------------------------------
// CODEGEN CONTRACT (docs/standard-library/04 section fs)
// -----------------------------------------------------------------------------
//   import fs from "std/fs";  (default export only)
//   fs.<member>(...)  ->  ::cp3::runtime::fs::<member>(...)
//
//   sync  - readFileSync / writeFileSync / appendFileSync / existsSync /
//           mkdirSync / readdirSync / statSync / unlinkSync
//   async - readFile / writeFile / appendFile / mkdir / readdir / stat /
//           unlink (Promise-valued; a failure rejects the promise)
//   stream- readFileStream(path, chunkSize?) -> ReadStream
//           writeFileStream(path)             -> WriteStream
//
// All `*Sync` functions throw a catchable `Thrown` carrying a plain message
// (spec section 07; no Error hierarchy in M1). Every async function is a
// coroutine wrapping the sync body, so a throw becomes a rejection.
//
// Backend: the C++ standard library plus libuv (the same row the `watch`
// backend already links, src/std/fs/native.hpp) for stat/utime/chmod/statfs
// and access times. The implementation TU is selected by the family's
// native row only when a program imports "std/fs" (src/std/fs/native.hpp, D68).
//
// FS COMPLETION (runtime side - the Node-parity surface below): path ops,
// FileStats extended fields, Dirent/readdir-withFileTypes, statfs, glob,
// fsync/fdatasync path conveniences, Dir (opendir), a full FileHandle, and
// fs.constants. Async forms are Promise-only (no callbacks); the sync form
// throws `Thrown` and the async form is a coroutine wrapping it, exactly
// like the pre-existing surface. Documented deviations live on each member.
//
// -----------------------------------------------------------------------------
// CROSS-FAMILY NOTES (round 3 launched before std/buffer and std/date landed;
// the marked seams were closed in the finish phase after the master merge)
// -----------------------------------------------------------------------------
//   * `FileStats.modifiedAt` is the real `std/date` value (cp3/std/date.hpp).
//   * A data chunk is the real `std/buffer` `Buffer` (`Chunk` below); codegen
//     lowers `chunk.toString()` onto `::cp3::runtime::buffer::toString`.
//   * `write(chunk: string | Buffer)` is two overloads over the same bytes.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "cp3/async/promise.hpp"
#include "cp3/core/error.hpp"
#include "cp3/core/value.hpp"
#include "cp3/std/buffer.hpp"
#include "cp3/std/date.hpp"

// The platform O_* values for `FsConstants` are captured at GLOBAL scope
// (a system header inside the namespace below would declare its functions
// in cp3::runtime::fs), then the macros are undefined so they can neither
// expand the FsConstants member names nor leak into generated code.
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#endif

namespace cp3::runtime::fs::detail {
inline constexpr int fsO_RDONLY =
#ifdef O_RDONLY
    O_RDONLY;
#elif defined(_O_RDONLY)
    _O_RDONLY;
#else
    0;
#endif
inline constexpr int fsO_WRONLY =
#ifdef O_WRONLY
    O_WRONLY;
#elif defined(_O_WRONLY)
    _O_WRONLY;
#else
    0;
#endif
inline constexpr int fsO_RDWR =
#ifdef O_RDWR
    O_RDWR;
#elif defined(_O_RDWR)
    _O_RDWR;
#else
    0;
#endif
inline constexpr int fsO_CREAT =
#ifdef O_CREAT
    O_CREAT;
#elif defined(_O_CREAT)
    _O_CREAT;
#else
    0;
#endif
inline constexpr int fsO_EXCL =
#ifdef O_EXCL
    O_EXCL;
#elif defined(_O_EXCL)
    _O_EXCL;
#else
    0;
#endif
inline constexpr int fsO_TRUNC =
#ifdef O_TRUNC
    O_TRUNC;
#elif defined(_O_TRUNC)
    _O_TRUNC;
#else
    0;
#endif
inline constexpr int fsO_APPEND =
#ifdef O_APPEND
    O_APPEND;
#elif defined(_O_APPEND)
    _O_APPEND;
#else
    0;
#endif
inline constexpr int fsO_SYNC =
#ifdef O_SYNC
    O_SYNC;
#elif defined(_O_SYNC)
    _O_SYNC;
#else
    0;
#endif
}  // namespace cp3::runtime::fs::detail

#undef F_OK
#undef R_OK
#undef W_OK
#undef X_OK
#undef O_RDONLY
#undef O_WRONLY
#undef O_RDWR
#undef O_CREAT
#undef O_EXCL
#undef O_TRUNC
#undef O_APPEND
#undef O_SYNC

namespace cp3::runtime::fs {

/// Implementation state. Namespace scope (not nested in the public classes) so
/// the members can share it; generated code never names these.
namespace detail {
struct ReadStreamImpl;
struct WriteStreamImpl;
struct FsWatcherImpl;
struct FileHandleImpl;
struct DirImpl;
}  // namespace detail

// =============================================================================
// FileStats
// =============================================================================
/// `fs.statSync(path)` / `await fs.stat(path)` / `lstatSync` / `lstat`.
/// The docs surface is `FileStats { size, isFile, isDirectory, modifiedAt }`
/// with `modifiedAt` the real std/date value, plus the Node-parity fields
/// `isSymbolicLink`, `accessedAt` and `createdAt` (all real `Date` values).
/// Times come from libuv `uv_fs_stat`/`uv_fs_lstat` (atim/mtim/birthtim);
/// `createdAt` is the epoch when the platform/filesystem reports no birth
/// time. For `lstat` the kind/size/times describe the link itself, and
/// `isSymbolicLink` is then true (for `stat` it is false: the target is
/// described, but `std::filesystem` fallback paths still report a symlink
/// correctly for `lstat`).
struct FileStats {
    // The exact byte count: `u64` in a Rust/C++ project, cast to `number` at
    // the read site in a TypeScript project (src/std/fs/codegen.cpp).
    std::uint64_t size = 0;
    bool isFile = false;
    bool isDirectory = false;
    bool isSymbolicLink = false;
    ::cp3::runtime::date::Date modifiedAt;
    ::cp3::runtime::date::Date accessedAt;
    ::cp3::runtime::date::Date createdAt;
};

/// One directory entry (`readdir(..., withFileTypes)` / `Dir.read()`). The
/// kind flags follow Node `Dirent` semantics: they describe the entry itself
/// (lstat-like), so a symlink to a file is `isSymbolicLink` only.
struct Dirent {
    std::string name;
    bool isFile = false;
    bool isDirectory = false;
    bool isSymbolicLink = false;
};

/// Options for `fs.cpSync` / `fs.cp` (field order is the codegen contract).
struct CpOptions {
    bool recursive = false;
    bool force = true;
    bool dereference = false;
    bool verbatimSymlinks = false;
};

/// Options for `fs.rmSync` / `fs.rm` (field order is the codegen contract).
struct RmOptions {
    bool recursive = false;
    bool force = false;
};

/// `fs.statfsSync(path)` / `await fs.statfs(path)`. `type` is the decimal
/// string of the libuv `f_type` code (Node returns a number on Linux; cp3
/// documents the string spelling, so it is `"0"` on Windows where libuv
/// reports no type).
struct Statfs {
    std::string type;
    std::uint64_t bsize = 0;
    std::uint64_t blocks = 0;
    std::uint64_t bfree = 0;
    std::uint64_t bavail = 0;
    std::uint64_t files = 0;
    std::uint64_t ffree = 0;
};

// =============================================================================
// Chunk representation
// =============================================================================
/// A byte chunk handed to a `"data"` listener: the std/buffer `Buffer`.
using Chunk = ::cp3::runtime::buffer::Buffer;

// =============================================================================
// Sync surface (throws `Thrown` on failure)
// =============================================================================
/// `fs.readFileSync(path, encoding?)`. Reads the file as bytes; the encoding
/// parameter is accepted and ignored (utf8 is the only meaningful value for a
/// cp3 string).
std::string readFileSync(const std::string& path, std::string encoding = "");
void writeFileSync(const std::string& path, const std::string& data);
void appendFileSync(const std::string& path, const std::string& data);
bool existsSync(const std::string& path);
/// `fs.mkdirSync(path, recursive?)`. Non-recursive on an existing directory
/// throws EEXIST (Node semantics); recursive is idempotent.
void mkdirSync(const std::string& path, bool recursive = false);
/// The entry names in `path`, sorted for determinism (docs leave the order
/// unspecified).
Array<std::string> readdirSync(const std::string& path);
FileStats statSync(const std::string& path);
void unlinkSync(const std::string& path);
/// Buffer forms of the write helpers (Node parity; same file semantics).
void writeFileSync(const std::string& path, const Chunk& data);
void appendFileSync(const std::string& path, const Chunk& data);

// --- Node-parity path ops (sync throws `Thrown`) ------------------------------
void renameSync(const std::string& oldPath, const std::string& newPath);
/// `len` is a byte count (number); defaults to 0.
void truncateSync(const std::string& path, double len = 0);
/// Node numeric times are seconds since the epoch, Date times are converted
/// from their millisecond value.
void utimesSync(const std::string& path, const ::cp3::runtime::date::Date& atime,
                const ::cp3::runtime::date::Date& mtime);
void utimesSync(const std::string& path, double atimeSeconds, double mtimeSeconds);
/// Mixed forms (Node allows each time to be a Date or a count independently).
void utimesSync(const std::string& path, const ::cp3::runtime::date::Date& atime,
                double mtimeSeconds);
void utimesSync(const std::string& path, double atimeSeconds,
                const ::cp3::runtime::date::Date& mtime);
/// `mode` is a Node numeric mode (e.g. 0o644); only the low permission bits
/// are meaningful on Windows (libuv maps them to the read-only attribute).
void chmodSync(const std::string& path, double mode);
void linkSync(const std::string& existingPath, const std::string& newPath);
void symlinkSync(const std::string& target, const std::string& path);
std::string readlinkSync(const std::string& path);
std::string realpathSync(const std::string& path);
/// Appends six random alphanumeric characters to `prefix` and creates the
/// directory (retries on collision); returns the full created path.
std::string mkdtempSync(const std::string& prefix);
/// `mode`: 1 (COPYFILE_EXCL) fails when `dest` already exists.
void copyFileSync(const std::string& src, const std::string& dest, double mode = 0);
/// Recursive copy. A directory source is copied even without
/// `recursive:true` only when it is empty-valued by the tree walk below -
/// Node requires `recursive` for directories; cp3 follows Node and throws
/// ERR_FS_CP_DIR_TO_NON_DIR / EISDIR-style for a directory source when
/// `recursive` is false (see runtime.cpp). Symlinks are copied as links
/// (verbatim target, or resolved absolute when `verbatimSymlinks` is false)
/// unless `dereference` copies the target content instead.
void cpSync(const std::string& src, const std::string& dest, const CpOptions& options = CpOptions{});
/// `force` ignores a missing path; without `recursive` a directory is
/// removed only when empty.
void rmSync(const std::string& path, const RmOptions& options = RmOptions{});
/// Compatibility overload for the codegen shape `rmSync(path, optionsObject,
/// RmOptions{})` (options-object argument retained, aggregate appended):
/// the object's recursive/force fields, when present, are read off it and
/// merged over the aggregate. The plain two-argument form above remains the
/// canonical surface.
template <typename OptionsArg>
void rmSync(const std::string& path, const OptionsArg& optionsArg,
            const RmOptions& options) {
    RmOptions merged = options;
    if constexpr (requires { optionsArg->recursive; }) {
        if (optionsArg->recursive) merged.recursive = true;
    } else if constexpr (requires { optionsArg.recursive; }) {
        if (optionsArg.recursive) merged.recursive = true;
    }
    if constexpr (requires { optionsArg->force; }) {
        if (optionsArg->force) merged.force = true;
    } else if constexpr (requires { optionsArg.force; }) {
        if (optionsArg.force) merged.force = true;
    }
    rmSync(path, merged);
}
void rmdirSync(const std::string& path);
/// `mode`: 0/F_OK existence, 4/R_OK, 2/W_OK, 1/X_OK. On Windows there is no
/// execute bit: X_OK degrades to existence (documented deviation).
/// Throws when the requested access is not granted.
void accessSync(const std::string& path, double mode = 0);
FileStats lstatSync(const std::string& path);
/// `withFileTypes=true`: the Dirent form (Node `Dirent` kind semantics).
Array<Dirent> readdirSync(const std::string& path, bool withFileTypes);
Statfs statfsSync(const std::string& path);
/// Path conveniences: open (creating when missing - a documented deviation
/// from Node, whose path-form fsync does not exist), flush + sync, close.
void fsyncSync(const std::string& path);
void fdatasyncSync(const std::string& path);
/// Pattern matcher: `/`-separated segments, `**` spans segments, `*`/`?`/
/// `[...]` inside a segment; a leading-dot name matches only a pattern
/// segment starting with `.`. Walks from the pattern's static prefix
/// (joined onto `cwd` when the pattern is relative and `cwd` is non-empty);
/// a missing root yields no matches. Results are sorted and deduplicated
/// (Node leaves glob order unspecified; cp3 sorts for determinism) and are
/// spelled with `/`, prefixed by the absolute/static root of the search.
/// NOTE the return type: this sync form returns `std::vector` verbatim
/// (the async form wraps it in `Array` via `makeArray`).
std::vector<std::string> globSync(const std::string& pattern, const std::string& cwd = "");
std::vector<std::string> globSync(const Array<std::string>& patterns, const std::string& cwd = "");

// =============================================================================
// Async surface (Promise-valued, rejects with `Thrown` on failure)
// =============================================================================
Promise<std::string> readFile(const std::string& path, std::string encoding = "");
Promise<void> writeFile(const std::string& path, const std::string& data);
Promise<void> appendFile(const std::string& path, const std::string& data);
Promise<void> mkdir(const std::string& path, bool recursive = false);
Promise<Array<std::string>> readdir(const std::string& path);
Promise<FileStats> stat(const std::string& path);
Promise<void> unlink(const std::string& path);
Promise<void> writeFile(const std::string& path, const Chunk& data);
Promise<void> appendFile(const std::string& path, const Chunk& data);

// --- Node-parity path ops (Promise-valued; a failure rejects) -----------------
Promise<void> rename(const std::string& oldPath, const std::string& newPath);
Promise<void> truncate(const std::string& path, double len = 0);
Promise<void> utimes(const std::string& path, const ::cp3::runtime::date::Date& atime,
                     const ::cp3::runtime::date::Date& mtime);
Promise<void> utimes(const std::string& path, double atimeSeconds, double mtimeSeconds);
Promise<void> utimes(const std::string& path, const ::cp3::runtime::date::Date& atime,
                     double mtimeSeconds);
Promise<void> utimes(const std::string& path, double atimeSeconds,
                     const ::cp3::runtime::date::Date& mtime);
Promise<void> chmod(const std::string& path, double mode);
Promise<void> link(const std::string& existingPath, const std::string& newPath);
Promise<void> symlink(const std::string& target, const std::string& path);
Promise<std::string> readlink(const std::string& path);
Promise<std::string> realpath(const std::string& path);
Promise<std::string> mkdtemp(const std::string& prefix);
Promise<void> copyFile(const std::string& src, const std::string& dest, double mode = 0);
Promise<void> cp(const std::string& src, const std::string& dest, const CpOptions& options = CpOptions{});
Promise<void> rm(const std::string& path, const RmOptions& options = RmOptions{});
/// See the `rmSync` compatibility overload above.
template <typename OptionsArg>
Promise<void> rm(const std::string& path, const OptionsArg& optionsArg,
                 const RmOptions& options) {
    rmSync(path, optionsArg, options);
    co_return;
}
Promise<void> rmdir(const std::string& path);
Promise<void> access(const std::string& path, double mode = 0);
Promise<FileStats> lstat(const std::string& path);
Promise<Array<Dirent>> readdir(const std::string& path, bool withFileTypes);
Promise<Statfs> statfs(const std::string& path);
Promise<void> fsync(const std::string& path);
Promise<void> fdatasync(const std::string& path);
Promise<Array<std::string>> glob(const std::string& pattern, const std::string& cwd = "");
Promise<Array<std::string>> glob(const Array<std::string>& patterns, const std::string& cwd = "");

// =============================================================================
// ReadStream (`fs.readFileStream`)
// =============================================================================
/// Genuine chunked reads: the pump starts at the first `on(...)` registration
/// and posts one read per microtask, so the event loop must be driven (codegen
/// sets needsEventLoop_ for every stream use). Documented events:
///   "data"  -> chunk: Chunk   (default chunk size 64 KiB)
///   "end"   -> no arguments
///   "error" -> message: string (the rendered `Thrown`; a real Error type is a
///              later wave). With no "error" listener the pump throws from its
///              microtask, which terminates the program like an uncaught event.
class ReadStream {
public:
    /// Internal: created by `readFileStream` only.
    explicit ReadStream(std::shared_ptr<detail::ReadStreamImpl> impl);

    /// `"data"`: the chunk is the std/buffer `Buffer`.
    void on(const std::string& event, std::function<void(Chunk)> handler) const;
    /// `"error"`: the message is the rendered `Thrown` text.
    void on(const std::string& event, std::function<void(std::string)> handler) const;
    /// `"end"`, or a listener that ignores its payload.
    void on(const std::string& event, std::function<void()> handler) const;

private:
    std::shared_ptr<detail::ReadStreamImpl> impl_;
};

/// `fs.readFileStream(path, chunkSize?)`; 0 (the default) means 64 KiB.
/// `chunkSize` is the exact `u64` file-size quantity (cast to `number` at the
/// call site in a TypeScript project, like `FileStats.size`).
ReadStream readFileStream(const std::string& path, std::uint64_t chunkSize = 0);
/// Node alias of `readFileStream`.
ReadStream createReadStream(const std::string& path, std::uint64_t chunkSize = 0);

// =============================================================================
// WriteStream (`fs.writeFileStream`)
// =============================================================================
/// `write(chunk)` appends bytes and `end()` closes the file. The destination
/// is opened (truncated) lazily at the first write/end, so an `"error"`
/// listener registered right after creation still observes an open failure.
/// The only documented event is "error" (message: string); with no listener a
/// failure throws from the call site.
class WriteStream {
public:
    /// Internal: created by `writeFileStream` only.
    explicit WriteStream(std::shared_ptr<detail::WriteStreamImpl> impl);

    void write(const std::string& chunk) const;
    void write(const Chunk& chunk) const;
    void end() const;
    void on(const std::string& event, std::function<void(std::string)> handler) const;
    void on(const std::string& event, std::function<void()> handler) const;

private:
    std::shared_ptr<detail::WriteStreamImpl> impl_;
};

WriteStream writeFileStream(const std::string& path);
/// Node alias of `writeFileStream`.
WriteStream createWriteStream(const std::string& path);

// =============================================================================
// FsWatcher (`fs.watch`)
// =============================================================================
/// `fs.watch(path, callback)`: watches `path` (a file or a directory) and
/// invokes `callback(eventType, filename)` on every change. `eventType` is
/// "change" (content/metadata) or "rename" (file created/deleted/moved);
/// `filename` is the entry name relative to a watched directory, or "" when
/// the platform does not report one (always "" for a single-file watch on
/// some platforms). `close()` stops delivery and is idempotent. The watcher
/// keeps the event loop alive (pending work) until closed. Backend: libuv
/// `uv_fs_event` on the shared per-thread loop (src/std/fs/runtime_watch.cpp).
class FsWatcher {
public:
    /// Internal: created by `watch` only.
    explicit FsWatcher(std::shared_ptr<detail::FsWatcherImpl> impl);
    ~FsWatcher();  // closes (idempotent) so a dropped watcher releases its retain

    /// Stops delivering events. Idempotent; safe to call twice.
    void close() const;

private:
    std::shared_ptr<detail::FsWatcherImpl> impl_;
};

/// `fs.watch(path, callback)`; throws `Thrown` when the path cannot be
/// watched (e.g. it does not exist). Event-callback errors during running
/// cannot be reported (there is no "error" listener surface) and are dropped.
FsWatcher watch(const std::string& path,
                std::function<void(std::string eventType, std::string filename)> callback);

// =============================================================================
// Dir (`fs.opendirSync` / `await fs.opendir`)
// =============================================================================
/// A snapshot directory handle: the entries are collected (sorted) at open
/// time. `read()` resolves with ALL remaining entries on the first call and
/// empty arrays afterwards (a documented simplification of Node's paged
/// reads); `close()` is idempotent. Reading a closed Dir rejects.
class Dir {
public:
    /// Internal: created by `opendirSync`/`opendir` only (also the empty
    /// handle a default-constructed value carries).
    Dir() = default;
    explicit Dir(std::shared_ptr<detail::DirImpl> impl);

    Promise<Array<Dirent>> read() const;
    Promise<void> close() const;

private:
    std::shared_ptr<detail::DirImpl> impl_;
};

Dir opendirSync(const std::string& path);
Promise<Dir> opendir(const std::string& path);

// =============================================================================
// FileHandle (`fs.openSync` / `await fs.open`)
// =============================================================================
/// An open file (a shared `FILE*` handle; copies alias the same handle,
/// like a Node FileHandle object). Every operation is Promise-valued except
/// the stream factories, and every operation on a closed handle rejects
/// with a "closed" `Thrown`. Semantics pinned against Node:
///
///   * `read(length, position)` / `write(data, position)`: an explicit
///     `position >= 0` leaves the shared file offset unchanged (the
///     position is saved and restored around the positioned transfer,
///     matching Node's `pread`/`pwrite`); `position < 0` (the default)
///     transfers at - and advances - the current offset. `read` with a
///     negative length reads to EOF.
///   * `readFile()` reads from the CURRENT offset to EOF (Node does not
///     rewind a handle) and leaves the offset at EOF.
///   * `writeFile(data)` writes at the current offset and does NOT
///     truncate, so bytes past the written data survive.
///   * `truncate(len)` resizes at the current handle (no position change
///     guarantee beyond the platform call).
///   * `createReadStream()` / `createWriteStream()` share this handle's
///     `FILE*` (and its offset) with the stream pump; closing the handle
///     while a stream is live is not supported.
///
/// Flag strings map to fopen modes: r/rs/sr->rb, r+->rb+, w->wb, w+->wb+,
/// a->ab, a+ / as->ab+ ("as" is append+sync in Node; cp3 maps it to the
/// append-update mode and relies on `sync()` for durability - noted
/// deviation), wx/x->wb with O_EXCL, ax->ab with O_EXCL. The numeric form
/// takes the platform O_* bits (access mask + O_CREAT/O_EXCL/O_TRUNC/
/// O_APPEND/O_SYNC) and derives an equivalent fopen mode. `mode` is the
/// creation permission mode, honoured through the underlying open call.
class FileHandle {
public:
    /// Internal: created by `openSync`/`open` only (also the empty handle
    /// a default-constructed value carries; its operations reject).
    FileHandle() = default;
    explicit FileHandle(std::shared_ptr<detail::FileHandleImpl> impl);

    Promise<Chunk> read(double length = 65536.0, double position = -1) const;
    Promise<double> write(const std::string& data, double position = -1) const;
    Promise<double> write(const Chunk& data, double position = -1) const;
    Promise<Chunk> readFile() const;
    Promise<void> writeFile(const std::string& data) const;
    Promise<void> writeFile(const Chunk& data) const;
    Promise<void> truncate(double len = 0) const;
    Promise<void> sync() const;
    Promise<void> datasync() const;
    Promise<FileStats> stat() const;
    Promise<void> close() const;
    ReadStream createReadStream() const;
    WriteStream createWriteStream() const;

private:
    std::shared_ptr<detail::FileHandleImpl> impl_;
};

FileHandle openSync(const std::string& path, const std::string& flags = "r", double mode = 0);
FileHandle openSync(const std::string& path, double flags, double mode = 0);
Promise<FileHandle> open(const std::string& path, const std::string& flags = "r", double mode = 0);
Promise<FileHandle> open(const std::string& path, double flags, double mode = 0);

// =============================================================================
// FsConstants (`fs.constants`)
// =============================================================================
/// The Node `fs.constants` values used by this surface. F_OK/R_OK/W_OK/X_OK
/// are the access() modes; the O_* values come from the platform headers
/// (0 when the platform has no such flag, e.g. O_SYNC on Windows); the
/// COPYFILE_* values are Node's copyFile mode bits.
struct FsConstants {
    int F_OK = 0;
    int R_OK = 4;
    int W_OK = 2;
    int X_OK = 1;
    int O_RDONLY = 0;
    int O_WRONLY = 0;
    int O_RDWR = 0;
    int O_CREAT = 0;
    int O_EXCL = 0;
    int O_TRUNC = 0;
    int O_APPEND = 0;
    int O_SYNC = 0;
    int COPYFILE_EXCL = 1;
    int COPYFILE_FICLONE = 2;
    int COPYFILE_FICLONE_FORCE = 4;
};

/// `fs.constants` (the codegen calls this factory).
inline FsConstants constants() {
    FsConstants out;
    out.O_RDONLY = detail::fsO_RDONLY;
    out.O_WRONLY = detail::fsO_WRONLY;
    out.O_RDWR = detail::fsO_RDWR;
    out.O_CREAT = detail::fsO_CREAT;
    out.O_EXCL = detail::fsO_EXCL;
    out.O_TRUNC = detail::fsO_TRUNC;
    out.O_APPEND = detail::fsO_APPEND;
    out.O_SYNC = detail::fsO_SYNC;
    return out;
}

}  // namespace cp3::runtime::fs
