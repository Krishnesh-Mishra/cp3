#include "detail/core/commands.hpp"

#include <array>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "cp3/meta/version.hpp"
#include "cp3_docs_data.hpp"
#include "detail/core/docs.hpp"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <csignal>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#endif

namespace cp3::cli {
namespace {

#if defined(_WIN32)
using Socket = SOCKET;
constexpr Socket kInvalidSocket = INVALID_SOCKET;
void closeSocket(Socket socket) { closesocket(socket); }
#else
using Socket = int;
constexpr Socket kInvalidSocket = -1;
void closeSocket(Socket socket) { ::close(socket); }
#endif

// ---------------------------------------------------------------------------
// Background-server state for `cp3 docs` / `cp3 docs stop`.
//
// `cp3 docs` forks a detached copy of itself (`docs --serve`) and returns;
// the child records its pid + port in a small state file in the OS temp
// directory so a later `cp3 docs stop` (or a repeat `cp3 docs`, which just
// reprints the URLs) can find it. One server per machine is enough for a
// local documentation viewer.
// ---------------------------------------------------------------------------

std::filesystem::path docsStatePath() {
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
    if (ec) dir = ".";
    return dir / "cp3-docs-state.txt";
}

struct DocsServerState {
    std::uint32_t pid = 0;
    std::uint16_t port = 0;
};

bool readDocsState(DocsServerState& state) {
    std::ifstream in(docsStatePath());
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("pid=", 0) == 0) {
            state.pid = static_cast<std::uint32_t>(std::stoul(line.substr(4)));
        } else if (line.rfind("port=", 0) == 0) {
            state.port = static_cast<std::uint16_t>(std::stoul(line.substr(5)));
        }
    }
    return state.pid != 0 && state.port != 0;
}

void writeDocsState(std::uint32_t pid, std::uint16_t port) {
    const std::filesystem::path path = docsStatePath();
    const std::filesystem::path tmp = path.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return;
        out << "pid=" << pid << "\nport=" << port << "\n";
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::copy_file(tmp, path,
                                     std::filesystem::copy_options::overwrite_existing, ec);
        std::filesystem::remove(tmp, ec);
    }
}

void removeDocsState() {
    std::error_code ec;
    std::filesystem::remove(docsStatePath(), ec);
}

std::uint32_t currentPid() {
#if defined(_WIN32)
    return static_cast<std::uint32_t>(GetCurrentProcessId());
#else
    return static_cast<std::uint32_t>(::getpid());
#endif
}

bool docsProcessAlive(std::uint32_t pid) {
    if (pid == 0) return false;
#if defined(_WIN32)
    HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (handle == nullptr) return false;
    DWORD code = 0;
    const BOOL ok = GetExitCodeProcess(handle, &code);
    CloseHandle(handle);
    return ok != FALSE && code == STILL_ACTIVE;
#else
    if (::kill(static_cast<pid_t>(pid), 0) == 0) return true;
    return errno == EPERM;
#endif
}

bool terminateDocsProcess(std::uint32_t pid) {
#if defined(_WIN32)
    HANDLE handle = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
    if (handle == nullptr) return false;
    const BOOL ok = TerminateProcess(handle, 0);
    if (ok != FALSE) WaitForSingleObject(handle, 2000);
    CloseHandle(handle);
    return ok != FALSE;
#else
    return ::kill(static_cast<pid_t>(pid), SIGTERM) == 0;
#endif
}

void printDocsServerLines(std::uint16_t port, bool alreadyRunning) {
    std::fprintf(stdout, "The CP3 documentation server is %s.\n",
                 alreadyRunning ? "already running" : "running in the background");
    std::fprintf(stdout, "  For humans, open http://127.0.0.1:%u/ in a browser.\n",
                 static_cast<unsigned>(port));
    std::fprintf(stdout, "  For AI agents, use http://127.0.0.1:%u/llms.txt\n",
                 static_cast<unsigned>(port));
    std::fputs("Stop it any time with: cp3 docs stop\n", stdout);
    std::fflush(stdout);
}

