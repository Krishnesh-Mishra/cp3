// Synchronous process streams. Keep terminal probes separate from stdin,
// child processes and libuv so an output-only program can link this unit alone.
#include "cp3/std/process_sync.hpp"
#include "cp3/std/buffer.hpp"

#include <string_view>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace cp3::runtime::process {

// -----------------------------------------------------------------------------
// stdout / stderr streams
// -----------------------------------------------------------------------------
// Each surface gets its own stream object; the stream's constructor chooses
// the target C++ stream, so `stdout.write` and `stderr.write` reach the right
// place with no `this`-pointer tricks.
namespace {
    // One concrete stream per C++ stream; `toStderr_` selects the fd / console
    // handle for the TTY probes (fd 1 vs 2, STD_OUTPUT vs STD_ERROR).
    class Stream : public process::StdioStream {
    public:
        Stream(std::ostream* out, bool toStderr)
            : out_(out), toStderr_(toStderr) {}
        void write(const std::string& text) override {
            if (out_) {
                *out_ << text;
                out_->flush();
            }
        }
        void write(const ::cp3::runtime::buffer::Buffer& buffer) override {
            if (!out_) return;
            writeBytes(buffer.view());
            out_->flush();
        }
        void writev(
            const std::vector<::cp3::runtime::buffer::Buffer>& buffers) override {
            if (!out_) return;
            for (const auto& buffer : buffers) writeBytes(buffer.view());
            out_->flush();  // the single flush at the end (empty list: no-op)
        }
        void flush() override {
            if (out_) out_->flush();
        }
        bool isTTY() const override { return terminalIsTTY(); }
        double columns() const override {
            double cols = 0.0, rows = 0.0;
            terminalSize(cols, rows);
            return cols;
        }
        double rows() const override {
            double cols = 0.0, rows = 0.0;
            terminalSize(cols, rows);
            return rows;
        }

    private:
        void writeBytes(std::string_view bytes) {
            if (!bytes.empty()) {
                out_->write(bytes.data(),
                            static_cast<std::streamsize>(bytes.size()));
            }
        }
#if defined(_WIN32)
        HANDLE stdHandle() const {
            return GetStdHandle(toStderr_ ? STD_ERROR_HANDLE
                                          : STD_OUTPUT_HANDLE);
        }
        bool terminalIsTTY() const {
            const HANDLE handle = stdHandle();
            if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
                return false;
            }
            CONSOLE_SCREEN_BUFFER_INFO info{};
            return GetConsoleScreenBufferInfo(handle, &info) != 0;
        }
        void terminalSize(double& cols, double& rows) const {
            cols = 0.0;
            rows = 0.0;
            const HANDLE handle = stdHandle();
            if (handle == nullptr || handle == INVALID_HANDLE_VALUE) return;
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if (GetConsoleScreenBufferInfo(handle, &info) != 0) {
                cols = static_cast<double>(info.dwSize.X);
                rows = static_cast<double>(info.dwSize.Y);
            }
        }
#else
        int fd() const { return toStderr_ ? 2 : 1; }
        bool terminalIsTTY() const { return ::isatty(fd()) != 0; }
        void terminalSize(double& cols, double& rows) const {
            cols = 0.0;
            rows = 0.0;
            struct winsize ws {};
            if (::isatty(fd()) != 0 &&
                ::ioctl(fd(), TIOCGWINSZ, &ws) == 0) {
                cols = static_cast<double>(ws.ws_col);
                rows = static_cast<double>(ws.ws_row);
            }
        }
#endif
        std::ostream* out_;
        bool toStderr_;
    };
    Stream& kStdout() { static Stream s(&std::cout, false); return s; }
    Stream& kStderr() { static Stream s(&std::cerr, true); return s; }
}  // namespace

process::StdioStream& processStdout() { return kStdout(); }
process::StdioStream& processStderr() { return kStderr(); }

}  // namespace cp3::runtime::process
