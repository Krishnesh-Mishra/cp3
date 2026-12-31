// =============================================================================
// src/cli/src/commands/build/create.cpp - `cp3c create <example> <name>`.
//
// OWNERSHIP: cli module (src/cli/**). Implements cp3::cli::cmdCreate.
//
// Copies a direct child of an examples directory to `./<name>` as a new
// project and renames the copied package.json "name" to the destination
// basename. `<name>` is required (there is no silent default). Example
// lookup order (first project hit wins):
//   1. $CP3_EXAMPLES_DIR/<example> (explicit override, always first)
//   2. ./examples/<example> (working directory; a project-local examples/
//      tree shadows the shipped one, like the env override)
//   3. <cp3-root>/examples/<example>, where <cp3-root> is repositoryRoot()
//      (findCp3Root in src/cli/src/toolchain/runtime/util.cpp: $CP3_ROOT,
//      else the executable's ancestors owning src/runtime + src/std, else
//      this file's compile-time ancestors). The installed layout ships
//      examples/ at the install root beside bin/. There are deliberately
//      no exe-relative "../examples" guesses: from an installed
//      <root>/bin/cp3c.exe they would point outside the install root.
//
// Only project directories resolve or are listed: a direct child of an
// examples root counts as a project when it contains package.json,
// main.cp3, or src/index.cp3. Category directories (no marker at their
// own root) are neither listed nor copyable.
//
// Artifact directories (and files with those names) are skipped at every
// depth. A destination that already exists and is not empty is refused.
// All status goes to stderr, like `init`; help goes to stdout.
// Exit codes follow the CLI contract: 0 success, 1 failures, 2 usage.
// =============================================================================
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "detail/core/commands.hpp"
#include "detail/core/util.hpp"
#include "detail/pkg/json.hpp"
#include "detail/pkg/package_json.hpp"