std::filesystem::path selfExePath() {
#if defined(_WIN32)
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length > 0 && length < MAX_PATH) return std::filesystem::path(buffer);
#elif defined(__linux__)
    char buffer[4096];
    const ssize_t length = ::readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length > 0) {
        buffer[length] = '\0';
        return std::filesystem::path(buffer);
    }
#elif defined(__APPLE__)
    char buffer[4096];
    std::uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) == 0) return std::filesystem::path(buffer);
#endif
    return executableDirectory() /
           (std::filesystem::path(
#if defined(_WIN32)
               "cp3c.exe"
#else
               "cp3c"
#endif
               ));
}

// Starts a detached copy of this executable serving the docs (`docs --serve`).
bool spawnDocsServerDetached(std::uint16_t port) {
    const std::filesystem::path exe = selfExePath();
    if (exe.empty()) return false;
    const std::string portArg = std::to_string(port);
#if defined(_WIN32)
    std::wstring command = L"\"" + exe.wstring() + L"\" docs --serve --port " +
                           std::to_wstring(port);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                                   DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr,
                                   nullptr, &startup, &info);
    if (ok == FALSE) return false;
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return true;
#else
    const pid_t pid = ::fork();
    if (pid < 0) return false;
    if (pid == 0) {
        ::setsid();
        const int devnull = ::open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            ::dup2(devnull, STDIN_FILENO);
            ::dup2(devnull, STDOUT_FILENO);
            ::dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO) ::close(devnull);
        }
        const std::string exeText = exe.string();
        ::execl(exeText.c_str(), exeText.c_str(), "docs", "--serve", "--port",
                portArg.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    return true;
#endif
}

std::string htmlEscape(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (const char ch : input) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

std::string fileUrl(const std::filesystem::path& path) {
    std::string raw = std::filesystem::absolute(path).generic_string();
#if defined(_WIN32)
    if (raw.size() >= 2 && raw[1] == ':') raw.insert(raw.begin(), '/');
#endif
    constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded = "file://";
    for (const unsigned char ch : raw) {
        if (std::isalnum(ch) || ch == '/' || ch == ':' || ch == '-' ||
            ch == '_' || ch == '.' || ch == '~') {
            encoded.push_back(static_cast<char>(ch));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[ch >> 4]);
            encoded.push_back(hex[ch & 0x0F]);
        }
    }
    return encoded;
}

struct DocSection {
    std::string slug;
    std::string title;
    std::string chapter;
    std::string markdown;
};

std::vector<std::string> terms(std::string_view text) {
    static const std::unordered_set<std::string> stop = {
        "about", "after", "also", "and", "are", "can", "chapter", "does",
        "for", "from", "have", "into", "its", "not", "one", "only", "that",
        "the", "their", "then", "this", "through", "use", "when", "where",
        "which", "with", "will", "you", "your", "cp3", "compiler", "value",
        "values", "function", "functions", "type", "types"
    };
    std::vector<std::string> out;
    std::string word;
    for (const unsigned char ch : text) {
        if (std::isalnum(ch)) {
            word.push_back(static_cast<char>(std::tolower(ch)));
        } else if (!word.empty()) {
            if (word.size() >= 2 && !stop.contains(word)) out.push_back(word);
            word.clear();
        }
    }
    if (word.size() >= 2 && !stop.contains(word)) out.push_back(word);
    return out;
}

std::vector<DocSection> docSections() {
    std::vector<DocSection> sections;
    sections.reserve(std::size(docs::kEntries));
    for (const docs::Entry& entry : docs::kEntries) {
        sections.push_back(DocSection{std::string(entry.slug),
                                     std::string(entry.title),
                                     std::string(entry.chapter),
                                     std::string(entry.markdown)});
    }
    return sections;
}

struct RankedSection {
    DocSection section;
    double score = 0.0;
};

