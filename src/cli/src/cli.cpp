// =============================================================================
// src/cli/src/cli.cpp - the `cp3c` command surface: entry, dispatch, top-level usage.
//
// OWNERSHIP: cli module (src/cli/**). Implements cp3::runCli (cp3/cli.hpp).
//
// Responsibilities: argument parsing, the global commands, and dispatch to the
// per-concern command implementations (src/commands/*.cpp). The frontend stages
// are wired in through the frozen boundaries; rendering is owned by the CLI
// (DECISIONS D2).
//
// Exit codes (also relied on by tests/runner/run_tests.py):
//   0 success | 1 compile error | 2 usage error
// `run` additionally propagates the built program's own exit code.
// =============================================================================
#include "detail/pkg/project_config.hpp"
#include "cp3/cli.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "cp3/meta/version.hpp"

#include "detail/core/arguments.hpp"
#include "detail/core/commands.hpp"
#include "detail/editor/editor_plugin.hpp"
#include "detail/archive/scripts.hpp"
#include "detail/pkg/update_banner.hpp"
#include "detail/pkg/scoped_install.hpp"
#include "detail/native/native_project.hpp"
#include "detail/core/util.hpp"

namespace fs = std::filesystem;

namespace cp3 {
namespace {

void printUsage(std::FILE* out) {
    std::fputs(
        "cp3c - the C+++ (.cp3) reference compiler\n"
        "\n"
        "Usage:\n"
        "  cp3c <command> [options] [--] [args]\n"
        "  cp3c <file.cp3> [--] [args]  Build and run a source file\n"
        "  cp3c <script>          Run a config/scripts.json command\n"
        "\n"
        "Commands:\n"
        "  run [file.cp3]     Build then execute a program\n"
        "  build [file.cp3]   Transpile + link, or pack (\"type\": \"package\")\n"
        "  config [show|check]  Inspect or validate project configuration\n"
        "  script [name]      List scripts and hooks or run a named script\n"
        "  warm [file.cp3]    Cache an incremental build without running it\n"
        "  check [file.cp3]   Frontend only: parse + type-check (no C++ generation)\n"
        "  dev [file.cp3]     Watch, build and restart on save (--once for one run)\n"
        "  test [file.cp3...] Discover and run test files (packages included)\n"
        "  fmt <file.cp3>     Zero-config formatter\n"
        "  clean              Remove .cp3/build, .cp3/cache and .cp3/out; keeps .cp3/native\n"
        "                     (--all clears references in locked projects, all packages and SDKs otherwise)\n"
        "  init [dir]         Scaffold a new project (config/ + src/index.cp3)\n"
        "  create <example> <name>  Copy examples/<example> to ./<name> as a new project\n"
        "  install [src]      Restore or add a directory, .cp3pak or GitHub release\n"
        "  update [name]      Refresh locked dependencies within their requirements\n"
        "  remove <name>      Remove a direct dependency\n"
        "  tree [--json]      Show the resolved dependency graph\n"
        "  upgrade             Upgrade cp3 itself from the latest GitHub release\n"
        "  publish [dir]      Build a package and report/copy the .cp3pak (no registry)\n"
        "  link <path>        Link a local package directory or .cp3pak\n"
        "  unlink <name>      Remove a link and its link cache\n"
        "  editor-plugin      Editor extension wizard/actions (alias editor-plugins)\n"
        "  exec <tool> [args] Run a command declared in a package bin mapping\n"
        "  lsp [--stdio]      Language server on stdio (for editor integrations)\n"
        "  dap [--stdio]      Debug adapter on stdio (for editor debugging)\n"
        "  docs [--port n]    Serve bundled docs in the background on localhost\n"
        "                     (humans: /, agents: /llms.txt; stop: docs stop)\n"
        "  native-install <sdk> [options]  Bind a native SDK (see native-install --help)\n"
        "  init-native [options]           Scaffold a native C/C++ binding project\n"
        "  version            Print the compiler version\n"
        "  help               Print this help\n"
        "\n"
        "Options:\n"
        "  -h, --help            Print this help\n"
        "  -v, --version         Print the compiler version\n"
        "      --profile <name>  Select a built-in or custom build profile\n"
        "      --ignore-version  Warn instead of stopping for engines.cp3\n"
        "      --no-hooks        Skip project lifecycle hooks\n"
        "      --frozen          Restore without changing config/lock.json\n"
        "      --dev             (install) add a development dependency\n"
        "      --release         (build/run) optimized whole-program build\n"
        "                        (default for build: -O3, LTO, native ISA,\n"
        "                        loop unrolling, PGO when a profile exists)\n"
        "      --incremental     (build/run) fast cached build, no LTO/PGO\n"
        "      --debug           (build/run) -O0 plus debug info\n"
        "      --no-lto          (release) disable link-time optimization\n"
        "      --no-native       (release) disable -march=native\n"
        "      --no-unroll       (release) disable -funroll-loops\n"
        "      --strict-fp       (release) keep math errno behavior\n"
        "      --opt-level <n>   override the -O level (0-3, s or z)\n"
        "      --pgo <file>      use a merged PGO profile (.profdata)\n"
        "      --pgo-generate[=<dir>]  build with PGO instrumentation\n"
        "      --no-pgo          disable automatic .cp3/pgo profile use\n"
        "      --verbose         Show native build commands and pipeline steps\n"
        "      --show-runtime    (build/run) copy the runtime headers/TUs used by\n"
        "                        the program into .cp3/build/_runtime/ (show-only;\n"
        "                        created once; edits there change nothing)\n"
        "      --show            Alias for --show-runtime\n"
        "      --report          (check) print cycle decisions (automatic\n"
        "                        cycle handling) with reasons and manual-weak share,\n"
        "                        plus a per-function optimization report\n"
        "      --max-memory <MB|N%>  Cap codegen-phase memory (default: 70% of system RAM)\n"
        "      --all             (clean) also clear dependencies as described above\n"
        "      --yes, -y         (init) accept defaults, (upgrade) approve installation\n"
        "      --type <t>        (init) pre-select project type (application|package)\n"
        "      --author <a>      (init) record the package author (prompts otherwise)\n"
        "      --description <d> (init) record a one-line description\n"
        "      --auto            (install) auto-pick a GitHub release asset\n"
        "      --version <range> (install) version requirement\n"
        "      --name <alias>    (install) import alias\n"
        "      --embed/--reference (install) dependency distribution mode\n"
        "      --force           (init/publish/link/install/editor-plugin)\n"
        "                        overwrite existing output or link\n"
        "      --dry-run         (publish/install/update/upgrade) preview changes\n"
        "      --json            (publish/link/unlink/install/update/tree/upgrade) machine-readable output\n"
        "      --list            (link) list linked packages\n"
        "      --out <dir|file>  (publish) copy the .cp3pak to this directory/file\n"
        "      --name <name>     (link) record the link under a different name\n"
        "      --once            (dev) build/run once, then exit\n"
        "      --json, --interactive, --dry-run, --force  (editor-plugin) output/prompts\n"
        "      --editor <id|path>, --vsix <path>  (editor-plugin) target and package\n"
        "      --extensions-dir <dir>, --out <path>  (editor-plugin) overrides\n"
        "\n"
        "Exit codes:\n"
        "  0 success   1 compile error   2 usage error\n",
        out);
}

// The no-entry hint shared by run/build/check/dev/warm when no file is given
// and no default can be found (no src/index.cp3 and no package.json main).
void missingEntryHint(const char* command) {
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    std::fprintf(stderr,
                 "cp3c: no package.json found in '%s'; either give a file "
                 "path for '%s', or run 'cp3 init' to initialise the project\n",
                 cwd.string().c_str(), command);
}

bool startsWithDash(std::string_view s) { return !s.empty() && s[0] == '-'; }

bool isBuiltinCommand(const std::string& command) {
    return command == "run" || command == "build" || command == "check" ||
           command == "dev" || command == "test" || command == "fmt" ||
           command == "clean" || command == "init" || command == "create" ||
           command == "exec" ||
           command == "warm" ||
           command == "install" || command == "publish" ||
           command == "link" || command == "unlink" ||
           command == "editor-plugin" ||
           command == "editor-plugins" || command == "lsp" || command == "dap" ||
           command == "native-install" || command == "init-native" ||
           command == "docs" || command == "update" || command == "upgrade" ||
           command == "remove" || command == "tree" || command == "config" || command == "script";
}

bool isReservedCommandWord(const std::string& command) {
    return isBuiltinCommand(command) ||
           command == "help" || command == "version";
}

std::vector<std::string> collectArgs(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(argc > 0 ? static_cast<std::size_t>(argc) : 0);
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i] == nullptr ? "" : argv[i]);
    }
    return args;
}