namespace cp3::cli {

namespace {

constexpr const char* kCreateUsage = "usage: cp3c create <example> <name>\n";

// Directory/file names never copied out of an example: build outputs and
// machine-local state a fresh project must not inherit.
bool isSkippedEntryName(std::string_view name) {
    static constexpr const char* kSkipped[] = {
        ".cp3", "node_modules", "build", "dist", "out", "target",
        "bin",  "obj",          "__pycache__", ".git",
    };
    for (const char* skipped : kSkipped) {
        if (name == skipped) return true;
    }
    return false;
}

void printCreateHelp() {
    std::fputs(
        "Usage: cp3c create <example> <name>\n"
        "\n"
        "Copy an example project to ./<name> as a new project. <name> is\n"
        "required: it is both the new project directory and the copied\n"
        "package.json \"name\" (when the example has a package.json).\n"
        "The destination must be a relative path inside the current\n"
        "directory (no '..' escape) and must not already exist as a\n"
        "non-empty directory (an existing empty directory is allowed).\n"
        "\n"
        "Examples are project directories - direct children of an\n"
        "examples directory containing package.json, main.cp3, or\n"
        "src/index.cp3 - resolved in order from $CP3_EXAMPLES_DIR,\n"
        "./examples in the current directory, and <cp3-root>/examples,\n"
        "where <cp3-root> is $CP3_ROOT or the directory owning this\n"
        "compiler's shipped trees (its install root or checkout).\n"
        "Artifact directories (.cp3, node_modules, build, ...) are skipped.\n",
        stdout);
}

int usageError(const std::string& message) {
    std::fprintf(stderr, "cp3c: %s\n", message.c_str());
    std::fputs(kCreateUsage, stderr);
    return kExitUsageError;
}

bool hasDrivePrefix(const std::string& text) {
    return text.size() >= 2 &&
           ((text[0] >= 'A' && text[0] <= 'Z') ||
            (text[0] >= 'a' && text[0] <= 'z')) &&
           text[1] == ':';
}

// Weakly canonical absolute spelling of `path` (resolves `.`/`..` segments
// and symlinks in the existing prefix). Falls back to `path` unchanged.
fs::path absoluteWeak(const fs::path& path) {
    std::error_code ec;
    const fs::path absolute = fs::absolute(path, ec);
    if (ec) return path;
    const fs::path weak = fs::weakly_canonical(absolute, ec);
    return ec ? absolute : weak;
}

// True when `parent` is `child` itself or one of its ancestors.
bool pathContains(const fs::path& parent, const fs::path& child) {
    auto parentIt = parent.begin();
    auto childIt = child.begin();
    for (; parentIt != parent.end(); ++parentIt, ++childIt) {
        if (childIt == child.end() || *parentIt != *childIt) return false;
    }
    return true;
}

// A direct child of an examples root is a copyable project only when it
// carries a project marker at its own root: package.json (project-shaped
// examples), main.cp3 (single-file examples), or src/index.cp3. Category
// directories contain projects one level down but have no marker here,
// so they are neither listed nor resolved.
bool isProjectDir(const fs::path& dir) {
    std::error_code ec;
    return fs::is_regular_file(dir / "config/package.json", ec) ||
           fs::is_regular_file(dir / "main.cp3", ec) ||
           fs::is_regular_file(dir / "src" / "index.cp3", ec);
}

// The entry file to suggest in the next-step hint, derived from the files
// actually present in the copied project: the manifest's "main" when it
// exists on disk, else the conventional entry locations. (A single-file
// main.cp3 example has no package.json and no scripts, but still gets a
// correct `cp3c run <dest>/main.cp3` hint - never a fabricated default.)
std::string deriveEntryFile(const fs::path& root,
                            const std::string& packageEntry) {
    const auto regular = [&root](const fs::path& rel) {
        std::error_code ec;
        return fs::is_regular_file(root / rel, ec);
    };
    if (!packageEntry.empty() && regular(fs::path(packageEntry))) {
        return packageEntry;
    }
    for (const char* candidate :
         {"src/index.cp3", "main.cp3", "src/main.cp3", "index.cp3"}) {
        if (regular(fs::path(candidate))) return candidate;
    }
    return {};
}

// Project directory names across every existing examples root, sorted.
std::vector<std::string> availableExamples(const std::vector<fs::path>& roots) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const fs::path& root : roots) {
        if (!fs::is_directory(root, ec)) { ec.clear(); continue; }
        for (fs::directory_iterator it(root, ec), end; it != end;
             it.increment(ec)) {
            if (ec) { ec.clear(); break; }
            if (it->is_directory(ec) && isProjectDir(it->path())) {
                names.push_back(it->path().filename().string());
            }
            ec.clear();
        }
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

// Recursively copies `from` to `to`, pruning skipped entry names.
bool copyExampleTree(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::create_directories(to, ec);
    if (ec) {
        err = "cannot create " + to.string() + " (" + ec.message() + ")";
        return false;
    }
    for (fs::recursive_directory_iterator it(from, ec), end; it != end;
         it.increment(ec)) {
        if (ec) {
            err = "cannot scan " + from.string() + " (" + ec.message() + ")";
            return false;
        }
        if (isSkippedEntryName(it->path().filename().string())) {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            ec.clear();
            continue;
        }
        const fs::path rel = fs::relative(it->path(), from, ec);
        if (ec || rel.empty()) {
            err = "cannot copy " + it->path().string() + " (" +
                  ec.message() + ")";
            return false;
        }
        const fs::path dest = to / rel;
        ec.clear();
        if (it->is_directory(ec)) {
            fs::create_directories(dest, ec);
        } else if (it->is_regular_file(ec)) {
            fs::create_directories(dest.parent_path(), ec);
            if (!ec) {
                fs::copy_file(it->path(), dest,
                              fs::copy_options::overwrite_existing, ec);
            }
        }
        if (ec) {
            err = "cannot copy " + it->path().string() + " (" +
                  ec.message() + ")";
            return false;
        }
    }
    return true;
}

void skipJsonWs(std::string_view text, std::size_t& i) {
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t' ||
                               text[i] == '\r' || text[i] == '\n')) {
        ++i;
    }
}

// Parses the JSON string at `i` (opening quote), storing the decoded value
// and advancing past the closing quote. Only plain keys such as "name"
// need an exact decode; other escapes decode best-effort.
bool parseJsonStringToken(std::string_view text, std::size_t& i,
                          std::string& decoded) {
    if (i >= text.size() || text[i] != '"') return false;
    ++i;
    decoded.clear();
    while (i < text.size()) {
        const char c = text[i++];
        if (c == '"') return true;
        if (c != '\\') {
            decoded.push_back(c);
            continue;
        }
        if (i >= text.size()) return false;
        const char esc = text[i++];
        switch (esc) {
            case '"': decoded.push_back('"'); break;
            case '\\': decoded.push_back('\\'); break;
            case '/': decoded.push_back('/'); break;
            case 'b': decoded.push_back('\b'); break;
            case 'f': decoded.push_back('\f'); break;
            case 'n': decoded.push_back('\n'); break;
            case 'r': decoded.push_back('\r'); break;
            case 't': decoded.push_back('\t'); break;
            case 'u': {
                if (i + 4 > text.size()) return false;
                unsigned cp = 0;
                for (int k = 0; k < 4; ++k) {
                    const char h = text[i++];
                    cp <<= 4;
                    if (h >= '0' && h <= '9') cp += static_cast<unsigned>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp += static_cast<unsigned>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp += static_cast<unsigned>(h - 'A' + 10);
                    else return false;
                }
                decoded.push_back(cp < 0x80 ? static_cast<char>(cp) : '?');
                break;
            }
            default: return false;
        }
    }
    return false;
}