std::vector<RankedSection> relatedSections(const Diagnostic& diagnostic) {
    const std::vector<DocSection> sections = docSections();
    if (sections.empty()) return {};
    std::string query = diagnostic.message;
    for (const DiagnosticNote& note : diagnostic.notes) query += " " + note.message;
    for (const std::string& suggestion : diagnostic.suggestions) query += " " + suggestion;
    const std::vector<std::string> queryTerms = terms(query);
    std::unordered_map<std::string, std::size_t> documentFrequency;
    std::vector<std::unordered_map<std::string, std::size_t>> counts(sections.size());
    for (std::size_t i = 0; i < sections.size(); ++i) {
        for (const std::string& term : terms(sections[i].title + " " +
                                             sections[i].chapter + " " +
                                             sections[i].markdown)) {
            ++counts[i][term];
        }
        for (const auto& entry : counts[i]) ++documentFrequency[entry.first];
    }
    std::unordered_map<std::string, std::size_t> queryCounts;
    for (const std::string& term : queryTerms) ++queryCounts[term];
    const auto idf = [&](const std::string& term) {
        const auto found = documentFrequency.find(term);
        const std::size_t df = found == documentFrequency.end() ? 0 : found->second;
        return std::log(1.0 + (static_cast<double>(sections.size()) + 1.0) /
                                   (static_cast<double>(df) + 1.0));
    };
    double queryNorm = 0.0;
    std::unordered_map<std::string, double> queryWeights;
    for (const auto& entry : queryCounts) {
        const double weight = std::log1p(static_cast<double>(entry.second)) * idf(entry.first);
        queryWeights.emplace(entry.first, weight);
        queryNorm += weight * weight;
    }
    queryNorm = std::sqrt(queryNorm);
    std::vector<RankedSection> ranked;
    ranked.reserve(sections.size());
    for (std::size_t i = 0; i < sections.size(); ++i) {
        double dot = 0.0;
        double norm = 0.0;
        for (const auto& entry : counts[i]) {
            const double weight = std::log1p(static_cast<double>(entry.second)) * idf(entry.first);
            norm += weight * weight;
            const auto queryWeight = queryWeights.find(entry.first);
            if (queryWeight != queryWeights.end()) dot += weight * queryWeight->second;
        }
        const double score = (norm == 0.0 || queryNorm == 0.0)
            ? 0.0 : dot / (std::sqrt(norm) * queryNorm);
        ranked.push_back(RankedSection{sections[i], score});
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const RankedSection& left,
                                                       const RankedSection& right) {
        return left.score > right.score;
    });
    if (ranked.size() > 3) ranked.resize(3);
    return ranked;
}

std::string excerpt(std::string text) {
    constexpr std::size_t limit = 280;
    for (char& ch : text) {
        if (ch == '\n' || ch == '\r' || ch == '\t' || ch == '`' ||
            ch == '#' || ch == '*' || ch == '-' || ch == '[' || ch == ']' ||
            ch == '(' || ch == ')') ch = ' ';
    }
    std::string compact;
    compact.reserve(text.size());
    bool space = true;
    for (const char ch : text) {
        if (std::isspace(static_cast<unsigned char>(ch))) {
            if (!space) compact.push_back(' ');
            space = true;
        } else {
            compact.push_back(ch);
            space = false;
        }
    }
    text = std::move(compact);
    if (text.size() > limit) {
        text.resize(limit);
        text += "…";
    }
    return text;
}

