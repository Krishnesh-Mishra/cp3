// =============================================================================
// src/codegen/src/emit/program.cpp - whole-program assembly (STYLE.md §8).
//
// OWNERSHIP: codegen module. Implements cp3/codegen_program.hpp and the
// `Generator` members the header declares for it.
//
// Each module gets its own `cp3_mod_<name>` namespace, emitted in two phases (all declaration
// sections first, then all definition sections) so units that reference each
// other - a cycle included - compile in any emission order. Each non-entry
// unit's top-level statements become its `cp3_module_init()`, run from `main`
// in ModuleGraph::compilationOrder() (dependencies first, ES-module
// semantics), and the entry unit's statements run in `main` under
// `using namespace <entry-ns>;`. An import resolves through the link table
// (detail/program_link.h) to the target unit's qualified C++ name, so
// module-scope bindings keep live-binding semantics.
//
// `assembleProgram` mirrors code_generator.cpp's include/helper selection for
// the union of the units' needs; the R"( strings of the helper blocks are the
// same objects (detail/helper_blocks.h), so both paths splice the same bytes.
// =============================================================================
#include "detail/class/virtual_set.h"
#include "detail/generator/generator.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/codegen.hpp"
#include "cp3/codegen_program.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/meta/module.hpp"
#include "detail/generator/cpp_writer.h"
#include "detail/generator/fragment_cache.hpp"
#include "detail/generator/helper_blocks.h"
#include "detail/generator/mangle.h"
#include "detail/generator/program_assembly.h"
#include "detail/generator/program_link.h"
#include "detail/class/class_model.h"

