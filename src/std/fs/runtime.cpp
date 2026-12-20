// =============================================================================
// src/std/fs/runtime.cpp - `std/fs` implementation (cp3/std/fs.hpp).
//
// OWNERSHIP: the std/fs family (src/std/fs/**). One TU, compiled and linked only
// when a program imports "std/fs" (src/std/fs/native.hpp, D68).
//
// Backend: the C++ standard library (`std::filesystem` + `std::fstream`) for
// the synchronous work, plus libuv's thread pool for the async forms. Every
// failure surfaces as `Thrown::make(<plain message>)`: the sync functions
// throw it, the offloaded async functions run the same sync body on the
// libuv pool and settle their promise with the same `Thrown` (see `runFsWork`
// below), and the streams report it through "error" (or throw from the pump
// when no listener is attached).
//
// The read pump (ReadStreamImpl) is genuinely chunked: one binary read per
// event-loop microtask, started at the first `on(...)` registration. The write
// side opens the destination lazily and writes synchronously, so `end()` is a
// flush + close.
// =============================================================================
#include "cp3/std/fs.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <uv.h>

// The O_*/access macros (also redefined by uv/win.h) would expand the
// FsConstants member accesses below.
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

#include "cp3/async/eventloop.hpp"
#include "cp3/async/uv_loop.hpp"