std::string makeDiagnosticHtml(const Diagnostic& diagnostic) {
    std::ostringstream html;
    html << "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>CP3 diagnostic " << htmlEscape(diagnostic.code)
         << "</title><style>"
            "body{margin:0;background:#171a1d;color:#e5e8ea;font:15px/1.65 Segoe UI,Arial,sans-serif}"
            "main{max-width:850px;margin:52px auto;padding:0 24px;animation:enter .24s ease both}@keyframes enter{from{opacity:0;transform:translateY(6px)}to{opacity:1;transform:translateY(0)}}.brand{font-size:12px;letter-spacing:.08em;text-transform:uppercase;color:#83b6d2;font-weight:700}"
            "h1{font-size:30px;letter-spacing:-.03em;margin:10px 0 4px}"
            ".code{font:600 13px Consolas,monospace;color:#a8d3ea;background:#24343d;border-radius:4px;padding:3px 8px}"
            ".panel{background:#202428;border:0;border-radius:8px;padding:18px 20px;margin:20px 0}"
            ".where{color:#adb6bd;font-size:13px}.excerpt{white-space:pre-wrap;background:#22272b;padding:14px;border-radius:6px;font:13px/1.6 Consolas,monospace;overflow:auto}"
            "a{color:#83b6d2;text-decoration:none}a:hover{text-decoration:underline}li{margin:5px 0}"
            "</style></head><body><main><div class=\"brand\">CP3 compiler help</div><h1>Compiler diagnostic</h1><p><span class=\"code\">"
         << htmlEscape(diagnostic.code) << "</span> &nbsp; "
         << htmlEscape(diagnostic.message) << "</p>";
    if (diagnostic.span.valid() && diagnostic.span.file != nullptr) {
        const auto line = diagnostic.span.begin.line == 0 ? 1 : diagnostic.span.begin.line;
        const auto col = diagnostic.span.begin.column == 0 ? 1 : diagnostic.span.begin.column;
        html << "<p class=\"where\">" << htmlEscape(diagnostic.span.file->path)
             << ':' << line << ':' << col << "</p><div class=\"panel\"><strong>Source</strong><pre class=\"excerpt\">"
             << htmlEscape(diagnostic.span.file->lineText(line)) << "\n";
        for (std::uint32_t i = 1; i < col && i < 500; ++i) html << ' ';
        html << "^</pre></div>";
    }
    if (!diagnostic.notes.empty()) {
        html << "<div class=\"panel\"><strong>Related notes</strong><ul>";
        for (const DiagnosticNote& note : diagnostic.notes) {
            html << "<li>" << htmlEscape(note.message) << "</li>";
        }
        html << "</ul></div>";
    }
    if (!diagnostic.suggestions.empty()) {
        html << "<div class=\"panel\"><strong>Suggested next steps</strong><ul>";
        for (const std::string& suggestion : diagnostic.suggestions) {
            html << "<li>" << htmlEscape(suggestion) << "</li>";
        }
        html << "</ul></div>";
    }
    const std::vector<RankedSection> matches = relatedSections(diagnostic);
    html << "<div class=\"panel\"><strong>Related guide sections</strong>"
            "<p>Ranked by TF-IDF cosine similarity between this diagnostic text "
            "and the text of each guide section. Scores rank text overlap; they "
            "are not probabilities or guarantees.</p><ol>";
    for (const RankedSection& match : matches) {
        html << "<li><strong>" << htmlEscape(match.section.title)
             << "</strong> <span class=\"where\">similarity "
             << match.score << "</span><p>" << htmlEscape(excerpt(match.section.markdown))
             << "</p></li>";
    }
    html << "</ol></div>";
    html << "<div class=\"panel\"><strong>What to do</strong><p>Use the code "
            "<span class=\"code\">" << htmlEscape(diagnostic.code)
         << "</span> to find this diagnostic in the CP3 language guide. Start with "
            "the source location above, then apply any suggested correction. "
            "The page is a local copy created by this compiler invocation. Run "
            "<code>cp3 docs</code> to browse the full guide.</p></div>"
            "</main></body></html>";
    return html.str();
}

bool parsePort(std::string_view value, std::uint16_t& port) {
    if (value.empty()) return false;
    unsigned parsed = 0;
    for (const char ch : value) {
        if (ch < '0' || ch > '9') return false;
        parsed = parsed * 10 + static_cast<unsigned>(ch - '0');
        if (parsed > 65535) return false;
    }
    port = static_cast<std::uint16_t>(parsed);
    return true;
}