namespace cp3 {

using namespace detail;

namespace {

// fnv1a64 render (reuse format); matches the CLI's hex rendering.
std::string hex64u(std::uint64_t value) {
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx",
                  static_cast<unsigned long long>(value));
    return std::string(buf, 16);
}

// ProgramNeeds <-> the fragment needsMask bit layout (see
// detail/generator/fragment_cache.hpp). The bits are filled in one place so
// the two lists cannot drift.
void applyNeedsMask(ProgramNeeds& needs, std::uint64_t mask) {
    needs.consoleStderr |= (mask & (std::uint64_t{1} << 0)) != 0;
    needs.consoleAbi |= (mask & (std::uint64_t{1} << 1)) != 0;
    needs.eventLoop |= (mask & (std::uint64_t{1} << 2)) != 0;
    needs.arith |= (mask & (std::uint64_t{1} << 3)) != 0;
    needs.math |= (mask & (std::uint64_t{1} << 4)) != 0;
    needs.number |= (mask & (std::uint64_t{1} << 5)) != 0;
    needs.str |= (mask & (std::uint64_t{1} << 6)) != 0;
    needs.path |= (mask & (std::uint64_t{1} << 7)) != 0;
    needs.os |= (mask & (std::uint64_t{1} << 8)) != 0;
    needs.json |= (mask & (std::uint64_t{1} << 9)) != 0;
    needs.jsonFile |= (mask & (std::uint64_t{1} << 10)) != 0;
    needs.process |= (mask & (std::uint64_t{1} << 11)) != 0;
    needs.processArgs |= (mask & (std::uint64_t{1} << 41)) != 0;
    needs.processOutput |= (mask & (std::uint64_t{1} << 42)) != 0;
    needs.readsRawStdin |= (mask & (std::uint64_t{1} << 43)) != 0;
    needs.stdinHistory |= (mask & (std::uint64_t{1} << 44)) != 0;
    needs.env |= (mask & (std::uint64_t{1} << 12)) != 0;
    needs.crypto |= (mask & (std::uint64_t{1} << 13)) != 0;
    needs.date |= (mask & (std::uint64_t{1} << 14)) != 0;
    needs.url |= (mask & (std::uint64_t{1} << 15)) != 0;
    needs.time |= (mask & (std::uint64_t{1} << 16)) != 0;
    needs.hash |= (mask & (std::uint64_t{1} << 17)) != 0;
    needs.text |= (mask & (std::uint64_t{1} << 18)) != 0;
    needs.readline |= (mask & (std::uint64_t{1} << 19)) != 0;
    needs.network |= (mask & (std::uint64_t{1} << 20)) != 0;
    needs.webserverSettings |= (mask & (std::uint64_t{1} << 21)) != 0;
    needs.typedArray |= (mask & (std::uint64_t{1} << 22)) != 0;
    needs.collections |= (mask & (std::uint64_t{1} << 23)) != 0;
    needs.buffer |= (mask & (std::uint64_t{1} << 24)) != 0;
    needs.fs |= (mask & (std::uint64_t{1} << 25)) != 0;
    needs.io |= (mask & (std::uint64_t{1} << 26)) != 0;
    needs.tuple |= (mask & (std::uint64_t{1} << 27)) != 0;
    needs.eventEmitter |= (mask & (std::uint64_t{1} << 28)) != 0;
    needs.bitwise |= (mask & (std::uint64_t{1} << 29)) != 0;
    needs.unionValue |= (mask & (std::uint64_t{1} << 30)) != 0;
    needs.objectValue |= (mask & (std::uint64_t{1} << 31)) != 0;
    needs.regex |= (mask & (std::uint64_t{1} << 32)) != 0;
    needs.parallel |= (mask & (std::uint64_t{1} << 33)) != 0;
    needs.worker |= (mask & (std::uint64_t{1} << 34)) != 0;
    needs.arraySort |= (mask & (std::uint64_t{1} << 35)) != 0;
    needs.arrayParallelSort |= (mask & (std::uint64_t{1} << 36)) != 0;
    needs.webserverRequest |= (mask & (std::uint64_t{1} << 37)) != 0;
    needs.sharedResource |= (mask & (std::uint64_t{1} << 38)) != 0;
    needs.messaging |= (mask & (std::uint64_t{1} << 40)) != 0;
    needs.sharedMemory |= (mask & (std::uint64_t{1} << 39)) != 0;
}

// The native-header unique-append the merge uses for reused fragments.
void appendUnique(std::vector<std::string>& out, const std::string& item) {
    for (const std::string& existing : out) {
        if (existing == item) return;
    }
    out.push_back(item);
}

// Does `site` belong to `unit`? Node ids restart per unit, so a file-worker
// site is matched to its containing unit by module name; a site with no
// owner module name is a legacy entry-unit site.
bool workerSiteBelongsToUnit(const WorkerSite& site, const CompilationUnit& unit) {
    return site.unitModuleName.empty() ? unit.isEntry
                                       : site.unitModuleName == unit.moduleName;
}

// The `main()` call of a unit's module initializer.
std::string initCall(const ProgramUnitText& unit) {
    return unit.namesp + "::cp3_module_init()";
}

// The entry unit's text, or nullptr for an empty assembly.
const ProgramUnitText* entryOf(const ProgramAssembly& assembly) {
    for (const ProgramUnitText& unit : assembly.units) {
        if (unit.isEntry) return &unit;
    }
    return nullptr;
}

// Does any unit carry top-level `await`? Then `main` itself must be a
// coroutine so the awaitable initializers can be awaited in order.
bool programHasAwait(const ProgramAssembly& assembly) {
    for (const ProgramUnitText& unit : assembly.units) {
        if (unit.usedByMain && unit.topLevelAwait) return true;
    }
    return false;
}

// Does `text` spell a cycle-collector handle, factory or visitor? Suspects
// only ever originate in `CycleRef::release` (cp3/core/cycle.hpp), reached
// only through these spellings - the same scan `applyUsageIncludes` trusts
// to select the cycle.hpp include, plus `cp3_cycle_self` (the `return this`
// spelling of a collector class).
bool hasCycleSpelling(const std::string& text) {
    return text.find("::cp3::runtime::CycleRef<") != std::string::npos ||
           text.find("::cp3::runtime::CycleWeakRef<") != std::string::npos ||
           text.find("makeCycleRef") != std::string::npos ||
           text.find("cp3_cycle_visit") != std::string::npos ||
           text.find("cp3_cycle_self") != std::string::npos;
}

// The program-wide union of the per-unit cycle-collector signals, mirroring
// `ProgramNeeds::eventLoop`: `emitProgramUnit` raises it for every unit whose
// sema verdicts, registered models or emitted texts contain a collector
// class, and `appendProgramMain` consults it (together with the assembly's
// own texts and models) before emitting the exit drain. TU-local because
// `ProgramNeeds` carries no cycle bit; reset in `buildAssembly`, the entry
// that (re)builds an assembly in this file.
bool assemblyCycleDrain = false;

// Can this program have cycle suspects at exit? Only a `CycleRef` release
// suspects, and a collector handle is spelled only for a cycle-collector
// class model, so the union of the threaded per-unit signal, the model
// registry the units populated, and the cycle spellings in the units'
// emitted texts answers it. The text scan also covers fragment-reused units
// (their model walk never ran in this process; the spliced texts carry the
// spellings) and imported classes (spelled by their consumers, or present
// in the declaring unit's own text).
bool programCanHaveCycleSuspects(const ProgramAssembly& assembly) {
    if (assemblyCycleDrain) return true;
    if (kCycleCollectorCodegen) {
        for (const ClassModel* cm : ModelRegistry::get().allClasses()) {
            if (cm != nullptr && cm->cycleCollector) return true;
        }
    }
    for (const ProgramUnitText& unit : assembly.units) {
        if (hasCycleSpelling(unit.globals) || hasCycleSpelling(unit.decls) ||
            hasCycleSpelling(unit.defs) || hasCycleSpelling(unit.mainBody)) {
            return true;
        }
    }
    return false;
}

// One unit's module initializer: the unit's top-level statements, wrapped in
// `cp3_module_init()` (`Promise<void>` when the body awaits).
std::string unitInitDef(const ProgramUnitText& unit) {
    std::string out;
    out += unit.topLevelAwait
               ? "::cp3::runtime::Promise<void> cp3_module_init() {\n"
               : "void cp3_module_init() {\n";
    out += unit.mainBody;
    if (unit.topLevelAwait) out += "    co_return;\n";
    out += "}\n";
    return out;
}

// One unit's contribution: its namespace, the declaration section, the
// definition section and (non-entry units) the module initializer. Installed
// package units contribute declarations and definitions like any other unit;
// the archive's authored sources are what the consumer compiles.
void appendUnit(std::string& out, const ProgramUnitText& unit, bool definitions) {
    out += "namespace " + unit.namesp + " {\n\n";
    out += definitions ? unit.defs : unit.decls;
    out += "\n";
    if (definitions && !unit.isEntry) out += unitInitDef(unit);
    // Worker-program mode: the entry unit's `cp3_default` definition
    // closes its namespace block (built in `buildAssembly`).
    if (definitions && !unit.workerDefaultDef.empty()) {
        out += unit.workerDefaultDef;
    }
    out += "}  // namespace " + unit.namesp + "\n\n";
}

// The generated `main()`: the process argument vector init, the module
// initializers in compilation order, the entry unit's statements, and the
// event-loop drain.
void appendProgramMain(std::string& out, const ProgramAssembly& assembly) {
    if (assembly.needs.process || assembly.needs.processArgs) {
        out += "int main(int cp3_argc, char** cp3_argv) {\n";
        out += "    ::cp3::runtime::process::initArgv(cp3_argc, cp3_argv);\n";
        const auto& n = assembly.needs;
        if (n.readsRawStdin && !n.stdinHistory && !n.readline && !n.worker &&
            !n.parallel && !n.network && n.nativeHeaders.empty()) {
            out += "    ::cp3::runtime::process::enableRawFileInput();\n";
        }
    } else {
        out += "int main() {\n";
    }
    if (programHasAwait(assembly)) {
        out += "    auto cp3_top_level = [&]() -> ::cp3::runtime::Promise<void> {\n";
        for (const ProgramUnitText& unit : assembly.units) {
            if (unit.isEntry || !unit.usedByMain) continue;
            out += unit.topLevelAwait ? "        co_await " + initCall(unit) + ";\n"
                                      : "        " + initCall(unit) + ";\n";
        }
        const ProgramUnitText* entry = entryOf(assembly);
        if (entry != nullptr) out += indentText(entry->mainBody, "    ");
        out += "        co_return;\n";
        out += "    };\n";
        out += "    cp3_top_level();\n";
    } else {
        for (const ProgramUnitText& unit : assembly.units) {
            if (!unit.isEntry && unit.usedByMain)
                out += "    " + initCall(unit) + ";\n";
        }
        const ProgramUnitText* entry = entryOf(assembly);
        if (entry != nullptr) out += entry->mainBody;
    }
    if (assembly.needs.eventLoop || assembly.needs.sharedResource) {
        out += "    ::cp3::runtime::runEventLoop();\n";
    }
    // Reclaim the remaining suspect islands
    // (docs/design/cycle-collector.md) - only when the program can have
    // suspects at all (see programCanHaveCycleSuspects). With no
    // cycle-collector class there is no `CycleRef` to release, so the
    // thread_local collector would be constructed for nothing.
    if (programCanHaveCycleSuspects(assembly)) {
        out += "    ::cp3::runtime::CycleCollector::current().drain();\n";
    }
    out += "    return 0;\n";
    out += "}\n";
}

// The generated .hpp: the program's public surface is the entry unit's
// declarations (the single-unit `buildHeader` shape, entry namespace).
std::string programHeader(const ProgramAssembly& assembly,
                          const std::string& moduleName) {
    const ProgramUnitText* entry = entryOf(assembly);
    const std::string namesp =
        entry != nullptr ? entry->namesp : suggestNamespace(moduleName);
    const std::string guard =
        "CP3_GENERATED_" + upperSnake(sanitizeIdent(moduleName)) + "_HPP";
    const ProgramNeeds& n = assembly.needs;
    std::string out;
    out += "// Generated by cp3c codegen from `" + moduleName + "` - do not edit.\n";
    out += "#ifndef " + guard + "\n";
    out += "#define " + guard + "\n\n";
    out += "#include <optional>\n";
    out += "#include <string>\n";
    if (n.unionValue) {
        // A signature can name a primitive union (`std::variant<...>`).
        out += "#include <variant>\n";
    }
    out += "\n";
    out += "#include \"cp3/core/runtime.hpp\"\n";
    if (assembly.workerModule) {
        // The entry declarations carry `cp3_default`'s ThreadHandle
        // signature, visible to the supervisor through this header.
        out += "#include \"cp3/parallel/worker.hpp\"\n";
    }
    if (n.tuple) out += "#include <tuple>\n";
    if (n.eventLoop) out += "#include \"cp3/async/promise.hpp\"\n";
    if (n.typedArray) out += "#include \"cp3/typed_array.hpp\"\n";
    if (n.arraySort) out += "#include \"cp3/array_sort.hpp\"\n";
    if (n.arrayParallelSort) out += "#include \"cp3/array_parallel_sort.hpp\"\n";
    if (n.collections) out += "#include \"cp3/std/collections.hpp\"\n";
    if (n.buffer) out += "#include \"cp3/std/buffer.hpp\"\n";
    if (n.eventEmitter) out += "#include \"cp3/async/emitter.hpp\"\n";
    if (n.regex) out += "#include \"cp3/core/regex.hpp\"\n";
    if (n.sharedResource) out += "#include \"cp3/parallel/shared_resource.hpp\"\n";
    if (n.messaging) out += "#include \"cp3/parallel/message_value.hpp\"\n";
    if (n.sharedMemory) out += "#include \"cp3/parallel/shared_array.hpp\"\n";
    out += "\n";
    if (assembly.workerModule) {
        for (const ProgramUnitText& unit : assembly.units) {
            if (!unit.isEntry && !unit.workerClassForwards.empty()) {
                out += "namespace " + unit.namesp + " {\n" +
                       unit.workerClassForwards + "}\n";
            }
        }
    }
    if (entry != nullptr && !entry->globals.empty()) {
        out += entry->globals;
        out += "\n";
    }
    out += "namespace " + namesp + " {\n\n";
    if (entry != nullptr) out += entry->decls;
    out += "\n}  // namespace " + namesp + "\n\n";
    out += "#endif  // " + guard + "\n";
    return out;
}

// The generated .cpp: the union include set, the shared helper blocks, the
// units in two phases, then `main`.
// The prologue include block for every generated TU of a program: the union of
// the units' needs. Factored so the single-TU and the per-module plural
// pipeline splice identical bytes.
std::string needsIncludes(const ProgramNeeds& n) {
    std::string out;
    out += "#include <cmath>\n#include <cstddef>\n#include <cstdint>\n";
    out += "#include <limits>\n#include <optional>\n#include <string>\n";
    out += "#include <type_traits>\n#include <functional>\n";
    if (n.tuple) out += "#include <tuple>\n";          // enum-carrying literals
    if (n.unionValue) out += "#include <variant>\n";   // primitive unions
    if (n.eventLoop) out += "#include <vector>\n";     // Promise input lists
    out += "\n";
    out += "#include \"cp3/core/runtime.hpp\"\n";
    out += "#include \"cp3/core/error.hpp\"\n";
    out += "#include \"cp3/core/checked.hpp\"\n";
    out += "#include \"cp3/core/value.hpp\"\n";
    out += "#include \"cp3/core/cycle.hpp\"\n";
    if (n.bitwise) out += "#include \"cp3/core/bitwise.hpp\"\n";
    if (n.unionValue) out += "#include \"cp3/core/union.hpp\"\n";
    if (n.arith) out += "#include \"cp3/core/arith.hpp\"\n";
    if (n.regex) out += "#include \"cp3/core/regex.hpp\"\n";
    if (n.eventLoop) out += "#include \"cp3/async/promise.hpp\"\n";
    if (n.typedArray) out += "#include \"cp3/typed_array.hpp\"\n";
    if (n.arraySort) out += "#include \"cp3/array_sort.hpp\"\n";
    if (n.arrayParallelSort) out += "#include \"cp3/array_parallel_sort.hpp\"\n";
    if (n.eventEmitter) out += "#include \"cp3/async/emitter.hpp\"\n";
    if (n.consoleStderr || n.consoleAbi) out += "#include \"cp3/std/console.hpp\"\n";
    if (n.number) out += "#include \"cp3/core/number.hpp\"\n";
    if (n.math) out += "#include \"cp3/std/math.hpp\"\n";
    if (n.str) out += "#include \"cp3/std/string.hpp\"\n";
    if (n.path) out += "#include \"cp3/std/path.hpp\"\n";
    if (n.os) out += "#include \"cp3/std/os.hpp\"\n";
    if (n.json) out += "#include \"cp3/std/json.hpp\"\n";
    if (n.jsonFile) out += "#include \"cp3/std/json_file.hpp\"\n";
    if (n.process) out += "#include \"cp3/std/process.hpp\"\n";
    else if (n.processArgs || n.processOutput)
        out += "#include \"cp3/std/process_sync.hpp\"\n";
    if (n.env) out += "#include \"cp3/std/env.hpp\"\n";
    if (n.crypto) out += "#include \"cp3/std/crypto.hpp\"\n";
    if (n.date) out += "#include \"cp3/std/date.hpp\"\n";
    if (n.url) out += "#include \"cp3/std/url.hpp\"\n";
    if (n.time) out += "#include \"cp3/std/time.hpp\"\n";
    if (n.hash) out += "#include \"cp3/std/hash.hpp\"\n";

    if (n.text) out += "#include \"cp3/std/text.hpp\"\n";
    if (n.readline) out += "#include \"cp3/std/readline.hpp\"\n";
    if (n.network) {
        out += "#include \"cp3/std/network.hpp\"\n";
        out += "#include \"cp3/std/network/tcp.hpp\"\n";
        out += "#include \"cp3/std/network/udp.hpp\"\n";
        out += "#include \"cp3/std/network/tls.hpp\"\n";
    }
    if (n.webserverSettings) out += "#include \"cp3/std/network/webserver/settings.hpp\"\n";
    if (n.webserverRequest) out += "#include \"cp3/std/network/webserver/request.hpp\"\n";
    if (n.collections) out += "#include \"cp3/std/collections.hpp\"\n";
    if (n.buffer) out += "#include \"cp3/std/buffer.hpp\"\n";
    if (n.fs) out += "#include \"cp3/std/fs.hpp\"\n";
    if (n.io) out += "#include \"cp3/std/io.hpp\"\n";
    if (n.parallel) out += "#include \"cp3/parallel/parallel.hpp\"\n";
    if (n.sharedResource) out += "#include \"cp3/parallel/shared_resource.hpp\"\n";
    if (n.messaging) out += "#include \"cp3/parallel/message_value.hpp\"\n";
    if (n.sharedMemory) out += "#include \"cp3/parallel/shared_array.hpp\"\n";
    if (n.worker) {
        out += "#include \"cp3/parallel/worker.hpp\"\n";
        // The generated worker-unit headers are included separately
        // (workerHeaderIncludes), after the helper blocks: their enum
        // sections re-export `::cp3_ts`, declared by the helper block.
    }
    // The native bindings' own headers (`import native "id" as alias`).
    for (const std::string& header : n.nativeHeaders) {
        out += header.ends_with('\n') ? header : "#include \"" + header + "\"\n";
    }
    out += "\n";
    return out;
}

// The helper blocks for every generated TU of a program, in the fixed order
// both pipelines emit them (the helper block first, then the family blocks).
// kRefHelperBlock is always on here: the ref usages are spelled by the units'
// fragments, which carry no needs bits (there is none for the ref surface),
// and a stale-cache hit must still find the overloads the forward declarations
// promise. kCollectionsHelperBlock stays gated on n.collections: the block
// names `cp3::runtime::collections::Map`, which exists only with the family's
// include, and n.collections is what selects both.
// The generated worker-unit headers, included after the helper blocks
// (and the guarded globals) so their enum sections find `::cp3_ts`.
std::string workerHeaderIncludes(const ProgramNeeds& n) {
    std::string out;
    if (!n.worker) return out;
    for (const std::string& header : n.workerHeaders) {
        out += "#include \"" + header + "\"\n";
    }
    return out;
}

std::string helperBlocks(const ProgramNeeds& n) {
    std::string out;
    out += kHelperBlock;
    if (n.typedArray) out += kTypedArrayHelperBlock;
    if (n.buffer) out += kBufferHelperBlock;
    if (n.eventEmitter) out += kEventEmitterHelperBlock;
    out += kRefHelperBlock;
    if (n.collections) out += kCollectionsHelperBlock;
    if (n.unionValue) out += unionHelperBlock();
    if (n.objectValue) out += objectHelperBlock();
    out += "\n";
    return out;
}

// Global structural shapes may contain class handles in their signatures.
// Their declarations precede the individual module declaration sections.
void appendProgramClassForwards(std::string& out, const ProgramAssembly& assembly) {
    for (const ProgramUnitText& unit : assembly.units) {
        if (!unit.workerClassForwards.empty()) {
            out += "namespace " + unit.namesp + " {\n" +
                   unit.workerClassForwards + "}\n";
        }
    }
}

// Unit fragments are independently reusable, so each carries its own set
// of guarded shapes. Only deduplicate at assembly, where the full ordered
// list is known. Compare complete generated blocks, not just guard names.
// Forward declarations and any unfamiliar text stay in their original order.
void appendProgramGlobals(std::string& out, const ProgramAssembly& assembly) {
    std::unordered_set<std::string_view> emitted;
    constexpr std::string_view open = "#ifndef CP3_";
    constexpr std::string_view define = "\n#define CP3_";
    constexpr std::string_view close = "\n#endif  // CP3_";
    for (const auto& unit : assembly.units) {
        if (unit.globals.empty()) continue;
        std::string_view rest(unit.globals);
        while (!rest.empty()) {
            const auto start = rest.find(open);
            if (start == rest.npos || (start && rest[start - 1] != '\n')) break;
            out.append(rest.substr(0, start));
            rest.remove_prefix(start);
            const auto lineEnd = rest.find('\n');
            const auto end = rest.find(close);
            if (lineEnd == rest.npos || end == rest.npos) break;
            const auto name = rest.substr(open.size(), lineEnd - open.size());
            const auto second = rest.substr(lineEnd);
            const auto tail = rest.substr(end + close.size());
            if ((!name.starts_with("OBJ_") && !name.starts_with("IFACE_")) ||
                !name.ends_with("_DEFINED") || !second.starts_with(define) ||
                !second.substr(define.size()).starts_with(name) ||
                !second.substr(define.size() + name.size()).starts_with('\n') ||
                !tail.starts_with(name) ||
                !tail.substr(name.size()).starts_with("\n\n")) break;
            const auto block = rest.substr(0, end + close.size() + name.size() + 2);
            if (emitted.insert(block).second) out.append(block);
            rest.remove_prefix(block.size());
        }
        out.append(rest);
        out += '\n';
    }
}

std::string programSource(const ProgramAssembly& assembly,
                          const std::string& moduleName) {
    const ProgramNeeds& n = assembly.needs;
    std::string out;
    out += "// Generated by cp3c codegen from `" + moduleName + "` - do not edit.\n";
    out += needsIncludes(n);
    out += helperBlocks(n);
    appendProgramClassForwards(out, assembly);
    // The generated `$o{...}` value structs are global (guarded), so every
    // unit spells the same nominal type and a worker TU can share it.
    appendProgramGlobals(out, assembly);
    out += workerHeaderIncludes(n);
    // Phase 1: every unit's declaration section (forward declarations and
    // module-scope bindings), so phase 2 can reference any unit.
    for (const ProgramUnitText& unit : assembly.units) {
        appendUnit(out, unit, false);
    }
    // Phase 2: every unit's definitions plus its module initializer.
    for (const ProgramUnitText& unit : assembly.units) {
        appendUnit(out, unit, true);
    }
    if (!assembly.workerModule) {
        const ProgramUnitText* entry = entryOf(assembly);
        if (entry != nullptr) out += "using namespace " + entry->namesp + ";\n\n";
        appendProgramMain(out, assembly);
    }
    return out;
}

}  // namespace