namespace cp3::runtime::fs {

namespace {

constexpr std::size_t kDefaultChunkSize = 64u * 1024u;

[[noreturn]] void fail(const std::string& message) { throw Thrown::make(message); }

/// The cp3 string is UTF-8; `std::filesystem::path` from a `u8string` keeps it
/// byte-exact on every platform (the plain narrow ctor would use the ANSI code
/// page on Windows).
std::filesystem::path toPath(const std::string& path) {
    return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

/// `FileStats.modifiedAt` as milliseconds since the epoch. There is no
/// portable `clock_cast` on every toolchain, so the file time is shifted by the
/// current difference of the file and system clocks (the classic offset trick).
/// Used only by the no-libuv fallback in `statPathImpl` and `utimes` below.
std::int64_t modifiedMillis(std::filesystem::file_time_type when) {
    const auto offset =
        std::chrono::duration_cast<std::chrono::system_clock::duration>(
            when - std::filesystem::file_time_type::clock::now());
    const auto system = std::chrono::system_clock::now() + offset;
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               system.time_since_epoch())
        .count();
}

/// The inverse of `modifiedMillis` (the utimes fallback): epoch milliseconds
/// to a `file_time_type` via the same clock-offset trick.
std::filesystem::file_time_type fileTimeFromMillis(std::int64_t ms) {
    const auto systemTarget = std::chrono::system_clock::time_point{} +
        std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::milliseconds(ms));
    const auto delta = std::chrono::duration_cast<
        std::filesystem::file_time_type::duration>(
        systemTarget - std::chrono::system_clock::now());
    return std::filesystem::file_time_type::clock::now() + delta;
}

/// A `std::filesystem::path` back to the cp3 UTF-8 string (byte-exact on
/// Windows, where the narrow `string()` conversion would use the ANSI page).
std::string fromPath(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

#if defined(_WIN32)
std::wstring widePath(const std::string& path) { return toPath(path).wstring(); }
std::wstring wideMode(const char* mode) {
    std::wstring out;
    for (const char* p = mode; *p != '\0'; ++p) out.push_back(static_cast<wchar_t>(*p));
    return out;
}
#endif

/// `fopen` with a UTF-8 path on every platform (wide API on Windows).
FILE* fopenUtf8(const std::string& path, const char* mode) {
#if defined(_WIN32)
    return ::_wfopen(widePath(path).c_str(), wideMode(mode).c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

int fdOf(FILE* fp) {
#if defined(_WIN32)
    return ::_fileno(fp);
#else
    return ::fileno(fp);
#endif
}

/// Flush + sync a descriptor (`fsync`/`fdatasync`); Windows has only the
/// `_commit` form, which serves both.
bool syncFd(int fd, bool dataOnly) {
#if defined(_WIN32)
    (void)dataOnly;
    return ::_commit(fd) == 0;
#else
    return dataOnly ? (::fdatasync(fd) == 0) : (::fsync(fd) == 0);
#endif
}

/// Resize an open stream (`ftruncate` / `_chsize_s` after a flush).
bool truncateStream(FILE* fp, std::uint64_t len) {
    if (std::fflush(fp) != 0) return false;
#if defined(_WIN32)
    return ::_chsize_s(fdOf(fp), static_cast<std::int64_t>(len)) == 0;
#else
    return ::ftruncate(fdOf(fp), static_cast<off_t>(len)) == 0;
#endif
}

/// A validated non-negative byte count/length from a cp3 `number`.
std::uint64_t checkedCount(double value, const char* what) {
    if (std::isnan(value) || value < 0.0 ||
        value > static_cast<double>(std::numeric_limits<std::uint64_t>::max())) {
        fail(std::string(what) + ": length out of range");
    }
    return static_cast<std::uint64_t>(std::trunc(value));
}

int checkedMode(double value, const char* what) {
    if (std::isnan(value) || value < 0.0 || value > 2147483647.0) {
        fail(std::string(what) + ": mode out of range");
    }
    return static_cast<int>(std::trunc(value));
}

/// The shared libuv loop (the `fs.watch` plumbing), or null when it could
/// not be initialised - the few callers below then take their stdlib
/// fallback, which is documented on each.
uv_loop_t* uvLoop() {
    ::cp3::runtime::uv::ensureLoop();
    return static_cast<uv_loop_t*>(::cp3::runtime::uv::loopHandle());
}

std::int64_t uvTimespecMillis(long sec, long nsec) {
    return static_cast<std::int64_t>(sec) * 1000 +
           static_cast<std::int64_t>(nsec) / 1000000;
}

/// `uv_stat_t` -> `FileStats`. The `st_mode` type bits use the traditional
/// octal values (0170000 mask; 0100000 regular, 0040000 directory, 0120000
/// link), which libuv fills identically on Windows and POSIX.
FileStats fileStatsFromUv(const uv_stat_t& st) {
    FileStats out;
    const unsigned type = static_cast<unsigned>(st.st_mode) & 0170000u;
    out.isFile = type == 0100000u;
    out.isDirectory = type == 0040000u;
    out.isSymbolicLink = type == 0120000u;
    out.size = static_cast<std::uint64_t>(st.st_size);
    out.modifiedAt = ::cp3::runtime::date::Date{
        uvTimespecMillis(st.st_mtim.tv_sec, st.st_mtim.tv_nsec)};
    out.accessedAt = ::cp3::runtime::date::Date{
        uvTimespecMillis(st.st_atim.tv_sec, st.st_atim.tv_nsec)};
    out.createdAt = ::cp3::runtime::date::Date{
        uvTimespecMillis(st.st_birthtim.tv_sec, st.st_birthtim.tv_nsec)};
    return out;
}

/// `stat`/`lstat` by path. Primary route: libuv's synchronous
/// `uv_fs_stat`/`uv_fs_lstat`, which carry atime + birth time. Fallback
/// (only when the libuv loop is unavailable): the platform `stat` family
/// for atime/ctime plus `last_write_time` for mtime - on POSIX `createdAt`
/// is then the metadata-change time, not a true birth time (deviation,
/// fallback only; the fs native row always links libuv).
FileStats statPathImpl(const std::string& path, bool linkItself) {
    if (uv_loop_t* loop = uvLoop()) {
        uv_fs_t req{};
        const int rc = linkItself ? uv_fs_lstat(loop, &req, path.c_str(), nullptr)
                                  : uv_fs_stat(loop, &req, path.c_str(), nullptr);
        const ssize_t result = uv_fs_get_result(&req);
        FileStats out;
        bool ok = false;
        if (rc == 0 && result == 0) {
            if (const uv_stat_t* st = uv_fs_get_statbuf(&req)) {
                out = fileStatsFromUv(*st);
                ok = true;
            }
        }
        const int errCode = rc != 0 ? rc : static_cast<int>(result);
        uv_fs_req_cleanup(&req);
        if (ok) return out;
        fail(std::string(linkItself ? "ENOENT: no such file or directory, lstat '"
                                    : "ENOENT: no such file or directory, stat '") +
             path + "': " + uv_strerror(errCode));
    }
    // Fallback (no libuv loop): platform stat for atime/ctime, stdlib for mtime.
    std::error_code ec;
    const std::filesystem::file_status st =
        linkItself ? std::filesystem::symlink_status(toPath(path), ec)
                   : std::filesystem::status(toPath(path), ec);
    if (ec || !std::filesystem::exists(st)) {
        fail("ENOENT: no such file or directory, stat '" + path + "'");
    }
    FileStats out;
    out.isFile = std::filesystem::is_regular_file(st);
    out.isDirectory = std::filesystem::is_directory(st);
    out.isSymbolicLink = std::filesystem::is_symlink(st);
    if (out.isFile) {
        std::error_code sizeEc;
        const std::uintmax_t size = std::filesystem::file_size(toPath(path), sizeEc);
        if (!sizeEc) {
            out.size = size > static_cast<std::uintmax_t>(
                                   std::numeric_limits<std::uint64_t>::max())
                           ? std::numeric_limits<std::uint64_t>::max()
                           : static_cast<std::uint64_t>(size);
        }
    }
    std::error_code timeEc;
    const std::filesystem::file_time_type modified =
        linkItself ? std::filesystem::last_write_time(toPath(path), timeEc)
                   : std::filesystem::last_write_time(toPath(path), timeEc);
    if (!timeEc) {
        out.modifiedAt = ::cp3::runtime::date::Date{modifiedMillis(modified)};
        out.accessedAt = out.modifiedAt;   // fallback only (see above)
        out.createdAt = out.modifiedAt;    // fallback only (see above)
    }
#if defined(_WIN32)
    struct _stati64 raw {};
    if (::_wstati64(widePath(path).c_str(), &raw) == 0) {
        out.accessedAt = ::cp3::runtime::date::Date{
            static_cast<std::int64_t>(raw.st_atime) * 1000};
        out.createdAt = ::cp3::runtime::date::Date{
            static_cast<std::int64_t>(raw.st_ctime) * 1000};
    }
#else
    struct stat raw {};
    const int rawRc = linkItself ? ::lstat(path.c_str(), &raw) : ::stat(path.c_str(), &raw);
    if (rawRc == 0) {
        out.accessedAt = ::cp3::runtime::date::Date{
            static_cast<std::int64_t>(raw.st_atim.tv_sec) * 1000 +
            static_cast<std::int64_t>(raw.st_atim.tv_nsec) / 1000000};
        out.createdAt = ::cp3::runtime::date::Date{
            static_cast<std::int64_t>(raw.st_ctim.tv_sec) * 1000 +
            static_cast<std::int64_t>(raw.st_ctim.tv_nsec) / 1000000};
    }
#endif
    return out;
}

/// `Dirent` kind flags from a lstat-like status (Node Dirent semantics).
Dirent direntFrom(const std::string& name, const std::filesystem::file_status& st) {
    Dirent out;
    out.name = name;
    out.isSymbolicLink = std::filesystem::is_symlink(st);
    out.isDirectory = std::filesystem::is_directory(st);
    out.isFile = std::filesystem::is_regular_file(st);
    return out;
}

/// Sorted Dirents of a directory (throws when it cannot be opened).
std::vector<Dirent> readDirEntries(const std::string& path) {
    std::error_code ec;
    std::filesystem::directory_iterator it(toPath(path), ec);
    if (ec) fail("ENOENT: no such file or directory, scandir '" + path + "'");
    std::vector<Dirent> entries;
    for (const std::filesystem::directory_entry& entry : it) {
        std::error_code stEc;
        const std::filesystem::file_status st = entry.symlink_status(stEc);
        entries.push_back(direntFrom(fromPath(entry.path().filename()), st));
    }
    std::sort(entries.begin(), entries.end(),
              [](const Dirent& a, const Dirent& b) { return a.name < b.name; });
    return entries;
}

}  // namespace

// =============================================================================
// Stream state
// =============================================================================
namespace detail {

struct FileHandleImpl {
    FILE* fp = nullptr;
    std::string path;
    bool closed = false;
    ~FileHandleImpl() {
        if (fp != nullptr && !closed) std::fclose(fp);
    }
};

struct DirImpl {
    std::string path;
    std::vector<Dirent> entries;
    std::size_t index = 0;
    bool closed = false;
};

struct ReadStreamImpl {
    ReadStreamImpl(std::string p, std::uint64_t c)
        : path(std::move(p)),
          chunkSize(c == 0 ? static_cast<std::uint64_t>(kDefaultChunkSize) : c) {}

    std::string path;
    std::uint64_t chunkSize;
    /// FileHandle-backed mode (createReadStream): pump `srcFp` instead of
    /// opening `path`; `keepAlive` owns the handle so the stream offsets
    /// share the FileHandle's. Null for path-based streams.
    FILE* srcFp = nullptr;
    std::shared_ptr<FileHandleImpl> keepAlive;
    std::ifstream in;
    bool started = false;
    bool finished = false;
    bool endDelivered = false;
    bool failed = false;
    std::function<void(Chunk)> onData;
    std::function<void()> onEnd;
    std::function<void(std::string)> onError;
};

struct WriteStreamImpl {
    explicit WriteStreamImpl(std::string p) : path(std::move(p)) {}

    std::string path;
    /// FileHandle-backed mode (createWriteStream): write `dstFp` instead of
    /// opening `path`; the handle owns the FILE* (flushed, never closed here).
    FILE* dstFp = nullptr;
    std::shared_ptr<FileHandleImpl> keepAlive;
    std::ofstream out;
    bool opened = false;
    bool closed = false;
    bool failed = false;
    std::function<void(std::string)> onError;
};

}  // namespace detail

// =============================================================================
// ReadStream internals
// =============================================================================
namespace {

/// Reports a read failure: an "error" listener receives the message, otherwise
/// the `Thrown` escapes (from the pump microtask, so it aborts the program the
/// way an uncaught Node 'error' event would).
void deliverReadError(const std::shared_ptr<detail::ReadStreamImpl>& impl,
                      const std::string& message) {
    impl->failed = true;
    if (impl->onError) {
        impl->onError(message);
        return;
    }
    throw Thrown::make(message);
}

void deliverEnd(const std::shared_ptr<detail::ReadStreamImpl>& impl) {
    if (!impl->finished || impl->endDelivered || !impl->onEnd) return;
    impl->endDelivered = true;
    impl->onEnd();
}

/// One chunk: read, hand "data" the bytes, then either deliver "end" (EOF) or
/// post the next pump turn so the loop is never blocked on file I/O.
void pumpRead(const std::shared_ptr<detail::ReadStreamImpl>& impl) {
    if (impl->failed || impl->finished) return;
    // `chunkSize` is u64 storage, but one `ifstream::read` takes a
    // `streamsize` count into a `size_t`-sized buffer: cap the allocation at
    // both maxima so a huge requested chunk never narrows to a negative
    // streamsize (realistic chunks are far below either limit).
    const std::uint64_t maxAlloc = std::min<std::uint64_t>(
        static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max()),
        static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()));
    const std::size_t allocSize =
        static_cast<std::size_t>(std::min(impl->chunkSize, maxAlloc));
    std::string chunk(allocSize, '\0');
    std::streamsize got = 0;
    if (impl->srcFp != nullptr) {
        const std::size_t n = std::fread(chunk.data(), 1, chunk.size(), impl->srcFp);
        got = static_cast<std::streamsize>(n);
        if (n == 0 && std::ferror(impl->srcFp)) {
            deliverReadError(impl, "EIO: read failed, '" + impl->path + "'");
            return;
        }
    } else {
        impl->in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        got = impl->in.gcount();
        if (impl->in.bad()) {
            deliverReadError(impl, "EIO: read failed, '" + impl->path + "'");
            return;
        }
    }
    if (got <= 0) {
        impl->finished = true;
        // Release the handle before "end" listeners run: Node has closed the fd
        // by then, and on Windows an end handler that unlinks the file or
        // reopens it for writing would otherwise hit a sharing violation.
        // A FileHandle-backed stream leaves its FILE* to the handle.
        if (impl->in.is_open()) impl->in.close();
        deliverEnd(impl);
        return;
    }
    chunk.resize(static_cast<std::size_t>(got));
    if (impl->onData) impl->onData(Chunk(std::move(chunk)));
    currentLoop().post([impl]() { pumpRead(impl); });
}

/// Opens the file on the first `on(...)` registration and posts the first pump
/// turn. The open failure is posted too, so a listener attached later in the
/// same synchronous block (the documented pattern) still observes it.
void startRead(const std::shared_ptr<detail::ReadStreamImpl>& impl) {
    if (impl->started) return;
    impl->started = true;
    if (impl->srcFp != nullptr) {  // FileHandle-backed: already open
        currentLoop().post([impl]() { pumpRead(impl); });
        return;
    }
    impl->in.open(toPath(impl->path), std::ios::binary);
    if (!impl->in) {
        const std::string message = "ENOENT: no such file, open '" + impl->path + "'";
        currentLoop().post([impl, message]() { deliverReadError(impl, message); });
        return;
    }
    currentLoop().post([impl]() { pumpRead(impl); });
}

}  // namespace

ReadStream::ReadStream(std::shared_ptr<detail::ReadStreamImpl> impl)
    : impl_(std::move(impl)) {}

void ReadStream::on(const std::string& event,
                    std::function<void(Chunk)> handler) const {
    if (event != "data") {
        fail("readFileStream: '" + event + "' is not a chunk event");
    }
    impl_->onData = std::move(handler);
    startRead(impl_);
}

void ReadStream::on(const std::string& event,
                    std::function<void(std::string)> handler) const {
    if (event != "error") {
        fail("readFileStream: '" + event + "' is not an error event");
    }
    impl_->onError = std::move(handler);
    startRead(impl_);
}

void ReadStream::on(const std::string& event, std::function<void()> handler) const {
    if (event == "data") {
        impl_->onData = [handler = std::move(handler)](Chunk) { handler(); };
    } else if (event == "error") {
        impl_->onError = [handler = std::move(handler)](std::string) { handler(); };
    } else if (event == "end") {
        impl_->onEnd = std::move(handler);
    } else {
        fail("readFileStream: unknown event '" + event + "'");
    }
    startRead(impl_);
    if (event == "end") deliverEnd(impl_);
}

ReadStream readFileStream(const std::string& path, std::uint64_t chunkSize) {
    return ReadStream(std::make_shared<detail::ReadStreamImpl>(path, chunkSize));
}

// =============================================================================
// WriteStream internals
// =============================================================================
namespace {

void deliverWriteError(const std::shared_ptr<detail::WriteStreamImpl>& impl,
                       const std::string& message) {
    impl->failed = true;
    if (impl->onError) {
        impl->onError(message);
        return;
    }
    throw Thrown::make(message);
}

/// Lazily open (truncate) the destination at the first write/end.
void ensureWriteOpen(const std::shared_ptr<detail::WriteStreamImpl>& impl) {
    if (impl->opened || impl->failed) return;
    impl->opened = true;
    if (impl->dstFp != nullptr) return;  // FileHandle-backed: already open
    impl->out.open(toPath(impl->path), std::ios::binary | std::ios::trunc);
    if (!impl->out) {
        deliverWriteError(impl,
                          "ENOENT: no such file or directory, open '" + impl->path + "'");
    }
}

void writeChunk(const std::shared_ptr<detail::WriteStreamImpl>& impl,
                std::string_view chunk) {
    ensureWriteOpen(impl);
    if (impl->failed) return;
    if (impl->closed) {
        deliverWriteError(impl, "ERR_STREAM_WRITE_AFTER_END: '" + impl->path + "'");
        return;
    }
    if (impl->dstFp != nullptr) {
        const std::size_t n = std::fwrite(chunk.data(), 1, chunk.size(), impl->dstFp);
        std::fflush(impl->dstFp);
        if (n != chunk.size() || std::ferror(impl->dstFp)) {
            deliverWriteError(impl, "EIO: write failed, '" + impl->path + "'");
        }
        return;
    }
    impl->out.write(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    impl->out.flush();
    if (!impl->out) {
        deliverWriteError(impl, "EIO: write failed, '" + impl->path + "'");
    }
}

void endWrite(const std::shared_ptr<detail::WriteStreamImpl>& impl) {
    ensureWriteOpen(impl);
    if (impl->failed || impl->closed) return;
    impl->closed = true;
    if (impl->dstFp != nullptr) {  // handle owns the FILE*: flush only
        if (std::fflush(impl->dstFp) != 0 || std::ferror(impl->dstFp)) {
            deliverWriteError(impl, "EIO: close failed, '" + impl->path + "'");
        }
        return;
    }
    impl->out.close();
    if (!impl->out) {
        deliverWriteError(impl, "EIO: close failed, '" + impl->path + "'");
    }
}

}  // namespace

WriteStream::WriteStream(std::shared_ptr<detail::WriteStreamImpl> impl)
    : impl_(std::move(impl)) {}

void WriteStream::write(const std::string& chunk) const { writeChunk(impl_, chunk); }

// `write(chunk: Buffer)`: the buffer's bytes, same path as a string chunk.
void WriteStream::write(const Chunk& chunk) const { writeChunk(impl_, chunk.view()); }

void WriteStream::end() const { endWrite(impl_); }

void WriteStream::on(const std::string& event,
                     std::function<void(std::string)> handler) const {
    if (event != "error") fail("writeFileStream: unknown event '" + event + "'");
    impl_->onError = std::move(handler);
}

void WriteStream::on(const std::string& event, std::function<void()> handler) const {
    if (event != "error") fail("writeFileStream: unknown event '" + event + "'");
    impl_->onError = [handler = std::move(handler)](std::string) { handler(); };
}

WriteStream writeFileStream(const std::string& path) {
    return WriteStream(std::make_shared<detail::WriteStreamImpl>(path));
}

namespace {

/// Bulk size for the streaming (non-probed) sync-read path and for draining
/// a file that grew past its probed size: larger than the 64 KiB stream
/// chunk, small enough to reuse without a large memset on short reads.
constexpr std::size_t kBulkIoChunkSize = 256u * 1024u;
/// A size probe is trusted for one up-front allocation only up to here;
/// above it the read streams in bulk chunks, so the allocation grows only
/// with bytes actually read (a lying/huge size never forces a huge alloc).
constexpr std::uint64_t kMaxBulkAllocSize = 64ull * 1024ull * 1024ull;

bool seekStream(FILE* fp, std::int64_t pos, int whence) {
#if defined(_WIN32)
    return ::_fseeki64(fp, static_cast<long long>(pos), whence) == 0;
#else
    return ::fseeko(fp, static_cast<off_t>(pos), whence) == 0;
#endif
}

std::int64_t tellStream(FILE* fp) {
#if defined(_WIN32)
    return static_cast<std::int64_t>(::_ftelli64(fp));
#else
    return static_cast<std::int64_t>(::ftello(fp));
#endif
}

/// Reads from `fp` at its current position into `out`: through EOF when
/// `toEof`, otherwise at most `want` bytes. Returns false iff the stream
/// error indicator is (or was, before the size probe's seeks clear it) set;
/// a short/EOF read is success, exactly as the previous chunk loops treated
/// it. The caller owns positioning and error mapping.
///
/// Fast path: one size probe (seek-end + seek-back, both metadata-only)
/// sizes a single allocation that `fread` fills directly - no 64 KiB
/// scratch buffer, no per-chunk `append` copy, no growth reallocations.
/// Reading exactly the probed size does not set the EOF indicator, so a
/// fully-read exact block is followed by a drain loop: it costs one EOF
/// `fread` on a static file and covers files that grew after the probe and
/// size-0 files with content (procfs), preserving the old read-to-EOF
/// result in both cases. Non-seekable streams (and probes above
/// `kMaxBulkAllocSize`) fall back to bulk-chunk appends.
template <class String>
bool readStreamRange(FILE* fp, String& out, bool toEof, std::uint64_t want) {
    const bool hadError = std::ferror(fp) != 0;
    std::uint64_t exactSize = 0;
    bool haveExactSize = false;
    const std::int64_t startPos = tellStream(fp);
    if (startPos >= 0 && seekStream(fp, 0, SEEK_END)) {
        const std::int64_t endPos = tellStream(fp);
        if (endPos >= startPos && seekStream(fp, startPos, SEEK_SET)) {
            const std::uint64_t remaining =
                static_cast<std::uint64_t>(endPos - startPos);
            exactSize = toEof ? remaining : std::min(want, remaining);
            haveExactSize = exactSize <= kMaxBulkAllocSize;
        } else {
            seekStream(fp, startPos, SEEK_SET);  // best-effort restore
        }
    }
    if (haveExactSize) {
        out.resize_and_overwrite(
            static_cast<std::size_t>(exactSize),
            [fp](char* dst, std::size_t n) -> std::size_t {
                std::size_t got = 0;
                while (got < n) {
                    const std::size_t r = std::fread(dst + got, 1, n - got, fp);
                    if (r == 0) break;
                    got += r;
                }
                return got;
            });
        if (std::ferror(fp) == 0 && std::feof(fp) == 0 &&
            (toEof || static_cast<std::uint64_t>(out.size()) < want)) {
            // Usually we are already exactly at EOF. Probe one byte before
            // allocating a bulk scratch buffer; a zero-size seekable
            // virtual file or a growing file can still produce data here.
            const int first = std::fgetc(fp);
            if (first == EOF) return !hadError && std::ferror(fp) == 0;
            const char firstByte = static_cast<char>(static_cast<unsigned char>(first));
            if (!toEof && want - static_cast<std::uint64_t>(out.size()) == 1) {
                out.push_back(firstByte);
                return !hadError && std::ferror(fp) == 0;
            }
            std::string scratch(kBulkIoChunkSize, '\0');
            scratch[0] = firstByte;
            std::size_t prefix = 1;
            while (toEof || static_cast<std::uint64_t>(out.size()) < want) {
                std::size_t asking = scratch.size();
                if (!toEof) {
                    asking = static_cast<std::size_t>(std::min<std::uint64_t>(
                        scratch.size(),
                        want - static_cast<std::uint64_t>(out.size())));
                }
                const std::size_t n = prefix +
                    std::fread(scratch.data() + prefix, 1, asking - prefix, fp);
                if (n > 0) out.append(scratch.data(), n);
                if (n < asking) break;
                prefix = 0;
            }
        }
        return !hadError && std::ferror(fp) == 0;
    }
    const std::size_t chunkSize =
        toEof ? kBulkIoChunkSize
              : static_cast<std::size_t>(
                    std::min<std::uint64_t>(want, kBulkIoChunkSize));
    std::string scratch(chunkSize, '\0');
    std::uint64_t gotTotal = 0;
    while (toEof || gotTotal < want) {
        std::size_t asking = scratch.size();
        if (!toEof) {
            asking = static_cast<std::size_t>(
                std::min<std::uint64_t>(scratch.size(), want - gotTotal));
        }
        const std::size_t n = std::fread(scratch.data(), 1, asking, fp);
        if (n > 0) {
            out.append(scratch.data(), n);
            gotTotal += n;
        }
        if (n < asking) break;
    }
    return !hadError && std::ferror(fp) == 0;
}

/// Whole-buffer write+flush through a fresh `FILE*` (truncate or append).
/// Same open/write error messages as the previous `ofstream` forms, and
/// close errors stay ignored there too (the flush is the checked point).
/// Taking a view lets the `Chunk` overloads pass their bytes in place
/// instead of materialising a `bytes()` copy first.
void writeFileBytesSync(const std::string& path, std::string_view bytes,
                        bool append) {
    FILE* fp = fopenUtf8(path, append ? "ab" : "wb");
    if (fp == nullptr) {
        fail("ENOENT: no such file or directory, open '" + path + "'");
    }
    bool ok = true;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const std::size_t n =
            std::fwrite(bytes.data() + offset, 1, bytes.size() - offset, fp);
        if (n == 0) {
            ok = false;
            break;
        }
        offset += n;
    }
    if (ok && std::fflush(fp) != 0) ok = false;
    std::fclose(fp);
    if (!ok) fail("EIO: write failed, '" + path + "'");
}

}  // namespace

// =============================================================================
// Sync surface
// =============================================================================
std::string readFileSync(const std::string& path, std::string encoding) {
    (void)encoding;  // SEAM (encoding): utf8 only; see cp3/std/fs.hpp.
    FILE* fp = fopenUtf8(path, "rb");
    if (fp == nullptr) fail("ENOENT: no such file, open '" + path + "'");
    std::string data;
    const bool ok = readStreamRange(fp, data, true, 0);
    std::fclose(fp);
    if (!ok) fail("EIO: read failed, '" + path + "'");
    return data;
}

void writeFileSync(const std::string& path, const std::string& data) {
    writeFileBytesSync(path, data, false);
}

void appendFileSync(const std::string& path, const std::string& data) {
    writeFileBytesSync(path, data, true);
}

bool existsSync(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(toPath(path), ec);
}

void mkdirSync(const std::string& path, bool recursive) {
    std::error_code ec;
    if (recursive) {
        std::filesystem::create_directories(toPath(path), ec);
        if (ec) fail("EACCES: mkdir failed, '" + path + "': " + ec.message());
        return;
    }
    const bool created = std::filesystem::create_directory(toPath(path), ec);
    if (ec) fail("EACCES: mkdir failed, '" + path + "': " + ec.message());
    if (!created) fail("EEXIST: file already exists, mkdir '" + path + "'");
}

Array<std::string> readdirSync(const std::string& path) {
    std::error_code ec;
    std::filesystem::directory_iterator it(toPath(path), ec);
    if (ec) fail("ENOENT: no such file or directory, scandir '" + path + "'");
    std::vector<std::string> names;
    for (const std::filesystem::directory_entry& entry : it) {
        names.push_back(fromPath(entry.path().filename()));
    }
    std::sort(names.begin(), names.end());  // docs leave the order unspecified
    return makeArray(std::move(names));
}

FileStats statSync(const std::string& path) { return statPathImpl(path, false); }

void unlinkSync(const std::string& path) {
    std::error_code ec;
    // `std::filesystem::remove` also removes empty directories; `unlink` must
    // not (Node raises EISDIR/EPERM), so directories are rejected up front.
    if (std::filesystem::is_directory(toPath(path), ec)) {
        fail("EPERM: operation not permitted, unlink '" + path + "'");
    }
    ec.clear();
    const bool removed = std::filesystem::remove(toPath(path), ec);
    if (ec) fail("EACCES: unlink failed, '" + path + "': " + ec.message());
    if (!removed) fail("ENOENT: no such file or directory, unlink '" + path + "'");
}

// =============================================================================
// Async surface: the sync bodies run on the libuv thread pool
// =============================================================================
namespace {

// Async fs offload: `work` is the unchanged sync body, queued with
// `uv_queue_work` so the blocking `std::fstream`/`std::filesystem` call runs
// on a libuv pool thread instead of the loop thread. Settlement happens in
// the after-work callback, which libuv runs on the loop thread that owns the
// uv loop, so promise continuations keep their usual microtask order; the
// loop is retained for the duration (`retainExternal`/`releaseExternal`,
// released only after settling) so `run()` cannot drain before completion.
// A throw from the body boxes into the rejection exactly as the previous
// coroutine `unhandled_exception` did (`Thrown` verbatim, `std::exception`
// by `what()`, anything else via `fromCurrentException`). Sequential awaits
// keep their order because each awaited op settles before its continuation
// starts the next one; concurrent ops on one path may complete in pool
// order, as with any genuinely async fs API.
//
// Deliberately NOT offloaded here:
//   * stat/lstat/utimes/chmod/statfs - their sync bodies already issue a
//     single synchronously-completing `uv_fs_*` call on the loop thread;
//     running that on a pool thread would call `uv_fs_*` with the loop owned
//     by another thread, which the vendored libuv headers do not promise.
//   * FileHandle methods and the streams - they share one `FILE*`/
//     `std::ifstream` offset whose eager serialisation is observable
//     (positioned reads restore the shared offset); the read pump already
//     yields the loop between chunks.
template <class T>
struct FsWorkValue {
    T value{};
};
template <>
struct FsWorkValue<void> {};

template <class T>
struct FsWorkJob {
    uv_work_t req{};
    Promise<T> promise;
    std::function<T()> work;
    FsWorkValue<T> result;
    Thrown error;
    bool failed = false;
};

template <class T>
void fsWorkMain(uv_work_t* req) {
    auto* job = static_cast<FsWorkJob<T>*>(req->data);
    try {
        if constexpr (std::is_void_v<T>) {
            job->work();
        } else {
            job->result.value = job->work();
        }
    } catch (const Thrown& thrown) {
        job->failed = true;
        job->error = thrown;
    } catch (const std::exception& ex) {
        job->failed = true;
        job->error = Thrown::make(std::string(ex.what()));
    } catch (...) {
        job->failed = true;
        job->error = Thrown::fromCurrentException();
    }
}

template <class T>
void fsWorkDone(uv_work_t* req, int status) {
    auto* job = static_cast<FsWorkJob<T>*>(req->data);
    if (job->failed) {
        job->promise.rejectWith(job->error);
    } else if (status != 0) {
        job->promise.rejectWith(Thrown::make(std::string(uv_strerror(status))));
    } else if constexpr (std::is_void_v<T>) {
        job->promise.fulfill();
    } else {
        job->promise.fulfill(std::move(job->result.value));
    }
    currentLoop().releaseExternal();
    delete job;
}

template <class T, class Work>
Promise<T> runFsWork(Work&& work) {
    std::function<T()> fn(std::forward<Work>(work));
    auto runInline = [&fn]() -> Promise<T> {
        Promise<T> promise = Promise<T>::pending();
        try {
            if constexpr (std::is_void_v<T>) {
                fn();
                promise.fulfill();
            } else {
                promise.fulfill(fn());
            }
        } catch (const Thrown& thrown) {
            promise.rejectWith(thrown);
        } catch (const std::exception& ex) {
            promise.rejectWith(Thrown::make(std::string(ex.what())));
        } catch (...) {
            promise.rejectWith(Thrown::fromCurrentException());
        }
        return promise;
    };
    uv_loop_t* loop = uvLoop();
    if (loop == nullptr) return runInline();
    auto* job = new FsWorkJob<T>();
    job->work = fn;
    job->promise = Promise<T>::pending();
    job->req.data = job;
    EventLoop& loopRef = currentLoop();
    loopRef.retainExternal();
    const int rc = uv_queue_work(loop, &job->req, &fsWorkMain<T>, &fsWorkDone<T>);
    if (rc != 0) {
        loopRef.releaseExternal();
        delete job;
        return runInline();
    }
    return job->promise;
}

}  // namespace

Promise<std::string> readFile(const std::string& path, std::string encoding) {
    return runFsWork<std::string>(
        [path, encoding]() { return readFileSync(path, encoding); });
}

Promise<void> writeFile(const std::string& path, const std::string& data) {
    return runFsWork<void>([path, data]() { writeFileSync(path, data); });
}

Promise<void> appendFile(const std::string& path, const std::string& data) {
    return runFsWork<void>([path, data]() { appendFileSync(path, data); });
}

Promise<void> mkdir(const std::string& path, bool recursive) {
    return runFsWork<void>([path, recursive]() { mkdirSync(path, recursive); });
}

Promise<Array<std::string>> readdir(const std::string& path) {
    return runFsWork<Array<std::string>>(
        [path]() { return readdirSync(path); });
}

Promise<FileStats> stat(const std::string& path) { co_return statSync(path); }

Promise<void> unlink(const std::string& path) {
    return runFsWork<void>([path]() { unlinkSync(path); });
}

Promise<void> writeFile(const std::string& path, const Chunk& data) {
    // Snapshot the bytes at call time (the previous eager form read them
    // synchronously); a Buffer aliases mutable storage, so the pool thread
    // must not observe later mutations through the alias.
    std::string snapshot = data.bytes();
    return runFsWork<void>(
        [path, bytes = std::move(snapshot)]() { writeFileSync(path, bytes); });
}

Promise<void> appendFile(const std::string& path, const Chunk& data) {
    std::string snapshot = data.bytes();
    return runFsWork<void>(
        [path, bytes = std::move(snapshot)]() { appendFileSync(path, bytes); });
}

// =============================================================================
// FS completion: Buffer write helpers + stream aliases
// =============================================================================
void writeFileSync(const std::string& path, const Chunk& data) {
    writeFileBytesSync(path, data.view(), false);
}

void appendFileSync(const std::string& path, const Chunk& data) {
    writeFileBytesSync(path, data.view(), true);
}

ReadStream createReadStream(const std::string& path, std::uint64_t chunkSize) {
    return readFileStream(path, chunkSize);
}

WriteStream createWriteStream(const std::string& path) { return writeFileStream(path); }

// =============================================================================
// FS completion: path ops (sync)
// =============================================================================
void renameSync(const std::string& oldPath, const std::string& newPath) {
    std::error_code ec;
    std::filesystem::rename(toPath(oldPath), toPath(newPath), ec);
    if (ec) {
        fail("EACCES: rename failed, '" + oldPath + "' -> '" + newPath +
             "': " + ec.message());
    }
}

void truncateSync(const std::string& path, double len) {
    const std::uint64_t size = checkedCount(len, "truncate");
    FILE* fp = fopenUtf8(path, "r+b");
    if (fp == nullptr) fail("ENOENT: no such file, truncate '" + path + "'");
    const bool ok = truncateStream(fp, size);
    std::fclose(fp);
    if (!ok) fail("EIO: truncate failed, '" + path + "'");
}

namespace {

void utimesSecondsImpl(const std::string& path, double atimeSeconds, double mtimeSeconds) {
    if (uv_loop_t* loop = uvLoop()) {
        uv_fs_t req{};
        const int rc = uv_fs_utime(loop, &req, path.c_str(), atimeSeconds, mtimeSeconds, nullptr);
        const ssize_t result = uv_fs_get_result(&req);
        const int errCode = rc != 0 ? rc : static_cast<int>(result);
        uv_fs_req_cleanup(&req);
        if (rc == 0 && result == 0) return;
        fail("ENOENT: no such file or directory, utimes '" + path +
             "': " + uv_strerror(errCode));
    }
    // Fallback (no libuv loop): mtime only via last_write_time; atime is
    // left unchanged (documented deviation, fallback only).
    const auto msOf = [](double seconds) {
        return static_cast<std::int64_t>(std::llround(seconds * 1000.0));
    };
    std::error_code ec;
    std::filesystem::last_write_time(toPath(path), fileTimeFromMillis(msOf(mtimeSeconds)), ec);
    if (ec) fail("ENOENT: no such file or directory, utimes '" + path + "'");
}

}  // namespace

void utimesSync(const std::string& path, const ::cp3::runtime::date::Date& atime,
                const ::cp3::runtime::date::Date& mtime) {
    utimesSecondsImpl(path, static_cast<double>(atime.ms) / 1000.0,
                      static_cast<double>(mtime.ms) / 1000.0);
}

void utimesSync(const std::string& path, double atimeSeconds, double mtimeSeconds) {
    utimesSecondsImpl(path, atimeSeconds, mtimeSeconds);
}

void utimesSync(const std::string& path, const ::cp3::runtime::date::Date& atime,
                double mtimeSeconds) {
    utimesSecondsImpl(path, static_cast<double>(atime.ms) / 1000.0, mtimeSeconds);
}

void utimesSync(const std::string& path, double atimeSeconds,
                const ::cp3::runtime::date::Date& mtime) {
    utimesSecondsImpl(path, atimeSeconds, static_cast<double>(mtime.ms) / 1000.0);
}

void chmodSync(const std::string& path, double mode) {
    const int m = checkedMode(mode, "chmod");
    if (uv_loop_t* loop = uvLoop()) {
        uv_fs_t req{};
        const int rc = uv_fs_chmod(loop, &req, path.c_str(), m, nullptr);
        const ssize_t result = uv_fs_get_result(&req);
        const int errCode = rc != 0 ? rc : static_cast<int>(result);
        uv_fs_req_cleanup(&req);
        if (rc == 0 && result == 0) return;
        fail("ENOENT: no such file or directory, chmod '" + path +
             "': " + uv_strerror(errCode));
    }
    // Fallback (no libuv loop): map the nine rwx bits onto fs::perms.
    using perm = std::filesystem::perms;
    perm p = perm::none;
    if (m & 0400) p |= perm::owner_read;
    if (m & 0200) p |= perm::owner_write;
    if (m & 0100) p |= perm::owner_exec;
    if (m & 0040) p |= perm::group_read;
    if (m & 0020) p |= perm::group_write;
    if (m & 0010) p |= perm::group_exec;
    if (m & 0004) p |= perm::others_read;
    if (m & 0002) p |= perm::others_write;
    if (m & 0001) p |= perm::others_exec;
    std::error_code ec;
    std::filesystem::permissions(toPath(path), p, std::filesystem::perm_options::replace, ec);
    if (ec) fail("ENOENT: no such file or directory, chmod '" + path + "'");
}

void linkSync(const std::string& existingPath, const std::string& newPath) {
    std::error_code ec;
    std::filesystem::create_hard_link(toPath(existingPath), toPath(newPath), ec);
    if (ec) {
        fail("EACCES: link failed, '" + existingPath + "' -> '" + newPath +
             "': " + ec.message());
    }
}

void symlinkSync(const std::string& target, const std::string& path) {
    std::error_code ec;
    // A target that is an existing directory needs the directory form on
    // Windows; std::filesystem uses it generically when the target resolves.
    if (std::filesystem::is_directory(toPath(target), ec)) {
        std::filesystem::create_directory_symlink(toPath(target), toPath(path), ec);
    } else {
        ec.clear();
        std::filesystem::create_symlink(toPath(target), toPath(path), ec);
    }
    if (ec) fail("EACCES: symlink failed, '" + target + "' -> '" + path + "'");
}

std::string readlinkSync(const std::string& path) {
    std::error_code ec;
    const std::filesystem::path target = std::filesystem::read_symlink(toPath(path), ec);
    if (ec) fail("EINVAL: not a symbolic link, readlink '" + path + "'");
    return fromPath(target);
}

std::string realpathSync(const std::string& path) {
    std::error_code ec;
    const std::filesystem::path resolved = std::filesystem::canonical(toPath(path), ec);
    if (ec) fail("ENOENT: no such file or directory, realpath '" + path + "'");
    return fromPath(resolved);
}

std::string mkdtempSync(const std::string& prefix) {
    static const char kChars[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::mt19937 rng_seed(
        static_cast<std::mt19937::result_type>(
            std::chrono::steady_clock::now().time_since_epoch().count() ^
            (static_cast<std::uint64_t>(std::random_device{}()) << 32) ^
            static_cast<std::uint64_t>(std::random_device{}())));
    std::uniform_int_distribution<std::size_t> pick(0, sizeof(kChars) - 2);
    for (int attempt = 0; attempt < 1000; ++attempt) {
        std::string candidate = prefix;
        for (int i = 0; i < 6; ++i) candidate.push_back(kChars[pick(rng_seed)]);
        std::error_code ec;
        if (std::filesystem::create_directory(toPath(candidate), ec)) return candidate;
        if (ec && !std::filesystem::exists(toPath(candidate))) {
            fail("EACCES: mkdtemp failed, '" + prefix + "': " + ec.message());
        }
    }
    fail("EEXIST: mkdtemp failed, '" + prefix + "'");
}

void copyFileSync(const std::string& src, const std::string& dest, double mode) {
    const int m = checkedMode(mode, "copyFile");
    const bool excl = (m & constants().COPYFILE_EXCL) != 0;
    std::error_code ec;
    std::filesystem::copy_file(toPath(src), toPath(dest),
                               excl ? std::filesystem::copy_options::none
                                    : std::filesystem::copy_options::overwrite_existing,
                               ec);
    if (ec) {
        fail(std::string(excl ? "EEXIST: destination already exists, copyfile '"
                              : "EACCES: copyfile failed, '") +
             src + "' -> '" + dest + "'");
    }
}

namespace {

void cpEntry(const std::filesystem::path& srcP, const std::filesystem::path& dstP,
             const CpOptions& options, const std::string& srcStr,
             const std::string& dstStr) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::file_status lst = fs::symlink_status(srcP, ec);
    if (ec) fail("ENOENT: no such file or directory, cp '" + srcStr + "'");
    const bool isLink = fs::is_symlink(lst);
    if (isLink && !options.dereference) {
        const fs::path raw = fs::read_symlink(srcP, ec);
        if (ec) fail("EINVAL: readlink failed, cp '" + srcStr + "'");
        fs::path linkTarget = raw;
        if (!options.verbatimSymlinks) {
            const fs::path abs = raw.is_absolute() ? raw : (srcP.parent_path() / raw);
            std::error_code cec;
            const fs::path can = fs::canonical(abs, cec);
            linkTarget = cec ? fs::weakly_canonical(abs, cec) : can;
        }
        std::error_code dec;
        const bool destExists = fs::exists(fs::symlink_status(dstP, dec));
        if (destExists) {
            if (!options.force) fail("EEXIST: destination already exists, cp '" + dstStr + "'");
            fs::remove_all(dstP, dec);
            if (dec) fail("EACCES: cp failed, '" + dstStr + "'");
        }
        if (!dstP.parent_path().empty()) fs::create_directories(dstP.parent_path(), dec);
        fs::create_symlink(linkTarget, dstP, dec);
        if (dec) fail("EACCES: cp failed, '" + srcStr + "' -> '" + dstStr + "'");
        return;
    }
    const fs::file_status eff =
        options.dereference ? fs::status(srcP, ec) : lst;
    if (ec && options.dereference) fail("ENOENT: no such file or directory, cp '" + srcStr + "'");
    if (fs::is_directory(eff)) {
        std::error_code dec;
        const bool destExists = fs::exists(fs::symlink_status(dstP, dec));
        if (destExists && !fs::is_directory(fs::symlink_status(dstP, dec))) {
            if (!options.force) fail("EEXIST: destination exists, cp '" + dstStr + "'");
            fs::remove_all(dstP, dec);
            if (dec) fail("EACCES: cp failed, '" + dstStr + "'");
        }
        fs::create_directories(dstP, dec);
        if (dec && !fs::exists(dstP)) fail("EACCES: cp failed, '" + dstStr + "'");
        // Recurse over a sorted snapshot (deterministic order).
        std::vector<fs::directory_entry> children;
        for (const fs::directory_entry& entry : fs::directory_iterator(srcP, dec)) {
            children.push_back(entry);
        }
        if (dec) fail("EACCES: cp failed, '" + srcStr + "'");
        std::sort(children.begin(), children.end(),
                  [](const fs::directory_entry& a, const fs::directory_entry& b) {
                      return fromPath(a.path().filename()) < fromPath(b.path().filename());
                  });
        for (const fs::directory_entry& entry : children) {
            const std::string name = fromPath(entry.path().filename());
            cpEntry(entry.path(), dstP / entry.path().filename(), options,
                    srcStr + "/" + name, dstStr + "/" + name);
        }
        return;
    }
    if (fs::is_regular_file(eff)) {
        std::error_code dec;
        const bool destExists = fs::exists(fs::symlink_status(dstP, dec));
        if (destExists) {
            if (fs::is_directory(fs::status(dstP, dec))) {
                fail("EISDIR: destination is a directory, cp '" + dstStr + "'");
            }
            if (!options.force) fail("EEXIST: destination already exists, cp '" + dstStr + "'");
        }
        if (!dstP.parent_path().empty()) fs::create_directories(dstP.parent_path(), dec);
        dec.clear();
        fs::copy_file(srcP, dstP, fs::copy_options::overwrite_existing, dec);
        if (dec) fail("EACCES: cp failed, '" + srcStr + "' -> '" + dstStr + "'");
        return;
    }
    fail("EINVAL: unsupported file type, cp '" + srcStr + "'");
}

}  // namespace

void cpSync(const std::string& src, const std::string& dest, const CpOptions& options) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::file_status lst = fs::symlink_status(toPath(src), ec);
    if (ec) fail("ENOENT: no such file or directory, cp '" + src + "'");
    const fs::file_status eff =
        (fs::is_symlink(lst) && !options.dereference)
            ? lst
            : (options.dereference ? fs::status(toPath(src), ec) : lst);
    if (ec) fail("ENOENT: no such file or directory, cp '" + src + "'");
    // Node parity: copying a directory requires { recursive: true }.
    if (fs::is_directory(eff) && !options.recursive) {
        fail("EISDIR: copying a directory requires recursive:true, cp '" + src + "'");
    }
    cpEntry(toPath(src), toPath(dest), options, src, dest);
}

