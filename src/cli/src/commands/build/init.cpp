// Project scaffolding. The lock is durable input, even during a forced re-init.
#include "cp3/meta/version.hpp"
#include "detail/pkg/package_graph.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <cstdio>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#include "detail/core/commands.hpp"
#include "detail/core/util.hpp"
#include "detail/toolchain/toolchain_select.hpp"

namespace cp3::cli {

namespace {

// Windows main() receives paths in the process code page. Keep filesystem
// operations wide and encode the generated JSON and source as UTF-8.
fs::path targetPath(const std::string& arg) {
#ifdef _WIN32
    const int count = MultiByteToWideChar(CP_ACP, 0, arg.data(), static_cast<int>(arg.size()), nullptr, 0);
    std::wstring wide(count, L'\0');
    MultiByteToWideChar(CP_ACP, 0, arg.data(), static_cast<int>(arg.size()), wide.data(), count);
    return fs::path(wide);
#else
    return fs::path(arg);
#endif
}

std::string utf8Path(const fs::path& path) {
    const auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

std::string packageJsonFor(const std::string& name, const std::string& description,
                           const std::string& author, const std::string& type, bool privateProject) {
    JsonValue doc = JsonValue::object();
    doc.set("name", JsonValue::text(name));
    doc.set("version", JsonValue::text("1.0.0"));
    doc.set("description", JsonValue::text(description));
    doc.set("type", JsonValue::text(type));
    doc.set("main", JsonValue::text("src/index.cp3"));
    doc.set("author", JsonValue::text(author));
    doc.set("license", JsonValue::text(""));
    doc.set("private", JsonValue::truth(privateProject));
    JsonValue engines = JsonValue::object();
    std::string version = kVersion;
    if (std::string(kVersionStage).size() && version.find('-') == std::string::npos)
        version += "-" + std::string(kVersionStage);
    engines.set("cp3", JsonValue::text(">=" + version));
    doc.set("engines", std::move(engines));
    return doc.dump();
}

std::string buildJsonFor(const std::string& name) {
    return R"({
  "build": "release",
  "run": "incremental",
  "compiler": {
    "maxMemory": "70%",
    "jobs": "auto"
  },
  "output": {
    "name": )" + jsonQuote(name) + R"(,
    "directory": ".cp3/out",
    "bundleNativeLibraries": true
  },
  "profiles": {
    "incremental": {
      "optimization": 0,
      "cache": true
    },
    "debug": {
      "optimization": 0,
      "debugSymbols": true,
      "cache": true
    },
    "release": {
      "optimization": 3,
      "lto": true,
      "nativeCPU": true,
      "unrollLoops": true,
      "strictFP": false,
      "pgo": "auto",
      "strip": true
    }
  }
}
)";
}

// Hello-world entry for an application.
std::string appEntrySource(const std::string& name) {
    std::string out;
    out += "import console from \"std/console\";\n";
    out += "\n";
    out += "console.log(" + jsonQuote("Hello from " + name + "!") + ");\n";
    return out;
}

// Package entry: a library exports a single default object (CLI-README §5.2),
// and `export default { ... }` is mandatory for `"type": "package"` - so the
// scaffold starts from a valid package entry instead of a runnable program.
std::string packageEntrySource(const std::string& name) {
    std::string out;
    out += "// " + name + " - package entry; every key below is a named export.\n";
    out += "function add(a: i32, b: i32): i32 {\n";
    out += "  return a + b;\n";
    out += "}\n";
    out += "\n";
    out += "export default { add };\n";
    return out;
}

std::string readmeSource(const std::string& name,
                         const std::string& description) {
    std::string out;
    out += "# " + name + "\n";
    out += "\n";
    out += description + "\n";
    out += "\n";
    out += "Built with the C+++ (`cp3`) toolchain. Run `cp3c install` in a\n";
    out += "consuming project to use this package.\n";
    return out;
}

std::string prompt(const std::string& question, const std::string& fallback) {
    std::cout << question;
    if (!fallback.empty()) std::cout << " [" << fallback << "]";
    std::cout << ": " << std::flush;
    std::string answer;
    if (!std::getline(std::cin, answer)) return fallback;
    // trim
    const auto first = answer.find_first_not_of(" \t\r\n");
    const auto last = answer.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) return fallback;
    return answer.substr(first, last - first + 1);
}

// Arrow-key menu on a TTY, numbered fallback on a pipe. Returns the chosen
// row, or -1 when the user cancels with q/Esc.
int askMenu(const std::string& title, const std::vector<std::string>& rows,
            const std::vector<std::string>& keys, int initial,
            bool& cancelled) {
    return runMenu(title, rows, keys, initial, cancelled);
}

