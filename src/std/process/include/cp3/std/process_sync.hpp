// The synchronous process surface needs no event loop or child process support.
#pragma once

#include "cp3/core/value.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace cp3::runtime::buffer {
class Buffer;
}

namespace cp3::runtime::process {

// -----------------------------------------------------------------------------
// exit (core, unchanged since the D72 split)
// -----------------------------------------------------------------------------
inline void exit(std::int32_t code) {
    // Flush both process streams and any native stdio writes before exit.
    std::fflush(nullptr);
    std::exit(static_cast<int>(code));
}

// A function-local static in an inline function is shared by all generated
// translation units. Only initArgv writes it, before user code can start workers.
inline std::vector<std::string>& argvStore() {
    static std::vector<std::string> store;
    return store;
}

// Read the size without materializing a fresh mutable argument array.
inline std::size_t argvLength() {
    const auto& store = argvStore();
    return store.empty() ? 1 : store.size();
}

inline void initArgv(int argc, char** argvPtr) {
    std::vector<std::string>& store = argvStore();
    store.clear();
    if (argc > 0) store.reserve(static_cast<std::size_t>(argc));
    for (int i = 0; i < argc; ++i) {
        store.emplace_back(argvPtr[i] != nullptr ? argvPtr[i] : "");
    }
}

inline Array<std::string> argv() {
    const std::vector<std::string>& store = argvStore();
    if (store.empty()) return makeArray(std::vector<std::string>{"cp3"});
    return makeArray(store);
}

// Only a direct indexed read can borrow the startup snapshot. Passing
// argv as a mutable array still returns an independent copy above.
inline const std::vector<std::string>* argvForRead() {
    const auto& store = argvStore();
    if (!store.empty()) return &store;
    static const std::vector<std::string> fallback{"cp3"};
    return &fallback;
}

// -----------------------------------------------------------------------------
// stdio: writable streams surfaced as `process.stdout` / `process.stderr`
// (docs §04). These are typed as `StdioStream` so `.write` resolves even though
// the surface is just a plain write with no newline.
// -----------------------------------------------------------------------------
class StdioStream {
public:
    /// Write `text` directly to the underlying stream (stdout/stderr) with
    /// no newline appended, then flush. The stream lives for the program's lifetime.
    virtual void write(const std::string& text) = 0;
    /// Write the buffer's raw bytes (embedded NULs included, no newline),
    /// then flush.
    virtual void write(const ::cp3::runtime::buffer::Buffer& buffer) = 0;
    /// Write every buffer's raw bytes in order, with a single flush at the
    /// end. An empty list is a no-op.
    virtual void writev(
        const std::vector<::cp3::runtime::buffer::Buffer>& buffers) = 0;
    /// Flush the underlying stream.
    virtual void flush() = 0;
    /// Whether the underlying stream is attached to a terminal.
    virtual bool isTTY() const = 0;
    /// Terminal width in columns (0 when the stream is not a TTY).
    virtual double columns() const = 0;
    /// Terminal height in rows (0 when the stream is not a TTY).
    virtual double rows() const = 0;
    virtual ~StdioStream() = default;
};

StdioStream& processStdout();
StdioStream& processStderr();

}  // namespace cp3::runtime::process