void rmSync(const std::string& path, const RmOptions& options) {
    namespace fs = std::filesystem;
    const fs::path p = toPath(path);
    std::error_code ec;
    const fs::file_status lst = fs::symlink_status(p, ec);
    if (ec) {
        if (options.force) return;
        fail("ENOENT: no such file or directory, rm '" + path + "'");
    }
    if (fs::is_symlink(lst) || !fs::is_directory(lst)) {
        fs::remove(p, ec);
        if (ec) fail("EACCES: rm failed, '" + path + "': " + ec.message());
        return;
    }
    if (options.recursive) {
        fs::remove_all(p, ec);
        if (ec) fail("EACCES: rm failed, '" + path + "': " + ec.message());
        return;
    }
    const bool removed = fs::remove(p, ec);  // empty directory only
    if (ec) fail("ENOTEMPTY: directory not empty, rm '" + path + "'");
    if (!removed) {
        if (!options.force) fail("ENOENT: no such file or directory, rm '" + path + "'");
    }
}

void rmdirSync(const std::string& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::file_status lst = fs::symlink_status(toPath(path), ec);
    if (ec) fail("ENOENT: no such file or directory, rmdir '" + path + "'");
    if (!fs::is_directory(lst)) fail("ENOTDIR: not a directory, rmdir '" + path + "'");
    const bool removed = fs::remove(toPath(path), ec);
    if (ec) fail("ENOTEMPTY: directory not empty, rmdir '" + path + "'");
    if (!removed) fail("ENOENT: no such file or directory, rmdir '" + path + "'");
}