// Recognizes `first` as a command word (or a bare `.cp3` path meaning `run`).
bool resolveCommand(const std::string& first, std::string& command,
                    bool& filePreseeded) {
    if (!startsWithDash(first) && cp3::cli::endsWith(first, ".cp3")) {
        command = "run";
        filePreseeded = true;
        return true;
    }
    if (isBuiltinCommand(first)) {
        command = first;
        return true;
    }
    return false;
}

// Maps positionals to file / program args. Returns an empty string on success
// or a usage-error message (without the "cp3c: " prefix).
std::string resolveFile(const std::string& command, bool filePreseeded,
                        const std::string& first, cp3::cli::CliOptions& opt) {
    const bool takesFile = (command == "run" || command == "build" ||
                            command == "check" || command == "dev" ||
                            command == "fmt" || command == "warm");
    if (filePreseeded) {
        opt.file = first;
        // Bare `cp3c foo.cp3 a b` passes the extras to the program.
        for (const std::string& extra : opt.positionals) {
            opt.programArgs.push_back(extra);
        }
        opt.positionals.clear();
    } else if (takesFile) {
        if (!opt.positionals.empty()) {
            opt.file = opt.positionals.front();
            opt.positionals.erase(opt.positionals.begin());
            if (command == "run") {
                for (const std::string& extra : opt.positionals) {
                    opt.programArgs.push_back(extra);
                }
                opt.positionals.clear();
            } else if (!opt.positionals.empty()) {
                return "unexpected extra argument '" + opt.positionals.front() +
                       "'";
            }
        }
    } else if (command == "clean" && !opt.positionals.empty()) {
        return "'clean' takes no file argument";
    } else if (command == "install" && opt.positionals.size() > 1) {
        return "'install' takes at most one path or URL";
    } else if (command == "publish" && opt.positionals.size() > 1) {
        return "'publish' takes at most one directory";
    } else if (command == "link" && opt.positionals.size() > 1) {
        return "'link' takes at most one path";
    } else if (command == "unlink" && opt.positionals.size() > 1) {
        return "'unlink' takes exactly one package name";
    } else if (command == "update" && opt.positionals.size() > 1) {
        return "'update' takes at most one import name";
    } else if (command == "tree" && !opt.positionals.empty()) {
        return "'tree' takes no arguments";
    } else if (command == "remove" && opt.positionals.size() != 1) {
        return "'remove' takes exactly one import name";
    }
    return {};
}