namespace detail {

// The shared header of the plural pipeline: every unit TU and the entry TU
// include it. Contains the same prologue the single-TU pipeline emits, the
// helper blocks, every unit's guarded globals, every unit's declaration
// section and the module-initializer forward declarations, so cross-unit
// references resolve exactly as they do through the single TU's phase 1.
// The include guard is one literal: a build directory holds one program.
std::string sharedProgramHeader(const ProgramAssembly& assembly,
                                const std::string& moduleName) {
    const ProgramNeeds& n = assembly.needs;
    std::string out;
    out += "// Generated by cp3c codegen from `" + moduleName + "` - do not edit.\n";
    out += "#ifndef CP3_PROGRAM_HPP\n";
    out += "#define CP3_PROGRAM_HPP\n\n";
    out += needsIncludes(n);
    out += helperBlocks(n);
    appendProgramClassForwards(out, assembly);
    // The generated `$o{...}` value structs are global (guarded), so every
    // TU names the same nominal type.
    appendProgramGlobals(out, assembly);
    out += workerHeaderIncludes(n);
    // Phase 1: every unit's declaration section (forward declarations and
    // module-scope bindings), so per-unit TUs can reference one another in
    // any order. Non-entry units additionally forward-declare their
    // module initializer for the entry TU's main.
    for (const ProgramUnitText& unit : assembly.units) {
        appendUnit(out, unit, /*definitions=*/false);
        if (unit.isEntry) continue;
        out += "namespace " + unit.namesp + " {\n";
        out += unit.topLevelAwait
                   ? "::cp3::runtime::Promise<void> cp3_module_init();\n"
                   : "void cp3_module_init();\n";
        out += "}  // namespace " + unit.namesp + "\n\n";
    }
    out += "#endif  // CP3_PROGRAM_HPP\n";
    return out;
}

// One checked unit as its own translation unit: the shared header plus the
// unit's definitions and its module initializer.
std::string unitModuleSource(const ProgramUnitText& unit) {
    std::string out;
    out += "// Generated by cp3c codegen from `" + unit.sourceKey +
           "` - do not edit.\n";
    out += "#include \"cp3_program.hpp\"\n\n";
    appendUnit(out, unit, /*definitions=*/true);
    return out;
}

// The small entry TU: the shared header, the entry namespace block (its
// definitions), the using declaration and the program's main (module
// initializers in compilation order, then the entry body and the event-loop
// drain).
std::string entryModuleSource(const ProgramAssembly& assembly,
                              const std::string& moduleName) {
    std::string out;
    out += "// Generated by cp3c codegen from `" + moduleName + "` - do not edit.\n";
    out += "#include \"cp3_program.hpp\"\n\n";
    const ProgramUnitText* entry = entryOf(assembly);
    if (entry != nullptr) {
        appendUnit(out, *entry, /*definitions=*/true);
        if (!assembly.workerModule) {
            out += "using namespace " + entry->namesp + ";\n\n";
        }
    }
    if (!assembly.workerModule) appendProgramMain(out, assembly);
    return out;
}

// The unit TU name: the sourceKey (the unit's logical module name, e.g.
// "lib/base/b0") mirrors the project layout under the build directory.
// These are paths, not C++ identifiers. Keep names such as "api.v2" and
// "user routes" intact, but never reproduce parent traversal or drive roots.
std::string unitNameForPath(const std::string& sourceKey,
                            const std::string& packageRoot) {
    std::vector<std::string> segments;
    std::size_t start = 0;
    while (start <= sourceKey.size()) {
        const std::size_t end = sourceKey.find('/', start);
        std::string seg = sourceKey.substr(start,
                                           end == std::string::npos ? std::string::npos
                                                                     : end - start);
        for (char& c : seg) {
            if (c == '\\' || c == ':' || static_cast<unsigned char>(c) < 32) c = '_';
        }
        if (seg.find_last_not_of(". ") == std::string::npos) {
            seg.assign(seg.size(), '_');
        }
        if ((seg == "packages" || seg == "link") &&
            !segments.empty() && segments.back() == ".cp3") {
            // Only rewrite the output path. Keep the full package identity
            // and each embedded owner's path in both the TU and object tree.
            segments.back() = segments.size() == 1 ? packageRoot : "_packages";
            if (seg == "link") segments.push_back("link");
        } else if (!seg.empty()) {
            segments.push_back(std::move(seg));
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (segments.empty()) return "unit";
    std::string out;
    for (const std::string& seg : segments) {
        out += seg;
        out += '/';
    }
    out.pop_back();
    return out;
}

GeneratedProgramModules assembleProgramModules(const ProgramAssembly& assembly,
                                               const std::string& moduleName) {
    GeneratedProgramModules out;
    out.sharedHeader.source = sharedProgramHeader(assembly, moduleName);
    out.sharedHeader.header = programHeader(assembly, moduleName);
    // A project may already own a top-level _packages directory. Leave
    // application paths alone and give generated dependencies a free root.
    std::unordered_set<std::string> roots;
    for (const auto& unit : assembly.units) {
        std::string root = unit.sourceKey.substr(0, unit.sourceKey.find('/'));
        for (char& ch : root) {
            if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        }
        roots.insert(std::move(root));
    }
    std::string packageRoot = "_packages";
    while (roots.contains(packageRoot)) packageRoot.insert(0, "_");
    for (const ProgramUnitText& unit : assembly.units) {
        // The entry unit's definitions belong in the entry TU itself (it
        // carries the namespace block, the using directive and main());
        // emitting a second TU for it would overwrite it.
        if (unit.isEntry) continue;
        GeneratedProgramUnit u;
        u.name = unitNameForPath(unit.sourceKey, packageRoot);
        u.sourceKey = unit.sourceKey;
        u.source = unitModuleSource(unit);
        out.units.push_back(std::move(u));
    }
    out.entry.source = entryModuleSource(assembly, moduleName);
    out.entry.header = programHeader(assembly, moduleName);
    return out;
}

GeneratedModule assembleProgram(const ProgramAssembly& assembly,
                                const std::string& moduleName) {
    GeneratedModule module;
    module.header = programHeader(assembly, moduleName);
    module.source = programSource(assembly, moduleName);
    return module;
}

}  // namespace detail

// -----------------------------------------------------------------------------
// Generator - whole-program orchestration
// -----------------------------------------------------------------------------

// The shared assembly of the single-TU and the per-module plural pipelines:
// the link, the program-wide virtual set and every unit's texts in emission
// order.
ProgramAssembly Generator::buildAssembly(
    const ModuleGraph& graph, const std::vector<CheckedModuleUnit>& units) {
    // The class/object model registry is a process-global cache shared by
    // every unit in one build; the dev watcher rebuilds in the same process,
    // and without a per-build wipe the registry would keep the previous
    // build's models. Those models' decl pointers reference dead ASTs and
    // classOwnedByThisUnit() (an AST file pointer identity test) would drop
    // the class from every rebuilt unit, emitting an empty namespace block.
    ModelRegistry::get().reset();
    assemblyCycleDrain = false;
    // Worker-program mode prefixes every unit namespace with the worker
    // module name, so this TU never redefines the entry program's units.
    const ProgramLink link = buildProgramLink(
        graph, units, options_.workerModule ? moduleName_ : std::string{});
    // One pass over every unit's AST, BEFORE any class is emitted: the
    // program-wide set of members that must lower as `virtual`. An override
    // can be declared in a unit other than the one emitting the base's
    // struct, so this runs across all units at once; an empty set means no
    // unit's class overridden anywhere in the program.
    std::vector<const Program*> asts;
    asts.reserve(units.size());
    std::unordered_set<const Program*> seen;
    for (const CheckedModuleUnit& checked : units) {
        if (!checked.unit || !checked.unit->ast) continue;
        const Program* ast = checked.unit->ast.get();
        if (seen.insert(ast).second) asts.push_back(ast);
    }
    const std::unordered_set<std::string> virtualSet =
        detail::buildVirtualMethodSet(asts);
    // Map-order observability (#20): reset the registry, scan every unit,
    // and install the proven-unobserved spellings before any unit emits
    // (classify must spell consistently across units). Any unit without
    // ast/sema leaves the registry empty (fail-closed: all tracked).
    detail::resetMapOrderRegistry();
    {
        std::unordered_set<std::string> observedAll;
        bool complete = true;
        for (const CheckedModuleUnit& checked : units) {
            if (!checked.unit || !checked.unit->ast || checked.sema == nullptr) {
                complete = false;
                break;
            }
            std::unordered_set<std::string> observed =
                detail::scanMapOrderObservability(*checked.unit->ast,
                                                  *checked.sema);
            observedAll.insert(observed.begin(), observed.end());
        }
        if (complete) {
            std::unordered_set<std::string> unobserved;
            for (const std::string& seenKey :
                 detail::mapOrderSeenSpellings()) {
                if (observedAll.count(seenKey) == 0) unobserved.insert(seenKey);
            }
            detail::setMapOrderUnobservedSpellings(unobserved);
        }
    }
    // v0.2.5 Phase 2: the CLI-validated fragment cache (Incremental only,
    // pinned by env var). Byte-identical fragments reuse the unit's text;
    // the shared header stays byte-identical and the build manifest keeps
    // reusing objects.
    // Worker-program fragments are keyed by the entry program's unit
    // names and carry entry-program namespaces; never splice them here.
    std::unique_ptr<detail::FragmentCache> fragmentCache(
        options_.workerModule || options_.sharedWorkerGraph
            ? nullptr : detail::loadFragmentCache());
    if (fragmentCache) {
        fragmentCache_ = fragmentCache.get();
        fragmentCachePath_ =
            std::getenv("CP3_INCREMENTAL_FRAGMENTS") != nullptr
                ? std::getenv("CP3_INCREMENTAL_FRAGMENTS")
                : std::string{};
        fragmentOut_.clear();
    }
    ProgramAssembly assembly;
    for (CompilationUnit* unit : graph.programOrder()) {
        if (unit == nullptr || unit->ast == nullptr) continue;
        if (unit->isPrelude && !unit->isEntry) continue;
        // A cached fragment is used even when the unit's sema is missing,
        // but only through the splice inside emitProgramUnit; the default
        // path still requires sema.
        if (link.semas.find(unit->id) == link.semas.end() &&
            !fragmentCache_) {
            continue;
        }
        emitProgramUnit(link, *unit, assembly, &virtualSet);
    }
    if (options_.sharedWorkerGraph) {
        std::unordered_set<std::uint32_t> mainUnits;
        for (const auto* unit : graph.compilationOrder()) mainUnits.insert(unit->id);
        std::unordered_map<std::uint32_t, ProgramUnitText*> texts;
        for (auto& text : assembly.units) {
            text.usedByMain = mainUnits.contains(text.unitId);
            texts.emplace(text.unitId, &text);
        }
        for (auto* root : graph.units()) {
            if (!root->isWorkerEntry) continue;
            auto& text = *texts.at(root->id);
            if (text.workerSignature.empty()) continue;
            std::string initializers;
            bool asyncInit = false;
            for (const auto* dependency : graph.compilationOrder(*root)) {
                const auto it = texts.find(dependency->id);
                if (it == texts.end() || it->second->isEntry) continue;
                const bool awaits = it->second->topLevelAwait;
                asyncInit |= awaits;
                initializers += awaits ? "    co_await " : "    ";
                initializers += initCall(*it->second) + ";\n";
            }
            if (!asyncInit) {
                text.workerDefaultDef = text.workerSignature + " {\n" +
                    initializers + text.workerEntryBody + "}\n";
            } else {
                // The worker's entry must run only after async dependency
                // initializers settle. A real coroutine function keeps its
                // parameters alive across suspension.
                const auto params = text.workerSignature.substr(
                    text.workerSignature.find('('));
                const auto nameBegin = params.find_last_of(' ') + 1;
                const auto parameter = params.substr(nameBegin,
                    params.size() - nameBegin - 1);
                text.workerDefaultDef =
                    "static void cp3_run_worker_entry" + params +
                    " {\n" + text.workerEntryBody + "}\n" +
                    "::cp3::runtime::Promise<void> cp3_start_worker" + params +
                    " {\n" + initializers + "    cp3_run_worker_entry(" +
                    parameter + ");\n    co_return;\n}\n" +
                    text.workerSignature + " {\n    cp3_start_worker(" +
                    parameter + ");\n}\n";
            }
        }
    }
    if (fragmentCache_ != nullptr) {
        // Rewrite the cache with the union of reused and freshly emitted
        // records so stale generations disappear and fresh records carry
        // this build's fingerprints on the next run. Best effort.
        std::unordered_set<std::string> freshKeys;
        freshKeys.reserve(fragmentOut_.size());
        for (const detail::FragmentRecord& rec : fragmentOut_) {
            freshKeys.insert(rec.unitKey);
        }
        for (const CompilationUnit* unit : graph.compilationOrder()) {
            if (unit == nullptr || !unit->ast) continue;
            if (unit->isPrelude && !unit->isEntry) continue;
            if (freshKeys.count(unit->moduleName) != 0) continue;
            const auto it = fragmentCache_->records.find(unit->moduleName);
            if (it != fragmentCache_->records.end()) {
                fragmentOut_.push_back(it->second);
            }
        }
        if (!fragmentCachePath_.empty()) {
            detail::writeFragmentCache(fragmentCachePath_, fragmentOut_);
        }
    }
    if (options_.workerModule) {
        // Worker-program mode: the entry unit's `cp3_default` runs the
        // dependency initializers, then the entry's own top-level
        // statements (its prologue), then the entry arrow's body - the
        // whole-program spelling of `runWorkerModule`.
        assembly.workerModule = true;
        assembly.needs.worker = true;
        bool built = false;
        for (ProgramUnitText& entryText : assembly.units) {
            if (!entryText.isEntry || entryText.workerSignature.empty()) {
                continue;
            }
            std::string def = entryText.workerSignature + " {\n";
            for (const ProgramUnitText& dep : assembly.units) {
                if (dep.isEntry) continue;
                // An awaiting initializer starts eagerly and its promise
                // is driven by the worker thread's loop.
                def += "    " + dep.namesp + "::cp3_module_init();\n";
            }
            if (entryText.topLevelAwait) {
                def += "    auto cp3_top_level = [&]() -> "
                       "::cp3::runtime::Promise<void> {\n";
                def += indentText(entryText.mainBody, "    ");
                def += "        co_return;\n";
                def += "    };\n";
                def += "    cp3_top_level();\n";
            } else {
                def += entryText.mainBody;
            }
            def += entryText.workerEntryBody;
            def += "}\n";
            entryText.workerDefaultDef = std::move(def);
            built = true;
        }
        if (!built) assembly.workerEntryFailed = true;
    }
    fragmentCache_ = nullptr;
    fragmentCachePath_.clear();
    fragmentOut_.clear();
    return assembly;
}

GeneratedModule Generator::runProgram(
    const ModuleGraph& graph, const std::vector<CheckedModuleUnit>& units) {
    ProgramAssembly assembly = buildAssembly(graph, units);
    if (assembly.workerEntryFailed) return GeneratedModule{};
    return assembleProgram(assembly, moduleName_);
}

GeneratedProgramModules Generator::runProgramModules(
    const ModuleGraph& graph, const std::vector<CheckedModuleUnit>& units) {
    ProgramAssembly assembly = buildAssembly(graph, units);
    if (assembly.workerEntryFailed) return GeneratedProgramModules{};
    return assembleProgramModules(assembly, moduleName_);
}

// A reused fragment never runs its own model walk in this process: it does
// not emit, so collectModels is never called. Without this, a unit emitted
// after the reused one would resolve one of that unit's imported classes to
// the importer's namespace (where no struct exists) instead of the declaring
// unit's. Top-level declarations only: an imported class is spelled through
// its declaring unit, and an interface's spelling comes from its registered
// shape label.
void Generator::registerFragmentUnitModels(const CompilationUnit& unit) {
    if (unit.ast == nullptr) return;
    ModelRegistry& reg = ModelRegistry::get();
    const std::string previous = reg.namesp();
    const std::string ns = suggestNamespace(unit.moduleName);
    reg.setNamespace(ns);
    for (const auto& stmtPtr : unit.ast->body) {
        if (!stmtPtr) continue;
        const Stmt* target = stmtPtr.get();
        if (target->kind == NodeKind::ExportDeclaration) {
            const auto& ed = static_cast<const ExportDeclaration&>(*target);
            target = ed.declaration.get();
        }
        if (target == nullptr) continue;
        if (target->kind == NodeKind::ClassDeclaration) {
            const auto& c = static_cast<const ClassDeclaration&>(*target);
            const bool fresh = reg.classByName(c.name) == nullptr;
            ClassModel& cm = reg.addClass(c.name, false, &c);
            if (cm.typeParams.empty()) {
                for (const auto& tp : c.typeParams) {
                    if (tp) cm.typeParams.push_back(tp->name);
                }
            }
            if (fresh || cm.decl == &c) {
                cm.cpp = "::" + ns + "::" + cm.structName;
            }
            continue;
        }
        if (target->kind == NodeKind::InterfaceDeclaration) {
            registerInterface(static_cast<const InterfaceDeclaration&>(*target));
        }
    }
    reg.setNamespace(previous);
}

void Generator::emitProgramUnit(const ProgramLink& link,
                                const CompilationUnit& unit,
                                ProgramAssembly& assembly,
                                const std::unordered_set<std::string>* virtualSet) {
    // v0.2.5 Phase 2: splice a verified fragment when one exists. The CLI
    // already validated the full key (source bytes, interface fingerprint,
    // program shape, toolchain + profile); this re-verifies the cheap,
    // locally-computable parts and the isEntry/isPackage flags. A miss falls
    // through to the fresh emit path below.
    if (fragmentCache_ != nullptr) {
        const auto recIt = fragmentCache_->records.find(unit.moduleName);
        if (recIt != fragmentCache_->records.end()) {
            const detail::FragmentRecord& rec = recIt->second;
            if (rec.sourceHash == hex64u(detail::fragmentSourceHashOf(unit)) &&
                rec.fragmentSourceKey == unit.moduleName + ":" +
                    hex64u(detail::mapOrderRegistryVersion()) &&
                rec.isEntry == unit.isEntry &&
                rec.isPackage == unit.isPackage) {
                // The reused unit's emit walk is skipped entirely, so its
                // declarations never reach the shared model registry. Register
                // just the top-level names (under its own namespace) so units
                // emitted after it spell them correctly.
                registerFragmentUnitModels(unit);
                if (const char* dbg = std::getenv("CP3_INCREMENTAL_DEBUG");
                    dbg != nullptr && *dbg != '\0') {
                    std::fprintf(stderr,
                                 "cp3c: incremental reuse: %s\n",
                                 unit.moduleName.c_str());
                }
                const auto surfaceIt = link.surfaces.find(unit.id);
                ProgramUnitText text;
                text.namesp = surfaceIt != link.surfaces.end()
                                  ? surfaceIt->second.namesp
                                  : suggestNamespace(unit.moduleName);
                // Reused fragments still need their top-level class forwards
                // before any global function-valued object shape is emitted.
                for (const auto& stmt : unit.ast->body) {
                    if (!stmt) continue;
                    const Stmt* decl = stmt.get();
                    if (decl->kind == NodeKind::ExportDeclaration) {
                        decl = static_cast<const ExportDeclaration&>(*decl).declaration.get();
                    }
                    if (!decl || decl->kind != NodeKind::ClassDeclaration) continue;
                    const auto& c = static_cast<const ClassDeclaration&>(*decl);
                    if (!c.typeParams.empty()) {
                        text.workerClassForwards += "template <";
                        for (size_t i = 0; i < c.typeParams.size(); ++i) {
                            if (i != 0) text.workerClassForwards += ", ";
                            text.workerClassForwards += "typename " + mapIdent(c.typeParams[i]->name);
                        }
                        text.workerClassForwards += ">\n";
                    }
                    text.workerClassForwards += "struct " + mapIdent(c.name) + ";\n";
                }
                text.sourceKey = unit.moduleName;
                text.isEntry = unit.isEntry;
                text.globals = rec.globals;
                text.decls = rec.decls;
                text.defs = rec.defs;
                text.mainBody = rec.mainBody;
                text.topLevelAwait = rec.topLevelAwait;
                ProgramNeeds& n = assembly.needs;
                applyNeedsMask(n, rec.needsMask);
                for (const std::string& header : rec.nativeHeaders) {
                    appendUnique(n.nativeHeaders, header);
                }
                for (const WorkerSite& site : options_.workers) {
                    if (site.inlineSite || site.headerPath.empty()) {
                        continue;
                    }
                    if (!workerSiteBelongsToUnit(site, unit)) continue;
                    appendUnique(n.workerHeaders, site.headerPath);
                }
                // The reused unit's model walk never ran here, so its
                // collector signal is read off the spliced texts (the same
                // texts the TU will compile).
                if (!assemblyCycleDrain &&
                    (hasCycleSpelling(text.globals) ||
                     hasCycleSpelling(text.decls) || hasCycleSpelling(text.defs) ||
                     hasCycleSpelling(text.mainBody))) {
                    assemblyCycleDrain = true;
                }
                assembly.units.push_back(std::move(text));
                return;
            }
        }
    }
    const auto semaIt = link.semas.find(unit.id);
    if (semaIt == link.semas.end() || semaIt->second == nullptr || !unit.ast) {
        return;
    }
    // Each unit lowers with its own type mode, and only its own worker
    // sites: node ids restart per unit, so another unit's site id could
    // collide with a `new Worker` node here. The entry keeps the whole
    // options value (enums/classes/interfaces ride along as before);
    // a non-entry unit receives just its filtered sites.
    CodegenOptions options = unit.isEntry ? options_ : CodegenOptions{};
    options.workers.clear();
    for (const WorkerSite& site : options_.workers) {
        if (workerSiteBelongsToUnit(site, unit)) {
            options.workers.push_back(site);
        }
    }
    options.nativeBindings = options_.nativeBindings;
    const auto importsIt = link.imports.find(unit.id);
    if (options_.sharedWorkerGraph && importsIt != link.imports.end()) {
        options.importedEnums.clear();
        for (const auto& [name, binding] : importsIt->second) {
            if (binding.enumDecl != nullptr) options.importedEnums.push_back(binding.enumDecl);
        }
    }
    const std::string packageRoot = unit.packageRoot.generic_string();
    std::erase_if(options.nativeBindings, [&](const NativeBinding& binding) {
        return std::find(binding.packageRoots.begin(), binding.packageRoots.end(), packageRoot) ==
               binding.packageRoots.end();
    });
    // Each worker runs the shared graph's module initializers against its
    // own thread-local bindings, regardless of the C++ file layout.
    const std::string innerModuleName =
        options_.workerModule ? moduleName_ + "__" + unit.moduleName
                              : unit.moduleName;
    Generator inner(sink_, *semaIt->second, innerModuleName, lineMapping_,
                    options);
    inner.programMode_ = true;
    inner.workerProgramModule_ = options_.workerModule || options_.sharedWorkerGraph;
    inner.virtualMethodSet_ = virtualSet;
    if (importsIt != link.imports.end()) inner.linkedNames_ = importsIt->second;
    ProgramUnitText text;
    const auto surfaceIt = link.surfaces.find(unit.id);
    text.namesp = surfaceIt != link.surfaces.end()
                      ? surfaceIt->second.namesp
                      : suggestNamespace(unit.moduleName);
    text.sourceKey = unit.moduleName;
    text.isEntry = unit.isEntry;
    text.unitId = unit.id;
    inner.runUnit(*unit.ast, text.decls, text.defs, text.mainBody,
                  text.globals);
    if (!inner.workerModuleGlobals_.empty()) {
        text.defs.insert(0, inner.workerModuleGlobals_);
    }
    text.topLevelAwait = inner.topLevelAwait_;
    text.workerClassForwards = inner.classFwdDecls_;
    if ((options_.workerModule && unit.isEntry) || unit.isWorkerEntry) {
        // The entry arrow's body and channel signature, emitted by the
        // entry unit's own generator (its enums/models are the ones the
        // channel spellings resolve against).
        detail::WorkerUnitEntry entry;
        if (!inner.resolveWorkerUnitEntry(*unit.ast, entry)) {
            assembly.workerEntryFailed = true;
        } else {
            text.workerSignature =
                "void cp3_default(::cp3::runtime::ThreadHandle<" +
                entry.inCpp + ", " + entry.outCpp + ">& " +
                mapIdent(entry.threadName) + ")";
            inner.emitWorkerEntryBody(*entry.arrow, entry.channel.in,
                                      entry.channel.out,
                                      text.workerEntryBody);
            text.decls += text.workerSignature + ";\n";
        }
    }
    // The per-unit cycle-collector signal (see assemblyCycleDrain): this
    // unit's own sema verdicts, its emitted spellings, and the shared
    // registry (cumulative over the units emitted so far, dependencies
    // first - a superset for this unit, exact for the program union).
    if (!assemblyCycleDrain) {
        for (const auto& verdict : inner.sema_.cycleEligible) {
            if (verdict.second) {
                assemblyCycleDrain = true;
                break;
            }
        }
    }
    if (!assemblyCycleDrain &&
        (hasCycleSpelling(text.globals) || hasCycleSpelling(text.decls) ||
         hasCycleSpelling(text.defs) || hasCycleSpelling(text.mainBody))) {
        assemblyCycleDrain = true;
    }
    if (!assemblyCycleDrain && kCycleCollectorCodegen) {
        for (const ClassModel* cm : ModelRegistry::get().allClasses()) {
            if (cm != nullptr && cm->cycleCollector) {
                assemblyCycleDrain = true;
                break;
            }
        }
    }
    // v0.2.5 Phase 2: capture the needs mask this unit produced, so the
    // recorded fragment can replay these bits when this unit is reused.
    std::uint64_t needsMask = 0;
    needsMask |= inner.consoleStderr_ ? (std::uint64_t{1} << 0) : 0;
    needsMask |= inner.needsConsoleAbi_ ? (std::uint64_t{1} << 1) : 0;
    needsMask |= (inner.needsEventLoop_ || inner.topLevelAwait_)
                     ? (std::uint64_t{1} << 2)
                     : 0;
    needsMask |= inner.needsArith_ ? (std::uint64_t{1} << 3) : 0;
    needsMask |= inner.needsMath_ ? (std::uint64_t{1} << 4) : 0;
    needsMask |= inner.needsNumber_ ? (std::uint64_t{1} << 5) : 0;
    needsMask |= inner.needsString_ ? (std::uint64_t{1} << 6) : 0;
    needsMask |= inner.needsPath_ ? (std::uint64_t{1} << 7) : 0;
    needsMask |= inner.needsOs_ ? (std::uint64_t{1} << 8) : 0;
    needsMask |= inner.needsJson_ ? (std::uint64_t{1} << 9) : 0;
    needsMask |= inner.needsJsonFile_ ? (std::uint64_t{1} << 10) : 0;
    needsMask |= inner.needsProcess_ ? (std::uint64_t{1} << 11) : 0;
    needsMask |= inner.needsProcessArgs_ ? (std::uint64_t{1} << 41) : 0;
    needsMask |= inner.needsProcessOutput_ ? (std::uint64_t{1} << 42) : 0;
    needsMask |= inner.readsRawStdin_ ? (std::uint64_t{1} << 43) : 0;
    needsMask |= inner.needsStdinHistory_ ? (std::uint64_t{1} << 44) : 0;
    needsMask |= inner.needsEnv_ ? (std::uint64_t{1} << 12) : 0;
    needsMask |= inner.needsCrypto_ ? (std::uint64_t{1} << 13) : 0;
    needsMask |= inner.needsDate_ ? (std::uint64_t{1} << 14) : 0;
    needsMask |= inner.needsUrl_ ? (std::uint64_t{1} << 15) : 0;
    needsMask |= inner.needsTime_ ? (std::uint64_t{1} << 16) : 0;
    needsMask |= inner.needsHash_ ? (std::uint64_t{1} << 17) : 0;
    needsMask |= inner.needsText_ ? (std::uint64_t{1} << 18) : 0;
    needsMask |= inner.needsReadline_ ? (std::uint64_t{1} << 19) : 0;
    needsMask |= inner.needsNetwork_ ? (std::uint64_t{1} << 20) : 0;
    needsMask |= inner.needswebserverSettings_ ? (std::uint64_t{1} << 21) : 0;
    needsMask |= inner.needsTypedArray_ ? (std::uint64_t{1} << 22) : 0;
    needsMask |= inner.needsCollections_ ? (std::uint64_t{1} << 23) : 0;
    needsMask |= inner.needsBuffer_ ? (std::uint64_t{1} << 24) : 0;
    needsMask |= inner.needsFs_ ? (std::uint64_t{1} << 25) : 0;
    needsMask |= inner.needsIo_ ? (std::uint64_t{1} << 26) : 0;
    needsMask |= inner.needsTuple_ ? (std::uint64_t{1} << 27) : 0;
    needsMask |= inner.needsEventEmitter_ ? (std::uint64_t{1} << 28) : 0;
    needsMask |= inner.needsBitwise_ ? (std::uint64_t{1} << 29) : 0;
    needsMask |= inner.needsUnion_ ? (std::uint64_t{1} << 30) : 0;
    needsMask |= inner.needsObject_ ? (std::uint64_t{1} << 31) : 0;
    needsMask |= inner.needsRegex_ ? (std::uint64_t{1} << 32) : 0;
    needsMask |= inner.needsParallel_ ? (std::uint64_t{1} << 33) : 0;
    needsMask |= inner.needsWorker_ ? (std::uint64_t{1} << 34) : 0;
    needsMask |= inner.needsArraySort_ ? (std::uint64_t{1} << 35) : 0;
    needsMask |= inner.needsArrayParallelSort_ ? (std::uint64_t{1} << 36) : 0;
    needsMask |= inner.needswebserverRequest_ ? (std::uint64_t{1} << 37) : 0;
    needsMask |= inner.needsSharedResource_ ? (std::uint64_t{1} << 38) : 0;
    needsMask |= inner.needsMessaging_ ? (std::uint64_t{1} << 40) : 0;
    needsMask |= inner.needsSharedMemory_ ? (std::uint64_t{1} << 39) : 0;

    ProgramNeeds& n = assembly.needs;
    n.consoleStderr |= inner.consoleStderr_;
    n.consoleAbi |= inner.needsConsoleAbi_;
    n.eventLoop |= inner.needsEventLoop_ || inner.topLevelAwait_;
    n.arith |= inner.needsArith_;
    n.math |= inner.needsMath_;
    n.number |= inner.needsNumber_;
    n.str |= inner.needsString_;
    n.path |= inner.needsPath_;
    n.os |= inner.needsOs_;
    n.json |= inner.needsJson_;
    n.jsonFile |= inner.needsJsonFile_;
    n.process |= inner.needsProcess_;
    n.processArgs |= inner.needsProcessArgs_;
    n.processOutput |= inner.needsProcessOutput_;
    n.readsRawStdin |= inner.readsRawStdin_;
    n.stdinHistory |= inner.needsStdinHistory_;
    n.env |= inner.needsEnv_;
    n.crypto |= inner.needsCrypto_;
    n.date |= inner.needsDate_;
    n.url |= inner.needsUrl_;
    n.time |= inner.needsTime_;
    n.hash |= inner.needsHash_;

    n.text |= inner.needsText_;
    n.readline |= inner.needsReadline_;
    n.network |= inner.needsNetwork_;
    n.webserverSettings |= inner.needswebserverSettings_;
    n.webserverRequest |= inner.needswebserverRequest_;
    n.typedArray |= inner.needsTypedArray_;
    n.collections |= inner.needsCollections_;
    n.buffer |= inner.needsBuffer_;
    n.fs |= inner.needsFs_;
    n.io |= inner.needsIo_;
    n.tuple |= inner.needsTuple_;
    n.eventEmitter |= inner.needsEventEmitter_;
    n.bitwise |= inner.needsBitwise_;
    n.unionValue |= inner.needsUnion_;
    n.objectValue |= inner.needsObject_;
    n.regex |= inner.needsRegex_;
    n.parallel |= inner.needsParallel_;
    n.worker |= inner.needsWorker_;
    n.arraySort |= inner.needsArraySort_;
    n.arrayParallelSort |= inner.needsArrayParallelSort_;
    n.sharedResource |= inner.needsSharedResource_;
    n.messaging |= inner.needsMessaging_;
    n.sharedMemory |= inner.needsSharedMemory_;
    for (const std::string& header : inner.nativeHeaders_) {
        bool seen = false;
        for (const std::string& existing : n.nativeHeaders) {
            if (existing == header) seen = true;
        }
        if (!seen) n.nativeHeaders.push_back(header);
    }
    for (const WorkerSite& site : options.workers) {
        if (site.inlineSite || site.headerPath.empty()) continue;
        appendUnique(n.workerHeaders, site.headerPath);
    }
    if (fragmentCache_ != nullptr) {
        detail::FragmentRecord rec;
        rec.unitKey = unit.moduleName;
        // The CLI validates the raw source hash before and after codegen.
        // Keep the map-order decision in the separate fragment key.
        rec.sourceHash = hex64u(detail::fragmentSourceHashOf(unit));
        rec.fragmentSourceKey = unit.moduleName + ":" +
                                hex64u(detail::mapOrderRegistryVersion());
        rec.namesp = text.namesp;
        rec.globals = text.globals;
        rec.decls = text.decls;
        rec.defs = text.defs;
        rec.mainBody = text.mainBody;
        rec.needsMask = needsMask;
        rec.nativeHeaders = inner.nativeHeaders_;
        rec.isEntry = unit.isEntry;
        rec.isPackage = unit.isPackage;
        rec.topLevelAwait = text.topLevelAwait;
        fragmentOut_.push_back(std::move(rec));
    }
    assembly.units.push_back(std::move(text));
}

// -----------------------------------------------------------------------------
// The whole-program boundary (cp3/codegen_program.hpp)
// -----------------------------------------------------------------------------

GeneratedModule generateProgram(const GenerateProgramInput& input) {
    const SemaResult* entrySema = nullptr;
    for (const CheckedModuleUnit& checked : input.units) {
        if (checked.unit != nullptr && checked.unit->isEntry &&
            checked.sema != nullptr) {
            entrySema = checked.sema;
        }
    }
    SemaResult noSema;  // the outer generator only orchestrates the units
    Generator generator(input.sink, entrySema != nullptr ? *entrySema : noSema,
                        input.moduleName, input.lineDirectives, input.options);
    return generator.runProgram(input.graph, input.units);
}

GeneratedProgramModules generateProgramModules(const GenerateProgramInput& input) {
    const SemaResult* entrySema = nullptr;
    for (const CheckedModuleUnit& checked : input.units) {
        if (checked.unit != nullptr && checked.unit->isEntry &&
            checked.sema != nullptr) {
            entrySema = checked.sema;
        }
    }
    SemaResult noSema;  // the outer generator only orchestrates the units
    Generator generator(input.sink, entrySema != nullptr ? *entrySema : noSema,
                        input.moduleName, input.lineDirectives, input.options);
    return generator.runProgramModules(input.graph, input.units);
}

}  // namespace cp3