void accessSync(const std::string& path, double mode) {
    const int m = checkedMode(mode, "access");
    std::error_code ec;
    if (!std::filesystem::exists(toPath(path), ec)) {
        fail("ENOENT: no such file or directory, access '" + path + "'");
    }
    if (m == constants().F_OK) return;  // existence already established
#if defined(_WIN32)
    // Windows _access knows read(4)/write(2); X_OK(1) has no execute bit
    // and degrades to existence (documented deviation).
    int mask = 0;
    if (m & constants().R_OK) mask |= 4;
    if (m & constants().W_OK) mask |= 2;
    if (::_waccess(widePath(path).c_str(), mask) != 0) {
        fail("EACCES: permission denied, access '" + path + "'");
    }
#else
    if (::access(path.c_str(), m) != 0) {
        fail("EACCES: permission denied, access '" + path + "'");
    }
#endif
}

FileStats lstatSync(const std::string& path) { return statPathImpl(path, true); }

Array<Dirent> readdirSync(const std::string& path, bool withFileTypes) {
    (void)withFileTypes;  // this overload IS the Dirent form
    return makeArray<Dirent>(readDirEntries(path));
}

Statfs statfsSync(const std::string& path) {
    uv_loop_t* loop = uvLoop();
    if (loop == nullptr) fail("EIO: statfs failed, '" + path + "'");
    uv_fs_t req{};
    const int rc = uv_fs_statfs(loop, &req, path.c_str(), nullptr);
    const ssize_t result = uv_fs_get_result(&req);
    // This vendored libuv exposes the result through the request pointer
    // (there is no uv_fs_get_statfs accessor); copy it out BEFORE cleanup
    // releases the storage.
    Statfs out;
    bool ok = false;
    if (rc == 0 && result == 0) {
        if (const void* ptr = uv_fs_get_ptr(&req)) {
            const auto* fs = static_cast<const uv_statfs_t*>(ptr);
            out.type = std::to_string(fs->f_type);
            out.bsize = fs->f_bsize;
            out.blocks = fs->f_blocks;
            out.bfree = fs->f_bfree;
            out.bavail = fs->f_bavail;
            out.files = fs->f_files;
            out.ffree = fs->f_ffree;
            ok = true;
        }
    }
    const int errCode = rc != 0 ? rc : static_cast<int>(result);
    uv_fs_req_cleanup(&req);
    if (!ok) {
        fail("ENOENT: no such file or directory, statfs '" + path +
             "': " + uv_strerror(errCode));
    }
    return out;
}