// `lsp` owns a tiny argument surface (PKG-CONTRACTS sec.2): `--stdio` is the
// only accepted token (the transport is stdio with or without it) and anything
// else is a usage error. It bypasses the package.json hooks on purpose: an
// editor-spawned server must never run project scripts.
int runLsp(const std::vector<std::string>& args) {
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--stdio") continue;
        std::fprintf(stderr, "cp3c: unknown option '%s'\n", args[i].c_str());
        std::fputs("usage: cp3c lsp [--stdio]\n", stderr);
        return kExitUsageError;
    }
    cp3::cli::CliOptions opt;
    return cp3::cli::cmdLsp(opt);
}

// `dap` owns the same tiny argument surface for the same reason: an
// editor-spawned debug adapter must never run project scripts or parse
// build options - the launch request carries everything it needs.
int runDap(const std::vector<std::string>& args) {
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--stdio") continue;
        std::fprintf(stderr, "cp3c: unknown option '%s'\n", args[i].c_str());
        std::fputs("usage: cp3c dap [--stdio]\n", stderr);
        return kExitUsageError;
    }
    cp3::cli::CliOptions opt;
    return cp3::cli::cmdDap(opt);
}

int dispatchBuiltin(const std::string& command, cp3::cli::CliOptions& opt);

int reportHookFailure(const std::string& name, int rc) {
    if (rc == -2) {
        std::fprintf(stderr, "cp3c: could not start a shell for script '%s'\n",
                     name.c_str());
        return cp3::kExitCompileError;
    }
    std::fprintf(stderr, "cp3c: script '%s' failed (exit %d)\n", name.c_str(),
                 rc);
    return rc;
}

// Runs the package.json lifecycle hooks around the built-in command
// (CLI-README §3). A failing `pre` hook aborts the command; `post` runs only
// after a successful command, so a failed build never triggers a follow-up.
int dispatchCommand(const std::string& command, cp3::cli::CliOptions& opt) {
    const bool hooks =
        !opt.noHooks && cp3::cli::hookableCommand(command) && !cp3::cli::hooksSuppressed();
    if (hooks) {
        const int rc = cp3::cli::runScriptHook("pre" + command);
        if (rc == -2 || rc > 0) return reportHookFailure("pre" + command, rc);
    }
    const int result = dispatchBuiltin(command, opt);
    if (hooks && result == cp3::kExitSuccess) {
        const int rc = cp3::cli::runScriptHook("post" + command);
        if (rc == -2 || rc > 0) return reportHookFailure("post" + command, rc);
    }
    return result;
}