bool sendAll(Socket socket, std::string_view data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
#if defined(_WIN32)
        const int sent = ::send(socket, data.data() + offset,
                                static_cast<int>(data.size() - offset), 0);
#else
        const auto sent = ::send(socket, data.data() + offset,
                                 data.size() - offset, 0);
#endif
        if (sent <= 0) return false;
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

std::string jsonEscape(std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(value.size() + 16);
    for (const unsigned char ch : value) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    out += "\\u00";
                    out.push_back(hex[ch >> 4]);
                    out.push_back(hex[ch & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(ch));
                }
        }
    }
    return out;
}

std::string docsJson() {
    std::string json = "[";
    bool first = true;
    for (const docs::Entry& entry : docs::kEntries) {
        if (!first) json.push_back(',');
        first = false;
        json += "{\"slug\":\"" + jsonEscape(entry.slug) +
                "\",\"title\":\"" + jsonEscape(entry.title) +
                "\",\"chapter\":\"" + jsonEscape(entry.chapter) +
                "\",\"markdown\":\"" + jsonEscape(entry.markdown) + "\"}";
    }
    json.push_back(']');
    return json;
}

const docs::Entry* findDocEntry(std::string_view slug) {
    for (const docs::Entry& entry : docs::kEntries) {
        if (entry.slug == slug) return &entry;
    }
    return nullptr;
}

// The agent entry point served at /llms.txt: agent-first rules up top, then
// an index of every bundled page (same source pages as the viewer, grouped
// by chapter, linked as <slug>.md on this same server). Keep the rules in
// sync with docs/site/scripts/generate-llms.mjs, which emits the website copy.
std::string buildLlmsTxt() {
    std::string out;
    out.reserve(96 * 1024);
    out += "# CP3\n\n";
    out += "> CP3 compiles TypeScript-shaped `.cp3` source ahead of time to a "
           "native executable through C++ (this server is `" +
           versionString() +
           " docs`, so these are the docs for the installed compiler). There "
           "is no JavaScript runtime and no npm: `std/*` is the standard "
           "library.\n\n";
    out += "Read this file first, then fetch only the linked `<page>.md` pages "
           "your task needs. Do not guess CP3 from TypeScript knowledge: it "
           "looks like TypeScript but differs in the rules below. Verify every "
           "change with `cp3 check <file>` before `cp3 run` or `cp3 build`.\n\n";
    out += "Rules that trip agents up:\n\n";
    out += "- Types: no `any`, no `unknown`, and `void` is not a valid return "
           "annotation (write `: undefined`).\n";
    out += "- Numbers: native widths everywhere - integer literals start at "
           "`i32` and widen (`i64`, `u64`, `i128`, `u128`), fractions are "
           "`f64`, lengths are `usize`. No implicit numeric conversions; "
           "parse text with `parseTo<T>(value)`. Integer overflow traps.\n";
    out += "- Conditions must be `boolean` (`if (x > 0)`, never `if (x)`). An "
           "out-of-range array index throws at runtime.\n";
    out += "- Plain objects/classes have a fixed shape: no dynamic keys, no "
           "`for...in`, no `delete` - use `Map<K, V>` from `std/collections` "
           "for runtime-keyed data.\n";
    out += "- Imports are `std/...` modules or relative local modules only; "
           "npm and Node packages do not import into CP3.\n";
    out += "- Workflow: `cp3 init` scaffolds a project, `cp3 check` "
           "type-checks without building, `cp3 run` builds and runs, "
           "`cp3 build` produces the executable under `.cp3/out/`.\n";
    out += "- Fix the first diagnostic first; `CPxxxx` codes are stable, so "
           "search these docs by code or topic instead of guessing a fix.\n";

    std::vector<const docs::Entry*> entries;
    entries.reserve(std::size(docs::kEntries));
    for (const docs::Entry& entry : docs::kEntries) entries.push_back(&entry);
    std::sort(entries.begin(), entries.end(),
              [](const docs::Entry* a, const docs::Entry* b) { return a->slug < b->slug; });
    std::string currentChapter;
    for (const docs::Entry* entry : entries) {
        if (entry->chapter != currentChapter) {
            currentChapter.assign(entry->chapter);
            out += "\n## ";
            out += entry->chapter;
            out += "\n\n";
        }
        out += "- [";
        out += entry->title;
        out += "](";
        out += entry->slug;
        out += ".md)\n";
    }
    return out;
}