namespace {

void syncPathImpl(const std::string& path, bool dataOnly) {
#if defined(_WIN32)
    // CreateFileW + FlushFileBuffers: measured ~0.6ms vs ~11ms for the
    // CRT fopen + _commit + fclose round-trip on this toolchain (the
    // freshly-opened-FILE* _commit path is the slow one; a held FILE*'s
    // _commit is fast, which is why FileHandle.sync is unaffected).
    // OPEN_ALWAYS preserves the create-if-missing deviation below;
    // Windows has no fdatasync form, so dataOnly flushes all either way.
    (void)dataOnly;
    HANDLE h = ::CreateFileW(widePath(path).c_str(), GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        fail("ENOENT: no such file or directory, fsync '" + path + "'");
    }
    const bool ok = ::FlushFileBuffers(h) != FALSE;
    ::CloseHandle(h);
    if (!ok) fail("EIO: fsync failed, '" + path + "'");
#else
    // Documented deviation: the open creates the file when missing.
    FILE* fp = fopenUtf8(path, "a+b");
    if (fp == nullptr) fail("ENOENT: no such file or directory, fsync '" + path + "'");
    std::fflush(fp);
    const bool ok = syncFd(fdOf(fp), dataOnly);
    std::fclose(fp);
    if (!ok) fail("EIO: fsync failed, '" + path + "'");
#endif
}

}  // namespace