int dispatchBuiltin(const std::string& command, cp3::cli::CliOptions& opt) {
    if (command == "config") return kExitSuccess;
    if (command == "script") {
        if (opt.positionals.empty()) return kExitSuccess;
        auto script = cli::findPackageScript(opt.positionals.front());
        if (!script.found || isReservedCommandWord(script.name)) {
            std::fprintf(stderr,"cp3c: unknown or reserved script '%s'\n",script.name.c_str());
            return kExitUsageError;
        }
        for (size_t i = 1; i < opt.positionals.size(); ++i) {
            const auto& arg = opt.positionals[i];
#ifdef _WIN32
            if (arg.find_first_of("\"%!\r\n") != std::string::npos) {
                std::fputs("cp3c: unsupported shell metacharacter in script argument\n", stderr);
                return kExitUsageError;
            }
            script.command += " \"" + arg + "\"";
#else
            script.command += " '";
            for (char c : arg) script.command += c == '\'' ? "'\\''" : std::string(1,c);
            script.command += "'";
#endif
        }
        int rc = cli::runPackageScript(script);
        return rc == -2 || rc > 0 ? reportHookFailure(script.name, rc) : rc;
    }
    if (command == "check") {
        if (opt.file.empty()) {
            opt.file = cp3::cli::defaultEntryFile();
            if (opt.file.empty()) {
                missingEntryHint("check");
                return cp3::kExitUsageError;
            }
        }
        return cp3::cli::cmdCheck(opt);
    }

    if (command == "run" || command == "build" || command == "warm") {
        if (opt.file.empty()) {
            opt.file = cp3::cli::defaultEntryFile();
            if (opt.file.empty()) {
                missingEntryHint(command.c_str());
                return cp3::kExitUsageError;
            }
        }
        if (command == "warm") {
            opt.compile.profile = cp3::BuildProfile::Incremental;
        }
        const int rc = cp3::cli::cmdBuildOrRun(opt, command == "run");
        if (command == "warm" && rc == cp3::kExitSuccess) {
            std::fprintf(stderr,
                         "cp3c: warm: artifacts built and cached under "
                         ".cp3/; the program was not run\n");
        }
        return rc;
    }

    if (command == "dev") {
        if (opt.file.empty()) {
            opt.file = cp3::cli::defaultEntryFile();
            if (opt.file.empty()) {
                missingEntryHint("dev");
                return cp3::kExitUsageError;
            }
        }
        return cp3::cli::cmdDev(opt);
    }
    if (command == "test") {
        opt.testMode = true;
        return cp3::cli::cmdTest(opt);
    }
    if (command == "fmt") {
        return cp3::cli::cmdFmt(opt);
    }
    if (command == "clean") {
        return cp3::cli::cmdClean(opt);
    }
    if (command == "init") {
        return cp3::cli::cmdInit(opt);
    }
    if (command == "install") {
        return cp3::cli::cmdScopedInstall(opt);
    }
    if (command == "update") {
        return cp3::cli::cmdScopedUpdate(opt);
    }
    if (command == "remove") return cp3::cli::cmdPackageRemove(opt);
    if (command == "tree") return cp3::cli::cmdPackageTree(opt);
    if (command == "upgrade") {
        return cp3::cli::cmdUpgrade(opt);
    }
    if (command == "publish") {
        return cp3::cli::cmdPublish(opt);
    }
    if (command == "link") {
        return cp3::cli::cmdLink(opt);
    }
    if (command == "unlink") {
        return cp3::cli::cmdUnlink(opt);
    }
    if (command == "editor-plugin" || command == "editor-plugins") {
        return cp3::cli::cmdEditorPlugin(opt);
    }
    if (command == "exec") {
        return cp3::cli::cmdExec(opt);
    }

    // Unreachable: the command word was validated above.
    printUsage(stderr);
    return cp3::kExitUsageError;
}