void serveOne(Socket client) {
    std::array<char, 2048> request{};
#if defined(_WIN32)
    const int count = ::recv(client, request.data(),
                             static_cast<int>(request.size() - 1), 0);
#else
    const auto count = ::recv(client, request.data(), request.size() - 1, 0);
#endif
    const std::string_view line(request.data(), count > 0
        ? static_cast<std::size_t>(count) : 0);
    const bool get = line.substr(0, 4) == "GET ";
    const std::size_t pathStart = get ? 4 : 0;
    const std::size_t pathEnd = get ? line.find(' ', pathStart) : std::string_view::npos;
    const std::string_view route = pathEnd == std::string_view::npos
        ? std::string_view{} : line.substr(pathStart, pathEnd - pathStart);
    // Strip any query string before routing.
    std::string_view path = route;
    if (const std::size_t query = path.find('?'); query != std::string_view::npos) {
        path = path.substr(0, query);
    }
    int status = 200;
    std::string contentType = "text/html; charset=utf-8";
    std::string generated;
    std::string_view body;
    if (!get) {
        status = 400;
        contentType = "text/plain; charset=utf-8";
        body = "Bad request\n";
    } else if (path == "/api/docs") {
        contentType = "application/json; charset=utf-8";
        generated = docsJson();
        body = generated;
    } else if (path == "/llms.txt") {
        contentType = "text/plain; charset=utf-8";
        static const std::string llms = buildLlmsTxt();
        body = llms;
    } else if (path == "/" || path == "/docs" || path == "/docs/") {
        body = docs::kViewerHtml;
    } else if (path.size() > 4 && path.front() == '/' && path.ends_with(".md")) {
        if (const docs::Entry* entry = findDocEntry(path.substr(1, path.size() - 4))) {
            contentType = "text/markdown; charset=utf-8";
            body = entry->markdown;
        } else {
            status = 404;
            contentType = "text/plain; charset=utf-8";
            generated = "Not found: " + std::string(path) + "\n";
            body = generated;
        }
    } else {
        status = 404;
        contentType = "text/plain; charset=utf-8";
        generated = "Not found: " + std::string(path) + "\n";
        body = generated;
    }
    const std::string header = std::string(status == 200 ? "HTTP/1.1 200 OK\r\n" :
                                         status == 404 ? "HTTP/1.1 404 Not Found\r\n" :
                                                       "HTTP/1.1 400 Bad Request\r\n") +
        "Content-Type: " + contentType +
        "\r\nCache-Control: no-store\r\n" +
        "Content-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\n\r\n";
    sendAll(client, header);
    sendAll(client, body);
    closeSocket(client);
}

}  // namespace

std::string writeDiagnosticHelpPage(const Diagnostic& diagnostic) {
    std::error_code ec;
    const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
    if (ec) return {};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string safeCode = diagnostic.code.empty() ? "unknown" : diagnostic.code;
    const auto path = temp / ("cp3-diagnostic-" + safeCode + "-" +
                              std::to_string(stamp) + ".html");
    std::ofstream page(path, std::ios::binary | std::ios::trunc);
    if (!page) return {};
    page << makeDiagnosticHtml(diagnostic);
    page.close();
    if (!page) return {};
    return fileUrl(path);
}