void fsyncSync(const std::string& path) { syncPathImpl(path, false); }
void fdatasyncSync(const std::string& path) { syncPathImpl(path, true); }

// =============================================================================
// FS completion: glob
// =============================================================================
namespace {

bool hasWildcardChar(const std::string& seg) {
    return seg.find_first_of("*?[") != std::string::npos;
}

std::vector<std::string> splitSegments(const std::string& s) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        const std::size_t slash = s.find('/', start);
        if (slash == std::string::npos) {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, slash - start));
        start = slash + 1;
    }
    return out;
}

/// One path segment against a pattern segment (`*`, `?`, `[...]` classes
/// with ranges and `[!...]`/`[^...]` negation). A name starting with `.`
/// matches only when the pattern segment also starts with `.`.
bool segmentMatchRec(const std::string& pat, std::size_t pi,
                     const std::string& name, std::size_t ni) {
    if (pi >= pat.size()) return ni >= name.size();
    const char pc = pat[pi];
    if (pc == '*') {
        std::size_t pj = pi;
        while (pj < pat.size() && pat[pj] == '*') ++pj;
        if (pj >= pat.size()) return true;
        for (std::size_t k = ni; k <= name.size(); ++k) {
            if (segmentMatchRec(pat, pj, name, k)) return true;
        }
        return false;
    }
    if (ni >= name.size()) return false;
    if (pc == '?') return segmentMatchRec(pat, pi + 1, name, ni + 1);
    if (pc == '[') {
        std::size_t i = pi + 1;
        bool negated = false;
        if (i < pat.size() && (pat[i] == '!' || pat[i] == '^')) {
            negated = true;
            ++i;
        }
        bool matched = false;
        bool first = true;
        bool closed = false;
        while (i < pat.size()) {
            if (pat[i] == ']' && !first) { closed = true; break; }
            const char c1 = pat[i];
            if (i + 2 < pat.size() && pat[i + 1] == '-' && pat[i + 2] != ']') {
                if (name[ni] >= c1 && name[ni] <= pat[i + 2]) matched = true;
                i += 3;
            } else {
                if (name[ni] == c1) matched = true;
                ++i;
            }
            first = false;
        }
        if (!closed) {  // no closing bracket: literal '['
            return name[ni] == '[' && segmentMatchRec(pat, pi + 1, name, ni + 1);
        }
        if (matched == negated) return false;
        return segmentMatchRec(pat, i + 1, name, ni + 1);
    }
    return pc == name[ni] && segmentMatchRec(pat, pi + 1, name, ni + 1);
}

bool segmentMatches(const std::string& pat, const std::string& name) {
    if (!name.empty() && name[0] == '.' &&
        (pat.empty() || pat[0] != '.')) {
        return false;
    }
    return segmentMatchRec(pat, 0, name, 0);
}

std::string joinDisplay(const std::string& dirDisplay, const std::string& name) {
    if (dirDisplay.empty()) return name;
    if (dirDisplay.back() == '/') return dirDisplay + name;
    return dirDisplay + "/" + name;
}

void globCollectAll(const std::filesystem::path& dirPath, const std::string& dirDisplay,
                    std::vector<std::string>& out) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::directory_iterator it(dirPath, ec);
    if (ec) return;
    for (const fs::directory_entry& entry : it) {
        const std::string name = fromPath(entry.path().filename());
        if (!name.empty() && name[0] == '.') continue;
        const std::string display = joinDisplay(dirDisplay, name);
        out.push_back(display);
        std::error_code tec;
        if (entry.is_directory(tec) && !tec) globCollectAll(entry.path(), display, out);
    }
}

void globWalk(const std::filesystem::path& dirPath, const std::string& dirDisplay,
              const std::vector<std::string>& segs, std::size_t idx,
              std::vector<std::string>& out) {
    namespace fs = std::filesystem;
    if (idx >= segs.size()) {
        out.push_back(dirDisplay.empty() ? std::string(".") : dirDisplay);
        return;
    }
    const std::string& seg = segs[idx];
    if (seg == "**") {
        if (idx + 1 >= segs.size()) {
            // Terminal `**`: the directory itself plus everything below it.
            out.push_back(dirDisplay.empty() ? std::string(".") : dirDisplay);
            globCollectAll(dirPath, dirDisplay, out);
            return;
        }
        globWalk(dirPath, dirDisplay, segs, idx + 1, out);  // zero segments
        std::error_code ec;
        fs::directory_iterator it(dirPath, ec);
        if (ec) return;
        std::vector<fs::directory_entry> entries;
        for (const fs::directory_entry& entry : it) entries.push_back(entry);
        for (const fs::directory_entry& entry : entries) {
            const std::string name = fromPath(entry.path().filename());
            if (!name.empty() && name[0] == '.') continue;
            std::error_code tec;
            if (entry.is_directory(tec) && !tec) {
                globWalk(entry.path(), joinDisplay(dirDisplay, name), segs, idx, out);
            }
        }
        return;
    }
    if (hasWildcardChar(seg)) {
        std::error_code ec;
        fs::directory_iterator it(dirPath, ec);
        if (ec) return;
        std::vector<fs::directory_entry> entries;
        for (const fs::directory_entry& entry : it) entries.push_back(entry);
        for (const fs::directory_entry& entry : entries) {
            const std::string name = fromPath(entry.path().filename());
            if (!segmentMatches(seg, name)) continue;
            const std::string display = joinDisplay(dirDisplay, name);
            if (idx + 1 >= segs.size()) {
                out.push_back(display);
            } else {
                std::error_code tec;
                if (entry.is_directory(tec) && !tec) {
                    globWalk(entry.path(), display, segs, idx + 1, out);
                }
            }
        }
        return;
    }
    if (seg == ".") {
        globWalk(dirPath, dirDisplay, segs, idx + 1, out);
        return;
    }
    std::error_code ec;
    const fs::path child = dirPath / toPath(seg);
    if (ec || fs::symlink_status(child, ec).type() == fs::file_type::not_found || ec) return;
    const std::string display = joinDisplay(dirDisplay, seg);
    if (idx + 1 >= segs.size()) {
        out.push_back(display);
        return;
    }
    std::error_code tec;
    if (fs::is_directory(child, tec) && !tec) {
        globWalk(child, display, segs, idx + 1, out);
    }
}