// Advances `i` past the JSON value starting at `i`.
bool skipJsonValue(std::string_view text, std::size_t& i) {
    skipJsonWs(text, i);
    if (i >= text.size()) return false;
    if (text[i] == '"') {
        std::string ignored;
        return parseJsonStringToken(text, i, ignored);
    }
    if (text[i] == '{' || text[i] == '[') {
        int depth = 0;
        while (i < text.size()) {
            const char c = text[i];
            if (c == '"') {
                std::string ignored;
                if (!parseJsonStringToken(text, i, ignored)) return false;
                continue;
            }
            ++i;
            if (c == '{' || c == '[') {
                ++depth;
            } else if (c == '}' || c == ']') {
                if (--depth == 0) return true;
            }
        }
        return false;
    }
    while (i < text.size() && text[i] != ',' && text[i] != '}' &&
           text[i] != ']' && text[i] != ' ' && text[i] != '\t' &&
           text[i] != '\r' && text[i] != '\n') {
        ++i;
    }
    return true;
}

// Rewrites the top-level "name" value in `text` to `newName`, preserving
// every other byte (formatting, field order, number spellings). Inserts a
// "name" field after the opening brace when the object has none. Returns
// false when the text cannot be scanned (the caller then warns and leaves
// the file unchanged).
bool rewritePackageName(std::string_view text, const std::string& newName,
                        std::string& out) {
    const std::size_t open = text.find('{');
    if (open == std::string_view::npos) return false;
    const std::string quoted = jsonQuote(newName);
    std::size_t i = open + 1;
    skipJsonWs(text, i);
    if (i < text.size() && text[i] == '}') {
        out = text.substr(0, open + 1);
        out += "\n  \"name\": " + quoted + "\n";
        out += text.substr(open + 1);
        return true;
    }
    for (;;) {
        skipJsonWs(text, i);
        if (i >= text.size() || text[i] != '"') return false;
        std::string key;
        if (!parseJsonStringToken(text, i, key)) return false;
        skipJsonWs(text, i);
        if (i >= text.size() || text[i] != ':') return false;
        ++i;
        skipJsonWs(text, i);
        const std::size_t valueStart = i;
        if (!skipJsonValue(text, i)) return false;
        if (key == "name") {
            out = text.substr(0, valueStart);
            out += quoted;
            out += text.substr(i);
            return true;
        }
        skipJsonWs(text, i);
        if (i < text.size() && text[i] == ',') {
            ++i;
            continue;
        }
        if (i < text.size() && text[i] == '}') break;
        return false;
    }
    // No "name" field: insert one as the first member.
    out = text.substr(0, open + 1);
    out += "\n  \"name\": " + quoted + ",";
    out += text.substr(open + 1);
    return true;
}

}  // namespace