// Writes one scaffold file; a pre-existing file is left unchanged (and
// reported) unless `overwrite` is given. Returns false only on a write
// failure.
bool writeScaffold(const fs::path& path, const std::string& content,
                   bool overwrite) {
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (exists && !overwrite) {
        std::fprintf(stderr, "cp3c: %s already exists; leaving it unchanged\n",
                     utf8Path(path).c_str());
        return true;
    }
    if (exists) {
        std::fprintf(stderr, "cp3c: overwriting %s\n", utf8Path(path).c_str());
    }
    if (!writeTextFile(path, content, nullptr)) {
        std::fprintf(stderr, "cp3c: could not write %s\n", utf8Path(path).c_str());
        return false;
    }
    return true;
}

}  // namespace

int cmdInit(const CliOptions& opt) {
    if (opt.positionals.size() > 1) {
        std::fputs("cp3c: usage: cp3c init [dir] [--force|-f] [--yes] "
                   "[--type application|package]\n"
                   "        [--description <text>] [--author <who>]\n",
                   stderr);
        return kExitUsageError;
    }
    std::error_code ec;
    fs::path target = opt.positionals.empty() ? fs::current_path(ec)
                                              : targetPath(opt.positionals[0]);
    if (!target.has_filename() && target != target.root_path()) target = target.parent_path();
    std::string name = utf8Path(target.filename());
    if (name.empty() || name == "." || name == "..") name = "cp3-app";
    std::string description =
        opt.initDescription.empty() ? "a C+++ project" : opt.initDescription;
    std::string author = opt.initAuthor;
    std::string type = opt.initType.empty() ? "application" : opt.initType;
    bool privateProject = type != "package";
    if (!opt.yes && isTty(stdin)) {
        bool cancelled = false;
        const int typeChoice = askMenu(
            "Type (application/package)",
            {"Application - a runnable binary",
             "Package - a library consumed via `cp3c install`"},
            {"application", "package"}, type == "package" ? 1 : 0, cancelled);
        if (cancelled) {
            std::fputs("cp3c: init cancelled; nothing written\n", stderr);
            return kExitUsageError;
        }
        type = typeChoice == 1 ? "package" : "application";

        privateProject = true;
        if (type == "package") {
            privateProject = askMenu("Package visibility", {"Private", "Public"},
                                     {"private", "public"}, 1, cancelled) == 0;
            if (cancelled) return kExitUsageError;
        }
        name = prompt("Project name", name);
        description = prompt("Description", description);
        author = prompt("Author (name <mail@example.com>)", author);
    }
    const bool isPackage = (type == "package");

    if (!fs::create_directories(target / "src", ec) && ec) {
        std::fprintf(stderr, "cp3c: cannot create %s (%s)\n",
                     utf8Path(target / "src").c_str(), ec.message().c_str());
        return kExitCompileError;
    }

    const auto config = target / "config";
    fs::create_directories(config, ec);
    if (ec) {
        std::fprintf(stderr, "cp3c: cannot create config: %s\n", ec.message().c_str());
        return kExitCompileError;
    }
    if (!writeScaffold(config / "package.json",
                       packageJsonFor(name, description, author, type, privateProject),
                       opt.force)) {
        return kExitCompileError;
    }
    if (!writeScaffold(config / "build.json", buildJsonFor(name), opt.force) ||
        !writeScaffold(config / "scripts.json", "{\n  \"scripts\": {},\n  \"hooks\": {}\n}\n", opt.force) ||
        !writeScaffold(config / "lock.json", packageLockJson({}).dump(), false) ||
        !writeScaffold(target / ".gitignore",
            "/.cp3/*\n!/.cp3/packages/\n/.cp3/packages/*\n!/.cp3/packages/embedded/\n"
            "!/.cp3/native/\n/native/*/out/\n.env\n.env.*\n!.env.example\n"
            "*.profraw\n*.profdata\n", false)) return kExitCompileError;
    const fs::path entryFile = target / "src" / "index.cp3";
    const std::string entry =
        isPackage ? packageEntrySource(name) : appEntrySource(name);
    if (!writeScaffold(entryFile, entry, opt.force)) return kExitCompileError;
    if (isPackage &&
        !writeScaffold(target / "README.md", readmeSource(name, description),
                       opt.force)) {
        return kExitCompileError;
    }

    std::fprintf(stderr, "cp3c: initialized cp3 %s '%s' in %s\n",
                 isPackage ? "package" : "project", name.c_str(),
                 utf8Path(target).c_str());
    return kExitSuccess;
}

}  // namespace cp3::cli