std::vector<std::string> globOne(const std::string& pattern, const std::string& cwd) {
    namespace fs = std::filesystem;
    std::string pat = pattern;
    for (char& c : pat) if (c == '\\') c = '/';
    std::string cwdNorm = cwd;
    for (char& c : cwdNorm) if (c == '\\') c = '/';
    if (!cwdNorm.empty() && !pat.empty() && pat[0] != '/' &&
        !(pat.size() >= 2 && pat[1] == ':' && pat.size() >= 3 && pat[2] == '/') &&
        pat != cwdNorm) {
        // Relative pattern + cwd: search (and spell results) under cwd.
        if (cwdNorm.back() != '/') cwdNorm.push_back('/');
        pat = cwdNorm + pat;
    }
    if (pat.empty()) return {};
    fs::path rootPath;
    std::string rootDisplay;
    std::vector<std::string> segs;
    if (pat[0] == '/') {
        rootPath = fs::path("/");
        rootDisplay = "/";
        segs = splitSegments(pat.substr(1));
    } else if (pat.size() >= 3 && pat[1] == ':' && pat[2] == '/') {
        rootDisplay = pat.substr(0, 3);          // "C:/"
        rootPath = toPath(rootDisplay);
        segs = splitSegments(pat.substr(3));
    } else {
        rootPath = fs::path(".");
        rootDisplay = "";
        segs = splitSegments(pat);
    }
    // Drop empty segments (repeated slashes), keeping a final empty from a
    // trailing slash harmless.
    std::vector<std::string> clean;
    for (const std::string& s : segs) if (!s.empty()) clean.push_back(s);
    segs = std::move(clean);
    std::size_t staticCount = 0;
    while (staticCount < segs.size() && !hasWildcardChar(segs[staticCount])) {
        ++staticCount;
    }
    for (std::size_t i = 0; i < staticCount; ++i) {
        if (segs[i] == ".") continue;
        rootPath = rootPath / toPath(segs[i]);
        rootDisplay = joinDisplay(rootDisplay, segs[i]);
    }
    std::vector<std::string> out;
    if (staticCount >= segs.size()) {
        std::error_code ec;
        if (fs::symlink_status(rootPath, ec).type() != fs::file_type::not_found && !ec) {
            out.push_back(rootDisplay.empty() ? std::string(".") : rootDisplay);
        }
        return out;
    }
    std::error_code ec;
    if (!fs::is_directory(rootPath, ec)) return {};
    globWalk(rootPath, rootDisplay, segs, staticCount, out);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace

std::vector<std::string> globSync(const std::string& pattern, const std::string& cwd) {
    return globOne(pattern, cwd);
}

std::vector<std::string> globSync(const Array<std::string>& patterns, const std::string& cwd) {
    std::vector<std::string> out;
    if (patterns) {
        for (const std::string& pattern : *patterns) {
            std::vector<std::string> one = globOne(pattern, cwd);
            out.insert(out.end(), one.begin(), one.end());
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// =============================================================================
// FS completion: Dir
// =============================================================================
Dir::Dir(std::shared_ptr<detail::DirImpl> impl) : impl_(std::move(impl)) {}

Promise<Array<Dirent>> Dir::read() const {
    auto impl = impl_;
    if (!impl || impl->closed) fail("ERR_DIR_CLOSED: directory handle is closed");
    std::vector<Dirent> remaining(
        impl->entries.begin() + static_cast<std::ptrdiff_t>(impl->index),
        impl->entries.end());
    impl->index = impl->entries.size();
    co_return makeArray<Dirent>(std::move(remaining));
}

Promise<void> Dir::close() const {
    if (impl_) impl_->closed = true;
    co_return;
}

Dir opendirSync(const std::string& path) {
    auto impl = std::make_shared<detail::DirImpl>();
    impl->path = path;
    impl->entries = readDirEntries(path);
    return Dir(std::move(impl));
}

Promise<Dir> opendir(const std::string& path) {
    return runFsWork<Dir>([path]() { return opendirSync(path); });
}

// =============================================================================
// FS completion: FileHandle
// =============================================================================
namespace {

bool seekHandle(FILE* fp, std::uint64_t pos) {
#if defined(_WIN32)
    return ::_fseeki64(fp, static_cast<long long>(pos), SEEK_SET) == 0;
#else
    return ::fseeko(fp, static_cast<off_t>(pos), SEEK_SET) == 0;
#endif
}

std::int64_t tellHandle(FILE* fp) {
#if defined(_WIN32)
    return static_cast<std::int64_t>(::_ftelli64(fp));
#else
    return static_cast<std::int64_t>(::ftello(fp));
#endif
}

std::shared_ptr<detail::FileHandleImpl> requireHandle(
    const std::shared_ptr<detail::FileHandleImpl>& impl, const char* op) {
    if (!impl || impl->closed || impl->fp == nullptr) {
        fail(std::string("ERR_FILE_HANDLE_CLOSED: file handle is closed, ") + op +
             (impl && !impl->path.empty() ? (" '" + impl->path + "'") : std::string()));
    }
    return impl;
}

/// The Buffer's own string type: filling it directly lets `Chunk(...)`
/// move it into the Buffer owner instead of copying a finished
/// `std::string` a second time (the previous read-then-wrap copied every
/// byte twice).
using HandleBytes = ::cp3::runtime::buffer::detail::BufferString;

/// Reads up to/through the handle, honouring the positioned-read rule
/// (explicit position restores the shared offset afterwards). The
/// `checkedCount(length)` order is kept after the positioned seek, so an
/// out-of-range length still throws with the offset left at `position`,
/// as before.
HandleBytes readHandleBytes(detail::FileHandleImpl& h, double length, double position) {
    std::fflush(h.fp);
    const bool positioned = !std::isnan(position) && position >= 0.0;
    std::int64_t saved = -1;
    if (positioned) {
        saved = tellHandle(h.fp);
        if (!seekHandle(h.fp, checkedCount(position, "read"))) {
            fail("EIO: read failed, '" + h.path + "'");
        }
    }
    const bool toEof = std::isnan(length) || length < 0.0;
    const std::uint64_t want = toEof ? 0 : checkedCount(length, "read");
    HandleBytes data;
    const bool ok = readStreamRange(h.fp, data, toEof, want);
    if (positioned && saved >= 0) {
        seekHandle(h.fp, static_cast<std::uint64_t>(saved));
    }
    if (!ok) fail("EIO: read failed, '" + h.path + "'");
    return data;
}

HandleBytes readHandleToEof(detail::FileHandleImpl& h) {
    return readHandleBytes(h, -1.0, -1.0);
}

double writeHandleBytes(detail::FileHandleImpl& h, std::string_view bytes, double position) {
    const bool positioned = !std::isnan(position) && position >= 0.0;
    std::int64_t saved = -1;
    if (positioned) {
        saved = tellHandle(h.fp);
        if (!seekHandle(h.fp, checkedCount(position, "write"))) {
            fail("EIO: write failed, '" + h.path + "'");
        }
    }
    const std::size_t n = std::fwrite(bytes.data(), 1, bytes.size(), h.fp);
    std::fflush(h.fp);
    const bool bad = n != bytes.size() || std::ferror(h.fp) != 0;
    if (positioned && saved >= 0) {
        seekHandle(h.fp, static_cast<std::uint64_t>(saved));
    }
    if (bad) fail("EIO: write failed, '" + h.path + "'");
    return static_cast<double>(n);
}

FileStats statOpenHandle(detail::FileHandleImpl& h) {
#if defined(_WIN32)
    struct _stati64 st {};
    if (::_fstati64(fdOf(h.fp), &st) != 0) {
        fail("EIO: stat failed, '" + h.path + "'");
    }
    FileStats out;
    out.isFile = (st.st_mode & _S_IFMT) == _S_IFREG;
    out.isDirectory = (st.st_mode & _S_IFMT) == _S_IFDIR;
    out.isSymbolicLink = false;
    out.size = static_cast<std::uint64_t>(st.st_size);
    out.modifiedAt = ::cp3::runtime::date::Date{
        static_cast<std::int64_t>(st.st_mtime) * 1000};
    out.accessedAt = ::cp3::runtime::date::Date{
        static_cast<std::int64_t>(st.st_atime) * 1000};
    out.createdAt = ::cp3::runtime::date::Date{
        static_cast<std::int64_t>(st.st_ctime) * 1000};
    return out;
#else
    if (uv_loop_t* loop = uvLoop()) {
        uv_fs_t req{};
        const int rc = uv_fs_fstat(loop, &req, fdOf(h.fp), nullptr);
        const ssize_t result = uv_fs_get_result(&req);
        FileStats out;
        bool ok = false;
        if (rc == 0 && result == 0) {
            if (const uv_stat_t* st = uv_fs_get_statbuf(&req)) {
                out = fileStatsFromUv(*st);
                out.isSymbolicLink = false;
                ok = true;
            }
        }
        const int errCode = rc != 0 ? rc : static_cast<int>(result);
        uv_fs_req_cleanup(&req);
        if (ok) return out;
        fail("EIO: stat failed, '" + h.path + "': " + uv_strerror(errCode));
    }
    struct stat st {};
    if (::fstat(fdOf(h.fp), &st) != 0) {
        fail("EIO: stat failed, '" + h.path + "'");
    }
    FileStats out;
    out.isFile = S_ISREG(st.st_mode);
    out.isDirectory = S_ISDIR(st.st_mode);
    out.isSymbolicLink = false;
    out.size = static_cast<std::uint64_t>(st.st_size);
    out.modifiedAt = ::cp3::runtime::date::Date{
        static_cast<std::int64_t>(st.st_mtim.tv_sec) * 1000 +
        static_cast<std::int64_t>(st.st_mtim.tv_nsec) / 1000000};
    out.accessedAt = ::cp3::runtime::date::Date{
        static_cast<std::int64_t>(st.st_atim.tv_sec) * 1000 +
        static_cast<std::int64_t>(st.st_atim.tv_nsec) / 1000000};
    // Fallback only: ctim is the metadata-change time, not a birth time.
    out.createdAt = ::cp3::runtime::date::Date{
        static_cast<std::int64_t>(st.st_ctim.tv_sec) * 1000 +
        static_cast<std::int64_t>(st.st_ctim.tv_nsec) / 1000000};
    return out;
#endif
}

struct OpenSpec {
    int flags = 0;
    const char* fopenMode = "rb";
};

OpenSpec parseStringFlags(const std::string& flags, const std::string& path) {
    const FsConstants c = constants();
    const int syncBit = c.O_SYNC;
    auto make = [](int f, const char* fm) { return OpenSpec{f, fm}; };
    if (flags == "r") return make(c.O_RDONLY, "rb");
    if (flags == "rs" || flags == "sr") return make(c.O_RDONLY | syncBit, "rb");
    if (flags == "r+") return make(c.O_RDWR, "rb+");
    if (flags == "rs+" || flags == "sr+") return make(c.O_RDWR | syncBit, "rb+");
    if (flags == "w") return make(c.O_WRONLY | c.O_CREAT | c.O_TRUNC, "wb");
    if (flags == "w+") return make(c.O_RDWR | c.O_CREAT | c.O_TRUNC, "wb+");
    if (flags == "wx" || flags == "x")
        return make(c.O_WRONLY | c.O_CREAT | c.O_EXCL | c.O_TRUNC, "wb");
    if (flags == "wx+" || flags == "x+")
        return make(c.O_RDWR | c.O_CREAT | c.O_EXCL | c.O_TRUNC, "wb+");
    if (flags == "a") return make(c.O_WRONLY | c.O_CREAT | c.O_APPEND, "ab");
    if (flags == "a+") return make(c.O_RDWR | c.O_CREAT | c.O_APPEND, "ab+");
    if (flags == "ax") return make(c.O_WRONLY | c.O_CREAT | c.O_APPEND | c.O_EXCL, "ab");
    if (flags == "ax+") return make(c.O_RDWR | c.O_CREAT | c.O_APPEND | c.O_EXCL, "ab+");
    if (flags == "as") return make(c.O_WRONLY | c.O_CREAT | c.O_APPEND | syncBit, "ab");
    if (flags == "as+" || flags == "a+s")
        return make(c.O_RDWR | c.O_CREAT | c.O_APPEND | syncBit, "ab+");
    fail("EINVAL: invalid flags '" + flags + "', open '" + path + "'");
}

OpenSpec parseNumericFlags(double flagsValue, const std::string&) {
    const int flags = checkedMode(flagsValue, "open");
    const FsConstants c = constants();
#if defined(O_ACCMODE)
    const int accessMask = O_ACCMODE;
#else
    const int accessMask = c.O_RDONLY | c.O_WRONLY | c.O_RDWR;
#endif
    const int access = flags & accessMask;
    const int extra = flags & (c.O_CREAT | c.O_EXCL | c.O_TRUNC | c.O_APPEND | c.O_SYNC);
    const char* fm = "rb";
    if ((extra & c.O_APPEND) != 0) {
        fm = access == c.O_RDWR ? "ab+" : "ab";
    } else if (access == c.O_RDWR) {
        fm = "rb+";
    } else if (access == c.O_WRONLY) {
        fm = "wb";
    }
    return OpenSpec{access | extra, fm};
}

int openFdUtf8(const std::string& path, int flags, int mode) {
#if defined(_WIN32)
    return ::_wopen(widePath(path).c_str(), flags | _O_BINARY, mode);
#else
    return ::open(path.c_str(), flags, static_cast<mode_t>(mode));
#endif
}

FILE* fdopenFd(int fd, const char* mode) {
#if defined(_WIN32)
    return ::_fdopen(fd, mode);
#else
    return ::fdopen(fd, mode);
#endif
}

void closeFd(int fd) {
#if defined(_WIN32)
    ::_close(fd);
#else
    ::close(fd);
#endif
}

}  // namespace

FileHandle::FileHandle(std::shared_ptr<detail::FileHandleImpl> impl)
    : impl_(std::move(impl)) {}

Promise<Chunk> FileHandle::read(double length, double position) const {
    auto impl = requireHandle(impl_, "read");
    co_return Chunk(readHandleBytes(*impl, length, position));
}

Promise<double> FileHandle::write(const std::string& data, double position) const {
    auto impl = requireHandle(impl_, "write");
    co_return writeHandleBytes(*impl, data, position);
}

Promise<double> FileHandle::write(const Chunk& data, double position) const {
    auto impl = requireHandle(impl_, "write");
    co_return writeHandleBytes(*impl, data.view(), position);
}

Promise<Chunk> FileHandle::readFile() const {
    auto impl = requireHandle(impl_, "readFile");
    co_return Chunk(readHandleToEof(*impl));
}

Promise<void> FileHandle::writeFile(const std::string& data) const {
    auto impl = requireHandle(impl_, "writeFile");
    writeHandleBytes(*impl, data, -1.0);
    co_return;
}

Promise<void> FileHandle::writeFile(const Chunk& data) const {
    auto impl = requireHandle(impl_, "writeFile");
    writeHandleBytes(*impl, data.view(), -1.0);
    co_return;
}

Promise<void> FileHandle::truncate(double len) const {
    auto impl = requireHandle(impl_, "truncate");
    const std::uint64_t size = checkedCount(len, "truncate");
    if (!truncateStream(impl->fp, size)) {
        fail("EIO: truncate failed, '" + impl->path + "'");
    }
    co_return;
}

Promise<void> FileHandle::sync() const {
    auto impl = requireHandle(impl_, "sync");
    std::fflush(impl->fp);
    if (!syncFd(fdOf(impl->fp), false)) {
        fail("EIO: fsync failed, '" + impl->path + "'");
    }
    co_return;
}

Promise<void> FileHandle::datasync() const {
    auto impl = requireHandle(impl_, "datasync");
    std::fflush(impl->fp);
    if (!syncFd(fdOf(impl->fp), true)) {
        fail("EIO: fdatasync failed, '" + impl->path + "'");
    }
    co_return;
}

Promise<FileStats> FileHandle::stat() const {
    auto impl = requireHandle(impl_, "stat");
    co_return statOpenHandle(*impl);
}

Promise<void> FileHandle::close() const {
    if (!impl_ || impl_->closed) { co_return; }
    impl_->closed = true;
    if (impl_->fp != nullptr) {
        std::fclose(impl_->fp);
        impl_->fp = nullptr;
    }
    co_return;
}

// Synchronous handle forms: the same bodies as the promise methods above,
// called directly (no coroutine promise, no thread-pool dispatch).
double FileHandle::writeSync(const std::string& data, double position) const {
    auto impl = requireHandle(impl_, "writeSync");
    return writeHandleBytes(*impl, data, position);
}

double FileHandle::writeSync(const Chunk& data, double position) const {
    auto impl = requireHandle(impl_, "writeSync");
    return writeHandleBytes(*impl, data.view(), position);
}

void FileHandle::fsyncSync() const {
    auto impl = requireHandle(impl_, "fsyncSync");
    std::fflush(impl->fp);
    if (!syncFd(fdOf(impl->fp), false)) {
        fail("EIO: fsync failed, '" + impl->path + "'");
    }
}

void FileHandle::datasyncSync() const {
    auto impl = requireHandle(impl_, "datasyncSync");
    std::fflush(impl->fp);
    if (!syncFd(fdOf(impl->fp), true)) {
        fail("EIO: fdatasync failed, '" + impl->path + "'");
    }
}

void FileHandle::closeSync() const {
    if (!impl_ || impl_->closed) return;
    impl_->closed = true;
    if (impl_->fp != nullptr) {
        std::fclose(impl_->fp);
        impl_->fp = nullptr;
    }
}

std::FILE* FileHandle::nativeFile() const {
    return requireHandle(impl_, "nativeFile")->fp;
}

std::FILE* FileHandle::nativeReleaseFile() const {
    auto impl = requireHandle(impl_, "nativeReleaseFile");
    auto* file = impl->fp;
    impl->fp = nullptr;
    impl->closed = true;
    return file;
}

ReadStream FileHandle::createReadStream() const {
    auto impl = requireHandle(impl_, "createReadStream");
    auto stream = std::make_shared<detail::ReadStreamImpl>(impl->path, 0);
    stream->srcFp = impl->fp;
    stream->keepAlive = impl;
    return ReadStream(std::move(stream));
}

WriteStream FileHandle::createWriteStream() const {
    auto impl = requireHandle(impl_, "createWriteStream");
    auto stream = std::make_shared<detail::WriteStreamImpl>(impl->path);
    stream->dstFp = impl->fp;
    stream->keepAlive = impl;
    return WriteStream(std::move(stream));
}

namespace {

FileHandle openWithSpec(const std::string& path, const OpenSpec& spec, int mode) {
    // The surface's omitted-mode spelling is 0; Node's creation default is
    // 0666, and a literal 0 would create a read-only (Windows) /
    // permissionless (POSIX) file that could not be reopened.
    if (mode == 0) mode = 0666;
    const int fd = openFdUtf8(path, spec.flags, mode);
    if (fd < 0) {
        fail(std::string("ENOENT: no such file or directory, open '") + path +
             "': " + std::strerror(errno));
    }
    FILE* fp = fdopenFd(fd, spec.fopenMode);
    if (fp == nullptr) {
        closeFd(fd);
        fail("EIO: open failed, '" + path + "': " + std::strerror(errno));
    }
    auto impl = std::make_shared<detail::FileHandleImpl>();
    impl->fp = fp;
    impl->path = path;
    return FileHandle(std::move(impl));
}

}  // namespace

FileHandle openSync(const std::string& path, const std::string& flags, double mode) {
    return openWithSpec(path, parseStringFlags(flags, path), checkedMode(mode, "open"));
}

FileHandle openSync(const std::string& path, double flags, double mode) {
    return openWithSpec(path, parseNumericFlags(flags, path), checkedMode(mode, "open"));
}

Promise<FileHandle> open(const std::string& path, const std::string& flags, double mode) {
    return runFsWork<FileHandle>(
        [path, flags, mode]() { return openSync(path, flags, mode); });
}

Promise<FileHandle> open(const std::string& path, double flags, double mode) {
    return runFsWork<FileHandle>(
        [path, flags, mode]() { return openSync(path, flags, mode); });
}

// =============================================================================
// FS completion: async path-op wrappers (a throw becomes a rejection)
// =============================================================================
Promise<void> rename(const std::string& oldPath, const std::string& newPath) {
    return runFsWork<void>(
        [oldPath, newPath]() { renameSync(oldPath, newPath); });
}

Promise<void> truncate(const std::string& path, double len) {
    return runFsWork<void>([path, len]() { truncateSync(path, len); });
}

Promise<void> utimes(const std::string& path, const ::cp3::runtime::date::Date& atime,
                     const ::cp3::runtime::date::Date& mtime) {
    utimesSync(path, atime, mtime);
    co_return;
}

Promise<void> utimes(const std::string& path, double atimeSeconds, double mtimeSeconds) {
    utimesSync(path, atimeSeconds, mtimeSeconds);
    co_return;
}

Promise<void> utimes(const std::string& path, const ::cp3::runtime::date::Date& atime,
                     double mtimeSeconds) {
    utimesSync(path, atime, mtimeSeconds);
    co_return;
}

Promise<void> utimes(const std::string& path, double atimeSeconds,
                     const ::cp3::runtime::date::Date& mtime) {
    utimesSync(path, atimeSeconds, mtime);
    co_return;
}

Promise<void> chmod(const std::string& path, double mode) {
    chmodSync(path, mode);
    co_return;
}

Promise<void> link(const std::string& existingPath, const std::string& newPath) {
    return runFsWork<void>(
        [existingPath, newPath]() { linkSync(existingPath, newPath); });
}

Promise<void> symlink(const std::string& target, const std::string& path) {
    return runFsWork<void>([target, path]() { symlinkSync(target, path); });
}

Promise<std::string> readlink(const std::string& path) {
    return runFsWork<std::string>([path]() { return readlinkSync(path); });
}
Promise<std::string> realpath(const std::string& path) {
    return runFsWork<std::string>([path]() { return realpathSync(path); });
}
Promise<std::string> mkdtemp(const std::string& prefix) {
    return runFsWork<std::string>([prefix]() { return mkdtempSync(prefix); });
}

Promise<void> copyFile(const std::string& src, const std::string& dest, double mode) {
    return runFsWork<void>([src, dest, mode]() { copyFileSync(src, dest, mode); });
}

Promise<void> cp(const std::string& src, const std::string& dest, const CpOptions& options) {
    return runFsWork<void>([src, dest, options]() { cpSync(src, dest, options); });
}

Promise<void> rm(const std::string& path, const RmOptions& options) {
    return runFsWork<void>([path, options]() { rmSync(path, options); });
}

Promise<void> rmdir(const std::string& path) {
    return runFsWork<void>([path]() { rmdirSync(path); });
}

Promise<void> access(const std::string& path, double mode) {
    return runFsWork<void>([path, mode]() { accessSync(path, mode); });
}

Promise<FileStats> lstat(const std::string& path) { co_return lstatSync(path); }

Promise<Array<Dirent>> readdir(const std::string& path, bool withFileTypes) {
    return runFsWork<Array<Dirent>>(
        [path, withFileTypes]() { return readdirSync(path, withFileTypes); });
}

Promise<Statfs> statfs(const std::string& path) { co_return statfsSync(path); }

Promise<void> fsync(const std::string& path) {
    return runFsWork<void>([path]() { fsyncSync(path); });
}

Promise<void> fdatasync(const std::string& path) {
    return runFsWork<void>([path]() { fdatasyncSync(path); });
}

Promise<Array<std::string>> glob(const std::string& pattern, const std::string& cwd) {
    return runFsWork<Array<std::string>>(
        [pattern, cwd]() { return makeArray<std::string>(globSync(pattern, cwd)); });
}

Promise<Array<std::string>> glob(const Array<std::string>& patterns, const std::string& cwd) {
    return runFsWork<Array<std::string>>([patterns, cwd]() {
        return makeArray<std::string>(globSync(patterns, cwd));
    });
}

}  // namespace cp3::runtime::fs