int cmdDocs(const std::vector<std::string>& args) {
    // `cp3 docs stop` ends the background server started by `cp3 docs`.
    if (args.size() >= 2 && args[1] == "stop") {
        if (args.size() != 2) {
            std::fputs("usage: cp3 docs stop\n", stderr);
            return kExitUsageError;
        }
        DocsServerState state;
        if (!readDocsState(state)) {
            std::fputs("The CP3 documentation server is not running.\n", stdout);
            return kExitSuccess;
        }
        if (!docsProcessAlive(state.pid)) {
            removeDocsState();
            std::fputs("The CP3 documentation server was not running.\n", stdout);
            return kExitSuccess;
        }
        terminateDocsProcess(state.pid);
        for (int i = 0; i < 40 && docsProcessAlive(state.pid); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        removeDocsState();
        std::fprintf(stdout, "Stopped the CP3 documentation server (port %u).\n",
                     static_cast<unsigned>(state.port));
        return kExitSuccess;
    }

    std::uint16_t port = 0;
    bool foreground = false;
    bool serve = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--help" || args[i] == "-h") {
            std::fputs("Usage: cp3 docs [--port <0-65535>] [--foreground]\n"
                       "       cp3 docs stop\n"
                       "Serve the documentation bundled in this compiler on localhost.\n"
                       "By default the server runs in the background on a free port;\n"
                       "stop it with `cp3 docs stop`. Humans open "
                       "http://127.0.0.1:<port>/,\n"
                       "AI agents read http://127.0.0.1:<port>/llms.txt\n",
                       stdout);
            return kExitSuccess;
        }
        if (args[i] == "--port" && i + 1 < args.size()) {
            if (!parsePort(args[++i], port)) {
                std::fputs("cp3c docs: --port must be an integer from 0 to 65535\n", stderr);
                return kExitUsageError;
            }
            continue;
        }
        if (args[i] == "--foreground") {
            foreground = true;
            continue;
        }
        if (args[i] == "--serve") {
            // Internal: the detached background server process itself.
            serve = true;
            foreground = true;
            continue;
        }
        std::fprintf(stderr, "cp3c docs: unknown option '%s'\n", args[i].c_str());
        std::fputs("usage: cp3 docs [--port <0-65535>] [--foreground] | cp3 docs stop\n", stderr);
        return kExitUsageError;
    }

    if (!foreground) {
        // Default: run in the background and print the URLs straight away.
        DocsServerState existing;
        if (readDocsState(existing) && docsProcessAlive(existing.pid)) {
            printDocsServerLines(existing.port, true);
            return kExitSuccess;
        }
        removeDocsState();
        if (!spawnDocsServerDetached(port)) {
            std::fputs("cp3c docs: could not start the documentation server\n", stderr);
            return kExitCompileError;
        }
        for (int i = 0; i < 60; ++i) {
            DocsServerState started;
            if (readDocsState(started)) {
                printDocsServerLines(started.port, false);
                return kExitSuccess;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        std::fputs("cp3c docs: the documentation server did not start\n", stderr);
        return kExitCompileError;
    }

#if defined(_WIN32)
    WSADATA winsock{};
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) {
        std::fputs("cp3c docs: could not initialize Windows sockets\n", stderr);
        return kExitCompileError;
    }
#endif
    Socket server = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == kInvalidSocket) {
        std::fputs("cp3c docs: could not create a local server socket\n", stderr);
#if defined(_WIN32)
        WSACleanup();
#endif
        return kExitCompileError;
    }
    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR,
#if defined(_WIN32)
               reinterpret_cast<const char*>(&reuse), sizeof(reuse)
#else
               &reuse, sizeof(reuse)
#endif
    );
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    if (::bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
        ::listen(server, 16) != 0) {
        std::fprintf(stderr, "cp3c docs: could not listen on 127.0.0.1:%u\n",
                     static_cast<unsigned>(port));
        closeSocket(server);
#if defined(_WIN32)
        WSACleanup();
#endif
        return kExitCompileError;
    }
    socklen_t addressSize = sizeof(address);
    if (getsockname(server, reinterpret_cast<sockaddr*>(&address), &addressSize) == 0) {
        port = ntohs(address.sin_port);
    }
    writeDocsState(currentPid(), port);
    printDocsServerLines(port, false);
    if (!serve) std::fputs("Press Ctrl+C to stop the local server.\n", stdout);
    for (;;) {
        Socket client = ::accept(server, nullptr, nullptr);
        if (client == kInvalidSocket) continue;
        serveOne(client);
    }
}

}  // namespace cp3::cli
