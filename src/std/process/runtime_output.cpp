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
// Share stdio with console output. This keeps the flush boundary without
// linking the iostream locale machinery into a write-only program.
namespace {
    class Stream : public process::StdioStream {
    public:
        explicit Stream(bool toStderr) : toStderr_(toStderr) {}
        void write(const std::string& text) override { writeAndFlush(text); }
        void write(const ::cp3::runtime::buffer::Buffer& buffer) override {
            writeAndFlush(buffer.view());
        }
        void writev(
            const std::vector<::cp3::runtime::buffer::Buffer>& buffers) override {
            auto* stream = destination();
            for (const auto& buffer : buffers) writeBytes(stream, buffer.view());
            std::fflush(stream);
        }
        void flush() override { std::fflush(destination()); }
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
        std::FILE* destination() const {
            // Preserve the stdout-before-stderr order of the tied streams.
            if (toStderr_) std::fflush(stdout);
            return toStderr_ ? stderr : stdout;
        }
        static void writeBytes(std::FILE* stream, std::string_view bytes) {
            if (!bytes.empty()) std::fwrite(bytes.data(), 1, bytes.size(), stream);
        }
        void writeAndFlush(std::string_view bytes) const {
            auto* stream = destination();
            writeBytes(stream, bytes);
            std::fflush(stream);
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
        bool toStderr_;
    };
    Stream& kStdout() { static Stream s(false); return s; }
    Stream& kStderr() { static Stream s(true); return s; }
}  // namespace

process::StdioStream& processStdout() { return kStdout(); }
process::StdioStream& processStderr() { return kStderr(); }

}  // namespace cp3::runtime::process
