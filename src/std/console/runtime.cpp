// =============================================================================
// src/std/console/runtime.cpp - D49 rendering, the console output surface, and
// the D76 window show/hide.
// =============================================================================
#include "cp3/std/console.hpp"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace cp3::runtime {
namespace {

// JS-style single-quoted string, used for strings *nested* in arrays/objects.
std::string quote(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 2);
    out += '\'';
    for (char c : value) {
        switch (c) {
            case '\'':
                out += "\\'";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                out += c;
                break;
        }
    }
    out += '\'';
    return out;
}

// C stdio, not std::cout/std::cerr, on purpose (same note as print/println in
// core/runtime.cpp): including <iostream> gives every program that imports
// std/console the ios_base::Init static initializer and the full locale facet
// machinery it builds - hundreds of KB of linked code and pure startup cost for
// a program that only prints. With the default sync_with_stdio(true), std::cout
// lands in the same stdout buffer anyway, so these calls have identical
// ordering semantics.
#if defined(_WIN32)
// The console handle behind `stream` (stdout/stderr only), or null when the
// stream is redirected. Resolved once on first use: GetStdHandle is a table
// lookup, and the target of a process's standard handles does not move.
HANDLE consoleHandleFor(std::FILE* stream) {
    static const HANDLE kStdout = [] {
        const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        return handle != nullptr && handle != INVALID_HANDLE_VALUE &&
                       GetConsoleMode(handle, &mode) != 0
                   ? handle
                   : nullptr;
    }();
    static const HANDLE kStderr = [] {
        const HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
        DWORD mode = 0;
        return handle != nullptr && handle != INVALID_HANDLE_VALUE &&
                       GetConsoleMode(handle, &mode) != 0
                   ? handle
                   : nullptr;
    }();
    if (stream == stdout) return kStdout;
    if (stream == stderr) return kStderr;
    return nullptr;
}
#endif

void writeLine(std::FILE* stream, std::string_view text) {
#if defined(_WIN32)
    if (HANDLE console = consoleHandleFor(stream)) {
        // One WriteFile for the whole line: the per-call cost dominates on a
        // Windows console. Flush stdio first so bytes buffered through it by
        // other callers keep their order (an empty buffer makes this a
        // no-op, not a syscall). The CRT's text mode expands every '\n' to
        // "\r\n" when writing to a console; reproduce that expansion -
        // embedded newlines included - so the bytes match the old path.
        std::fflush(stream);
        std::string line;
        line.reserve(text.size() + 2);
        for (char c : text) {
            if (c == '\n') {
                line += "\r\n";
            } else {
                line.push_back(c);
            }
        }
        line += "\r\n";
        const char* next = line.data();
        std::size_t left = line.size();
        while (left > 0) {
            const DWORD chunk = static_cast<DWORD>(
                left > (1u << 30) ? (1u << 30) : left);
            DWORD written = 0;
            if (!WriteFile(console, next, chunk, &written, nullptr) ||
                written == 0) {
                break;
            }
            next += written;
            left -= written;
        }
        return;
    }
#endif
    // One buffered write per flush: the newline rides in the same fwrite
    // instead of a second fputc call, through the same stdio buffer (and
    // the same CRT text-mode translation) as before. The text arrives as a
    // view, so this copy is the only one left on this path; the per-call
    // fflush below is kept deliberately (see the note at writeLineStdout).
    std::string line(text.data(), text.size());
    line.push_back('\n');
    std::fwrite(line.data(), 1, line.size(), stream);
    std::fflush(stream);
}

}  // namespace

std::string quoteString(const std::string& value) { return quote(value); }

std::string formatValue(double value) { return toString(value); }

std::string formatValue(const std::string& value) { return value; }

std::string formatValue(bool value) { return toString(value); }

std::string formatValue(std::nullptr_t value) { return toString(value); }

std::string formatValue(Undefined value) { return toString(value); }

std::string formatNested(const std::string& value) { return quote(value); }

std::string formatObject(
    std::initializer_list<std::pair<std::string_view, std::string>> fields) {
    if (fields.size() == 0) {
        return "{}";
    }
    std::string out = "{ ";
    bool first = true;
    for (const std::pair<std::string_view, std::string>& field : fields) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += std::string(field.first);
        out += ": ";
        out += field.second;
    }
    out += " }";
    return out;
}

namespace console {
namespace detail {

std::string join(const std::vector<std::string>& parts) {
    std::string out;
    // One allocation: size the result exactly instead of growing (and
    // re-copying) it part by part.
    std::size_t total = parts.empty() ? 0 : parts.size() - 1;
    for (const std::string& part : parts) {
        total += part.size();
    }
    out.reserve(total);
    bool first = true;
    for (const std::string& part : parts) {
        if (!first) {
            out += ' ';
        }
        first = false;
        out += part;
    }
    return out;
}

}  // namespace detail

void writeLineStdout(const std::string& text) {
    // Open console groups indent every stdout line by two spaces per level.
    // At depth zero (the ordinary case) the indent is empty, so pass the text
    // itself as a view instead of copying it into an indented string first.
    // writeLine still fflushes per call on both of its paths - on the Windows
    // console it must drain stdio before the raw WriteFile (ordering), and on
    // the stdio path the flush is what makes a line appear immediately even
    // when stdout is a pipe/file; that timing is observable, so it stays.
    if (groupDepthStorage() == 0) {
        writeLine(stdout, text);
        return;
    }
    writeLine(stdout, groupIndentText() + text);
}
void writeLineStderr(const std::string& text) { writeLine(stderr, text); }

void clear() {
    // ANSI clear-screen + cursor home (spec: console.clear()).
    std::fputs("\x1b[2J\x1b[H", stdout);
    std::fflush(stdout);
}

// D76: hide/show the process's own console window. Windows only, and a
// documented no-op when the process has no console window (GetConsoleWindow
// returns NULL: piped output, a service). Never throws; the window's contents
// and the event loop are untouched, so printing continues into the hidden
// buffer.
void hide() {
#if defined(_WIN32)
    if (HWND window = GetConsoleWindow()) {
        ShowWindow(window, SW_HIDE);
    }
#endif
}

void show() {
#if defined(_WIN32)
    if (HWND window = GetConsoleWindow()) {
        ShowWindow(window, SW_SHOW);
    }
#endif
}

}  // namespace console

}  // namespace cp3::runtime