int cmdCreate(const std::vector<std::string>& args) {
    // `args` includes the command word, like cmdDocs/cmdNativeInstall.
    std::vector<std::string> positionals;
    bool afterSeparator = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& token = args[i];
        if (!afterSeparator && token == "--") {
            afterSeparator = true;
            continue;
        }
        if (!afterSeparator &&
            (token == "--help" || token == "-h" ||
             (token == "help" && positionals.empty()))) {
            printCreateHelp();
            return kExitSuccess;
        }
        if (!afterSeparator && token.size() > 1 && token[0] == '-') {
            return usageError("unknown option '" + token + "'");
        }
        positionals.push_back(token);
    }
    if (positionals.size() < 2) {
        return usageError(
            "'create' requires an example and a project name (the name is "
            "required; it is not defaulted)");
    }
    if (positionals.size() > 2) {
        return usageError("'create' takes exactly an example and a project "
                          "name");
    }
    const std::string& example = positionals[0];
    const std::string& destArg = positionals[1];

    // The example must be a single directory name: no separators, drive
    // prefixes, or dot segments (nested paths are not examples here).
    const fs::path examplePath(example);
    if (example.empty() || example == "." || example == ".." ||
        example.find('/') != std::string::npos ||
        example.find('\\') != std::string::npos ||
        example.find(':') != std::string::npos ||
        examplePath.is_absolute() || examplePath.has_root_path()) {
        return usageError("invalid example '" + example +
                          "': expected a single example name under "
                          "examples/ (no path separators, '.' or '..')");
    }

    // The destination may be a nested relative path, but must stay inside
    // the current directory and name a new directory.
    if (!destArg.empty() && destArg[0] == '-') {
        return usageError("invalid destination '" + destArg +
                          "': destination must be a relative path inside "
                          "the current directory");
    }
    const fs::path destPath(destArg);
    if (destArg.empty() || hasDrivePrefix(destArg) ||
        destPath.is_absolute() || destPath.has_root_path()) {
        return usageError("invalid destination '" + destArg +
                          "': destination must be a relative path inside "
                          "the current directory");
    }
    std::string destNormal = destPath.lexically_normal().generic_string();
    while (destNormal.size() > 1 &&
           (destNormal.back() == '/' || destNormal.back() == '\\')) {
        destNormal.pop_back();
    }
    const fs::path destRel(destNormal);
    const std::string destBase = destRel.filename().string();
    if (destNormal.empty() || destNormal == "." || destBase.empty() ||
        destBase == "." || destBase == ".." ||
        *destRel.begin() == fs::path("..")) {
        return usageError("invalid destination '" + destArg +
                          "': destination must be a relative path inside "
                          "the current directory and must not escape it");
    }

    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    if (ec) {
        std::fprintf(stderr, "cp3c: cannot determine the current "
                             "directory (%s)\n", ec.message().c_str());
        return kExitCompileError;
    }

    // Examples roots in resolution order (see the file header).
    std::vector<fs::path> roots;
    const auto addRoot = [&roots](const fs::path& root) {
        const fs::path normalized = absoluteWeak(root);
        for (const fs::path& existing : roots) {
            if (existing == normalized) return;
        }
        roots.push_back(normalized);
    };
    if (const char* envDir = std::getenv("CP3_EXAMPLES_DIR")) {
        if (*envDir != '\0') {
            fs::path envPath(envDir);
            if (!envPath.is_absolute()) envPath = cwd / envPath;
            addRoot(envPath);
        }
    }
    addRoot(cwd / "examples");
    // Shipped examples at the cp3 root (install root or checkout), found
    // with the same repositoryRoot() semantics every other shipped tree
    // uses: $CP3_ROOT, else the executable's ancestors owning the trees,
    // else the compile-time path. Empty when unrecognised; the installed
    // layout stages examples/ at the root beside bin/.
    if (const fs::path repoRoot = repositoryRoot(); !repoRoot.empty()) {
        addRoot(repoRoot / "examples");
    }
    fs::path source;
    for (const fs::path& root : roots) {
        const fs::path candidate = root / example;
        ec.clear();
        if (fs::is_directory(candidate, ec) && isProjectDir(candidate)) {
            const fs::path canonical = fs::canonical(candidate, ec);
            source = ec ? absoluteWeak(candidate) : canonical;
            break;
        }
    }
    if (source.empty()) {
        std::fprintf(stderr, "cp3c: unknown example '%s'\n", example.c_str());
        const std::vector<std::string> available = availableExamples(roots);
        if (available.empty()) {
            std::fputs("cp3c: available examples: (none)\n", stderr);
        } else {
            std::string joined = available.front();
            for (std::size_t i = 1; i < available.size(); ++i) {
                joined += ", ";
                joined += available[i];
            }
            std::fprintf(stderr, "cp3c: available examples: %s\n",
                         joined.c_str());
        }
        return kExitCompileError;
    }

    const fs::path destAbs = absoluteWeak(cwd / destRel);
    if (pathContains(source, destAbs) || pathContains(destAbs, source)) {
        std::fprintf(stderr,
                     "cp3c: destination '%s' must not overlap the example "
                     "source '%s'\n",
                     destAbs.string().c_str(), source.string().c_str());
        return kExitCompileError;
    }

    ec.clear();
    const bool destExists = fs::exists(destAbs, ec);
    if (destExists && !fs::is_directory(destAbs, ec)) {
        std::fprintf(stderr,
                     "cp3c: destination '%s' already exists and is not a "
                     "directory; choose a new directory name\n",
                     destNormal.c_str());
        return kExitCompileError;
    }
    if (destExists) {
        bool anyEntry = false;
        for (fs::directory_iterator it(destAbs, ec), end; it != end;
             it.increment(ec)) {
            anyEntry = true;
            break;
        }
        if (!ec && anyEntry) {
            std::fprintf(stderr,
                         "cp3c: destination '%s' already exists and is not "
                         "empty; choose a new directory name or remove it "
                         "first\n",
                         destNormal.c_str());
            return kExitCompileError;
        }
        if (ec) {
            std::fprintf(stderr, "cp3c: cannot inspect destination '%s' "
                                 "(%s)\n", destAbs.string().c_str(),
                         ec.message().c_str());
            return kExitCompileError;
        }
    }

    std::string err;
    if (!copyExampleTree(source, destAbs, err)) {
        std::fprintf(stderr, "cp3c: %s\n", err.c_str());
        if (!destExists) removeTree(destAbs);
        return kExitCompileError;
    }

    // Rename the copied package (when it has a parseable manifest) to the
    // destination basename; every other field is left byte-for-byte.
    bool hasScripts = false;
    std::string mainEntry;  // manifest "main" only; see deriveEntryFile
    const fs::path packageJson = destAbs / "config/package.json";
    ec.clear();
    const bool hasPackageJson = fs::is_regular_file(packageJson, ec);
    if (hasPackageJson) {
        std::string text;
        JsonValue manifest;
        std::string parseErr;
        if (!readTextFile(packageJson, text) ||
            !JsonValue::parse(text, manifest, parseErr) ||
            !manifest.isObject()) {
            std::fprintf(stderr,
                         "cp3c: warning: '%s' is not valid JSON; leaving "
                         "its name unchanged\n",
                         packageJson.string().c_str());
        } else {
            mainEntry = packageMain(manifest);
            JsonValue commands;
            std::string commandsText, commandsError;
            if (readTextFile(destAbs / "config/scripts.json", commandsText))
                JsonValue::parse(commandsText, commands, commandsError);
            const JsonValue* scripts = commands.find("scripts");
            hasScripts = scripts != nullptr && scripts->isObject() &&
                         !scripts->keys.empty();
            const fs::path buildPath = destAbs / "config/build.json";
            JsonValue build;
            std::string buildText, buildError;
            if (readTextFile(buildPath, buildText) && JsonValue::parse(buildText, build, buildError)) {
                auto* output = build.find("output");
                auto* name = output ? output->stringField("name") : nullptr;
                if (name && *name == packageName(manifest, destAbs)) {
                    output->set("name", JsonValue::text(destBase));
                    if (!writeTextFile(buildPath, build.dump(), nullptr)) {
                        std::fprintf(stderr, "cp3c: could not update %s\n", buildPath.string().c_str());
                        return kExitCompileError;
                    }
                }
            }
            std::string rewritten;
            if (rewritePackageName(text, destBase, rewritten)) {
                if (!writeTextFile(packageJson, rewritten, nullptr)) {
                    std::fprintf(stderr, "cp3c: could not write %s\n",
                                 packageJson.string().c_str());
                    return kExitCompileError;
                }
            } else {
                std::fprintf(stderr,
                             "cp3c: warning: could not rewrite the name in "
                             "'%s'; leaving it unchanged\n",
                             packageJson.string().c_str());
            }
        }
    }

    std::fprintf(stderr, "cp3c: created '%s' from example '%s'\n",
                 destNormal.c_str(), example.c_str());
    // Next-step hint: for a package.json project only when it declares
    // scripts, naming the entry file actually copied (the manifest "main"
    // when present on disk, else the conventional entry locations). A
    // bare single-file example (no package.json) always hints its entry,
    // e.g. `cp3c run main.cp3` - never a fabricated src/index.cp3 default.
    std::string hintEntry;
    if (hasScripts) {
        hintEntry = deriveEntryFile(destAbs, mainEntry);
        if (hintEntry.empty()) hintEntry = mainEntry;
    } else if (!hasPackageJson) {
        hintEntry = deriveEntryFile(destAbs, mainEntry);
    }
    if (!hintEntry.empty()) {
        std::fprintf(stderr, "cp3c: next: cd %s && cp3c run %s\n",
                     destNormal.c_str(), hintEntry.c_str());
    }
    return kExitSuccess;
}

}  // namespace cp3::cli