// Commands that own their whole argument list: they parse repeatable options
// themselves and never run package.json lifecycle hooks. Returns -1 when the
// command is not one of them.
int runSelfOwnedCommand(const std::string& command,
                         const std::vector<std::string>& args) {
    if (command == "lsp") {
        return runLsp(args);
    }
    if (command == "dap") {
        return runDap(args);
    }
    if (command == "native-install") {
        return cp3::cli::cmdNativeInstall(args);
    }
    if (command == "init-native") return cp3::cli::cmdInitNative(args);
    if (command == "docs") {
        return cp3::cli::cmdDocs(args);
    }
    if (command == "create") {
        return cp3::cli::cmdCreate(args);
    }
    return -1;
}

}  // namespace

int runCli(int argc, char** argv) {
    const std::vector<std::string> args = collectArgs(argc, argv);

    // No arguments: friendly usage, success (ARCHITECTURE §4).
    if (args.empty()) {
        printUsage(stdout);
        return kExitSuccess;
    }

    const std::string first = args[0];

    // Non-command package scripts are callable directly (`cp3c start`).
    // Built-in command words stay reserved. Nested cp3c calls made by a
    // package script skip lookup so `cp3c start` can invoke `cp3c run` safely.
    cp3::cli::PackageScript packageScript;
    if (!startsWithDash(first) && !first.ends_with(".cp3") && first != "script" && first != "config" && first != "lsp" && first != "dap" && first != "init") {
        packageScript = cp3::cli::findPackageScript(first);
        if (!packageScript.error.empty()) {
            std::fprintf(stderr, "cp3c: %s\n", packageScript.error.c_str());
            return kExitUsageError;
        }
        if (packageScript.found && isReservedCommandWord(first)) {
            std::fprintf(stderr,
                         "cp3c: config/scripts.json script '%s' conflicts with the "
                         "reserved cp3c command '%s'; rename the script in "
                         "config/scripts.json\n",
                         first.c_str(), first.c_str());
            return kExitUsageError;
        }
    }

    if (first == "-v" || first == "--version" || first == "version") {
        std::fputs(versionString().c_str(), stdout);
        std::fputc('\n', stdout);
        return kExitSuccess;
    }

    if (first == "-h" || first == "--help" || first == "help") {
        printUsage(stdout);
        return kExitSuccess;
    }

    // Determine the command word (a bare `.cp3` path means `run`).
    std::string command;
    bool filePreseeded = false;
    if (!resolveCommand(first, command, filePreseeded)) {
        if (packageScript.found) {
            cp3::cli::CliOptions scriptOptions;
            std::string err;
            if (args.size() == 2 && args[1] == "--ignore-version") scriptOptions.ignoreVersion = true;
            else if (args.size() > 1) {
                std::fprintf(stderr,"cp3c: package script '%s' does not accept extra command-line arguments\n",first.c_str());
                return kExitUsageError;
            }
            scriptOptions.positionals.push_back(first);
            if (!cli::configureProject("script",scriptOptions,err)) {
                std::fprintf(stderr,"cp3c: %s\n",err.c_str());
                return kExitUsageError;
            }
            return dispatchBuiltin("script",scriptOptions);
        }
        std::fprintf(stderr, "cp3c: unknown %s '%s'\n",
                     startsWithDash(first) ? "option" : "command", first.c_str());
        printUsage(stderr);
        return kExitUsageError;
    }

    // `lsp`, `dap` and `native-install` validate their own flags and never run
    // package.json hooks.
    const int selfOwned = runSelfOwnedCommand(command, args);
    if (selfOwned >= 0) {
        return selfOwned;
    }

    std::vector<std::string> rest(args.begin() + 1, args.end());
    cp3::cli::CliOptions opt;
    const std::string parseError = parseOptions(command, rest, opt);
    if (!parseError.empty()) {
        std::fprintf(stderr, "cp3c: %s\n", parseError.c_str());
        printUsage(stderr);
        return kExitUsageError;
    }

    // Positional -> file / command-specific payload.
    const std::string fileError = resolveFile(command, filePreseeded, first, opt);
    if (!fileError.empty()) {
        std::fprintf(stderr, "cp3c: %s\n", fileError.c_str());
        printUsage(stderr);
        return kExitUsageError;
    }

    std::string configError;
    if (command != "init" && command != "upgrade" && !command.starts_with("editor-plugin") &&
        !cli::configureProject(command, opt, configError)) {
        std::fprintf(stderr, "cp3c: %s\n", configError.c_str());
        return kExitUsageError;
    }
    const int result = dispatchCommand(command, opt);
    cp3::cli::maybeEmitUpdateReminder(command);
    return result;
}

}  // namespace cp3
