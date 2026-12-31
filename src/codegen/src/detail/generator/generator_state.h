// =============================================================================
// src/codegen/src/detail/generator_state.h - PRIVATE `Generator` state storage.
//
// The per-unit state of `Generator` (detail/generator.h): the int64 fast-path
// state, the diagnostic sink and sema out-params, the emitted-include flags,
// the registered JSON/enum/worker shapes and the type environment. It lives in
// its own header so `generator.h` (and the `Generator` type-size) stay within
// the source budgets (STYLE.md sec.2); `Generator` inherits the block privately,
// so every emit unit reads the members under their historic names. This header
// is implementation detail: it lives under `src/codegen/src/detail/` and is
// never included by another module (STYLE.md §3).
// =============================================================================
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"
#include "cp3/codegen.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "detail/class/captures.h"
#include "detail/int/enums.h"
#include "detail/generator/mangle.h"
#include "detail/generator/program_link.h"
#include "detail/generator/type_map.h"

namespace cp3 {

class Generator;

// Loop-local int64 promotion plan (support/int/int_mode.cpp analysis,
// emit/control/control.cpp emission): one counted loop whose counter (and
// optionally one accumulator) is re-emitted as std::int64_t behind entry
// gates (`toInt64Exact` on the counter start / bound / invariants /
// accumulator plus affine range constraints). A false gate emits the
// ordinary double loop unchanged, so every field here is a proof input the
// emission gates on, never a compile-time assumption.
struct LoopInt64Plan {
    std::uint32_t loopNode = 0;
    std::string counterName;
    std::uint32_t counterBinding = 0;
    const Identifier* counterRep = nullptr;  // a counter read node (gate text)
    std::int64_t counterStart = 0;           // for-let literal start (while: unused)
    bool boundLiteral = false;
    std::int64_t boundValue = 0;
    std::string boundName;                   // identifier bound (when !boundLiteral)
    std::uint32_t boundBinding = 0;
    const Identifier* boundRep = nullptr;
    bool boundInclusive = false;             // `<=` (otherwise `<`)
    std::string accumulatorName;             // empty: no accumulator
    std::uint32_t accumulatorBinding = 0;
    const Identifier* accumulatorRep = nullptr;
    std::string stringTargetName;            // empty: no string append site
    const Expr* siteReceiver = nullptr;      // shared accumulate-site receiver
    struct Invariant {
        std::string name;
        std::uint32_t binding = 0;
        const Identifier* rep = nullptr;     // a read node (gate text)
    };
    std::vector<Invariant> invariants;       // the bound binding is not listed
    struct AffineConstraint {
        std::int64_t counterCoeff = 0;
        std::int64_t constAbs = 0;
        // (invariant or bound binding, coefficient) pairs.
        std::vector<std::pair<std::uint32_t, std::int64_t>> invCoeffs;
    };
    std::vector<AffineConstraint> affineConstraints;
    std::unordered_set<std::uint32_t> appendNodes;
    // Accumulate assignment node -> snapshot site counter offset.
    std::unordered_map<std::uint32_t, std::int64_t> accumulateNodes;
    std::int64_t minSiteOffset = 0;
};

// The loop-local int64 promotion in force while its int64 loop body is being
// emitted (emit/control/assignment.cpp consults it for the whitelisted
// append/accumulate statements). `failed` is set by an intercept that could
// not spell its site; the control emission then discards the buffered int64
// loop and emits the ordinary double loop instead.
struct ActiveLoopInt64 {
    bool active = false;
    bool failed = false;
    std::uint32_t loopNode = 0;
    // Sema binding -> int64 alias (counter, bound, invariants, accumulator).
    std::unordered_map<std::uint32_t, std::string> aliases;
    std::unordered_set<std::uint32_t> appendNodes;
    std::unordered_map<std::uint32_t, std::int64_t> accumulateNodes;
    std::uint32_t counterBinding = 0;
    std::string counterAlias;
    std::uint32_t accumulatorBinding = 0;
    std::string accumulatorAlias;  // empty: no accumulator
    std::string snapshotData;  // accumulate receiver data pointer, if any
};

// Fail-closed loop-local int64 promotion analysis (support/int/int_mode.cpp).
// Exactly one of `forLoop` / `whileLoop` is non-null. Returns a plan only for
// the whitelisted body shapes (string append of one `String.fromCharCode`
// affine argument, or accumulator `+=` of one snapshot byte site); every
// other shape returns nullopt and the loop keeps its ordinary emission.
std::optional<LoopInt64Plan> analyzeLoopInt64Promotion(
    const SemaResult& sema,
    const std::unordered_map<std::uint32_t, double>& numericConsts,
    const ForStatement* forLoop, const WhileStatement* whileLoop,
    const std::function<std::optional<detail::Binding>(const std::string&)>&
        lookupBinding,
    const std::function<Type(const Expr&)>& effectiveTypeOf,
    const std::function<bool(const std::string&)>& hasValueBinding);

// Counted `for` string append or array push (emit/misc/push_reserve.cpp).
void emitCountedForReserveHint(Generator& g, const ForStatement& f,
                               std::string& out, int indent);

// The int64 fast-path state (D64): non-null exactly while a function's fast
// body is being attempted (`Generator::intMode_`). `failed` means the attempt
// cannot be proven exact and must be discarded, in which case the ordinary
// double body is the only lowering.
struct IntMode {
    bool failed = false;
    // Names read somewhere outside a `return` argument (int_reads.cpp);
    // `nullopt` when that walk could not see the whole body. A name absent here
    // is read only by `return`, so its bound check can be deferred from the
    // operation to that single observation point.
    std::optional<std::unordered_set<std::string>> readOutsideReturns;
    // Locals whose bound check is currently deferred: their value may sit
    // outside [-2^53, 2^53] until `arith::pass` re-checks it at a read.
    std::unordered_set<std::string> deferred;
    // Set while emitting a statement's own expression: the one position where
    // an assignment's value is discarded, so a raw store is allowed.
    bool stmtExpr = false;
    // Divisibility facts in force on the current straight-line branch path.
    // While `valid` is true, `name % mod == 0` was tested true and `name` has
    // not been written since, so `idiv(name, mod)` cannot hit its remainder
    // check. A write invalidates its facts in place (it never removes them) so
    // a branch exit can truncate by depth without shifting a live fact.
    struct DivisibleFact {
        std::string name;
        std::int64_t mod = 0;
        bool valid = true;
    };
    std::vector<DivisibleFact> divisible;
};

// One entry-body `number` binding proven to stay in a small integral range for
// its whole life (support/top_int64.cpp). Keyed by source name; `alias` is the
// fresh std::int64_t spelling the emitter uses and every read converts back
// with static_cast<double> (exact under the proof).
struct TopInt64Binding {
    std::string alias;
    std::uint32_t declNode = 0;  // the declarator this record was proven for
    std::int64_t start = 0;
    // R1: `while (c < N) { ...; c = c + K; }`, K > 0, N + K <= 2^53.
    bool counter = false;
    bool inclusive = false;      // the condition is `<=` (otherwise `<`)
    std::int64_t bound = 0;      // N
    std::int64_t step = 1;       // K
    std::uint32_t loopNode = 0;       // the while statement to rewrite
    std::uint32_t incrementNode = 0;  // its last statement (consumed by the for)
    // R2: `x = (x * mul) % mod`, x0 in [0, mod), mul > 0, mul * mod <= 2^53.
    std::int64_t mul = 0;
    std::int64_t mod = 0;
    std::uint32_t writeNode = 0;  // the one assignment
};

// One active breakable statement (loop or switch). `break` and `continue`
// lower to these labels; a JS label names one frame until its statement ends.
struct FlowFrame {
    bool isLoop = false;
    std::string breakLabel;
    std::string continueLabel;
};

// One active JS label attached to a statement. A labeled `continue` requires a
// loop frame (the label on a switch may only be broken out of).
struct LabelFrame {
    std::string name;
    bool isLoop = false;
    std::string breakLabel;
    std::string continueLabel;
};

// The state block of `Generator`; see the class comment in generator.h. The
// constructor captures the generator's fixed wiring (the sink, the sema side
// tables, the unit name and options); the remaining members initialize
// themselves (their historic default member initializers). All members keep
// their historic names (the class inherits the block privately and the emit
// units access it unchanged).
struct GeneratorState {
    GeneratorState(DiagnosticSink& sink, const SemaResult& sema,
                   const std::string& moduleName, bool lineMapping,
                   const CodegenOptions& options);
    struct ArraySnapshot {
        std::string data;
        std::string gate;
        std::uint32_t counterBinding = 0;
        std::int64_t minOffset = 0;
        std::int64_t maxOffset = 0;
        // True while emitting the gate-proven copy of a versioned loop
        // (emitWhile/emitFor): dispatch sites skip the per-site gate
        // ternary and read raw, because the enclosing branch already
        // established the gate.
        bool versioned = false;
        // Reverse-loop dual-counter form (emitWhile only): a second
        // counter (the descending bound) may index the same receiver
        // plainly over [minOffset2, maxOffset2]. Defaults keep every
        // non-reverse registration (e.g. emitFor) unchanged.
        bool hasSecondCounter = false;
        std::uint32_t counterBinding2 = 0;
        std::int64_t minOffset2 = 0;
        std::int64_t maxOffset2 = 0;
    };

    // One active string loop snapshot (emit/control/control.cpp): the raw
    // `char` data pointer of a std::string receiver taken before the loop,
    // keyed by root binding + member path. Mirrors ArraySnapshot; `gate` is
    // empty when the entry range is proven by the loop header itself.
    struct StringSnapshot {
        std::string data;
        std::string gate;
        std::uint32_t counterBinding = 0;
        std::int64_t minOffset = 0;
        std::int64_t maxOffset = 0;
        bool versioned = false;  // see ArraySnapshot::versioned
    };

    // DP rolling-rows plan (#30, escape_analysis.cpp `analyzeRollingRows`):
    // a flat `H x W` i64/numeric table whose only uses are a zero-push init
    // loop, classified reads/writes inside one outer/inner nest (rows
    // `outer` and `outer - 1` only), and post-reads of row
    // `outerBound - 1`. The init loop shrinks to `2 * W` pushes, so the
    // nest keeps only the current and previous rows: every classified
    // index `row * W + col` is rewritten to `((row & 1) * W + col)` through
    // the checked accessors on the shrunk buffer. Fail-closed: any use
    // the proof cannot classify rejects the whole plan.
    struct RollingPlan {
        std::uint32_t binding = 0;       // candidate declarator (sema binding)
        std::uint32_t wBinding = 0;      // the column-count const binding
        const Identifier* wId = nullptr;  // a W identifier node (text source)
        const Identifier* outerId = nullptr;  // outer counter identifier node
        std::uint32_t outerWhileNode = 0;
        std::uint32_t initWhileNode = 0;
        const Expr* initBoundExpr = nullptr;  // the `H * W` multiply node
        std::uint32_t initPushMemberNode = 0;
        std::uint32_t initPushCallNode = 0;
        std::int64_t outerBoundValue = 0;  // proven outer-bound value (>= 1)
        std::int64_t wValue = 0;           // proven W value (>= 1)
        // IndexExpr node ids classified inside the nest (reads + writes).
        std::unordered_set<std::uint32_t> nestIndexNodes;
        // Post-nest read IndexExpr node ids (row == outerBoundValue - 1).
        std::unordered_set<std::uint32_t> postReadNodes;
    };

protected:
    // DP rolling-rows plan pass (#30): runs from runUnit after
    // analyzeEscapeAllocations (code_generator.cpp) and fills
    // `rollingPlans_`. Defined in support/core/escape_analysis.cpp.
    void analyzeRollingRows(const Program& program);

    // The int64 fast-path state (D64); see `struct IntMode` above.
    std::unique_ptr<IntMode> intMode_;

    DiagnosticSink& sink_;
    const SemaResult& sema_;
    std::string moduleName_;
    std::string namesp_;
    CodegenOptions options_;  // worker import / worker-module mode

    bool consoleImported_ = false;
    // Module bindings stay namespace-scope globals when any function, class,
    // export or worker frame can name them (decideModuleScope proves the
    // no-frame-reference condition per unit; a function merely existing does
    // not force globals when no frame references the bindings). When false,
    // the entry function is the only reader and they become `main` locals
    // (with an int64 rewrite proof).
    bool moduleNeedsGlobals_ = false;
    // Per-binding demotion (decideModuleScope scan): declarator ids of
    // top-level bindings proven unreferenced by any frame, spelled as
    // `main` locals even in a unit that keeps other bindings global.
    // Empty = unit-wide behavior only. Populated by decideModuleScope.
    std::unordered_set<std::uint32_t> demotedModuleBindings_;
    bool lineMapping_ = false;     // --debug: emit `#line` into generated code
    bool consoleStderr_ = false;   // console.warn/.error used (stderr output)
    bool needsConsoleAbi_ = false; // console async/misc members -> family header
    bool needsEventLoop_ = false;  // async/timers: emit runEventLoop() in main
    bool needsArith_ = false;      // `%`/int64 lowering -> cp3/core/arith.hpp include
    bool suppressDiagnostics_ = false;  // an int64 attempt must not report
    bool needsMath_ = false;       // Math.* -> cp3/std/math.hpp include
    bool needsString_ = false;     // string methods -> cp3/std/string.hpp include
    bool needsNumber_ = false;     // Number methods/statics -> cp3/core/number.hpp
    bool needsPath_ = false;       // path.* -> cp3/std/path.hpp include
    bool needsOs_ = false;         // os.* -> cp3/std/os.hpp include
    bool needsJson_ = false;       // JSON.stringify/parse -> cp3/std/json.hpp include
bool needsJsonFile_ = false;   // JSON parseFile/stringifyToFile -> cp3/std/json_file.hpp
                             // (which pulls cp3/std/fs.hpp; the fs row loads the
                             // fs include tree)
    // The registered JSON record shapes (usage-based reification): per
    // interface name the C++ struct text, the generated builder body and the
    // declared field names, plus the sema shape label -> interface name. The
    // structs materialize into the decls section on first use only.
    std::unordered_map<std::string, std::string> jsonShapeStructs_;
    std::unordered_map<std::string, std::string> jsonShapeBuilders_;
    std::unordered_map<std::string, std::vector<std::string>> jsonShapeFields_;
    std::unordered_map<std::string, std::string> jsonShapeByLabel_;
    std::unordered_set<std::string> jsonShapeUsed_;
    std::string jsonShapeDecls_;
    // The unit's enums (collectEnums): the resolved model per declaration name,
    // the accumulated `enum class` decls text, and the sema object label ->
    // field names of every enum-carrying object literal that lowered to a
    // `std::tuple` (the field read is `std::get<i>`).
    std::unordered_map<std::string, detail::EnumCppInfo> enums_;
    std::string enumDecls_;
    std::unordered_map<std::string, std::vector<std::string>> enumObjectFields_;
    bool needsProcessArgs_ = false;  // argv reads need main(argc, argv)
    bool needsProcessOutput_ = false;  // synchronous stdout/stderr and exit
    bool readsRawStdin_ = false;
    bool needsStdinHistory_ = false;
    bool needsProcess_ = false;    // process.* -> cp3/std/process.hpp include
    bool needsEnv_ = false;        // { env } -> cp3/std/env.hpp include
    bool needsCrypto_ = false;     // crypto.* -> cp3/std/crypto.hpp include
    bool needsDate_ = false;       // std/date -> cp3/std/date.hpp include
    bool needsUrl_ = false;        // std/url -> cp3/std/url.hpp include
    bool needsTime_ = false;       // std/time -> cp3/std/time.hpp include
    bool needsHash_ = false;       // std/hash -> cp3/std/hash.hpp include

    bool needsText_ = false;       // std/text -> cp3/std/text.hpp include
    bool needsReadline_ = false;   // std/readline -> cp3/std/readline.hpp
    bool needswebserverSettings_ = false;
    bool needswebserverRequest_ = false;
    bool needsDns_ = false;
    bool needsTcp_ = false;
    bool needsUdp_ = false;
    bool needsTls_ = false;
    bool needsRegex_ = false;      // regex literals -> cp3/core/regex.hpp include
    bool needsNetwork_ = false;    // std/network -> cp3/std/network.hpp include
    // D79: this unit opted into `createServer({ threads })`. Namespace-scope
    // module bindings become `thread_local`, and their runtime initializers are
    // replayed on every loop thread through `cp3_init_module_state()`.
    bool scaleMode_ = false;
    bool workerProgramModule_ = false;
    std::string workerModuleGlobals_;
    std::string workerStaticBlockInits_;
    std::vector<std::string> moduleInitLines_;
    bool needsFs_ = false;         // std/fs -> cp3/std/fs.hpp include
    bool needsIo_ = false;         // std/io -> cp3/std/io.hpp include
    bool needsArraySort_ = false;
    bool needsArrayParallelSort_ = false;
    bool needsTypedArray_ = false; // the family -> cp3/typed_array.hpp include
    bool needsCollections_ = false;  // std/collections -> cp3/std/collections.hpp
    bool needsBuffer_ = false;       // std/buffer -> cp3/std/buffer.hpp include
    bool needsTuple_ = false;        // tuple value (enum object / generic tuple) -> <tuple>
    bool needsEventEmitter_ = false;  // EventEmitter/Listener -> cp3/async/emitter.hpp
    bool needsBitwise_ = false;       // bitwise/shift ops -> cp3/core/bitwise.hpp
    bool needsUnion_ = false;         // primitive unions -> cp3/core/union.hpp
    bool needsObject_ = false;        // object value shapes -> the object helper block
    bool needsRef_ = false;           // classes/objects -> cp3/core/value.hpp include
    bool needsParallel_ = false;      // parallel.* -> cp3/parallel/parallel.hpp
    bool needsWorker_ = false;        // new Worker(...) -> cp3/parallel/worker.hpp
    bool needsSharedResource_ = false;  // SharedResource<T> -> cp3/parallel/shared_resource.hpp
    bool needsSharedMemory_ = false;  // cp3/parallel/shared_array.hpp
    bool needsMessaging_ = false;  // cp3/parallel/message_value.hpp
    // The local names this unit imports as `SharedResource` from
    // "std/concurrency" (exact or aliased), collected in runUnit: the
    // constructor recognition keys on them (sema mirrors via importedName).
    std::unordered_set<std::string> sharedResourceCtorNames_;
    bool workerModule_ = false;       // this unit IS the worker module
    // The entry unit's resolved worker sites, keyed by the `NewExpr` node id:
    // the file sites from `options.workers` plus the inline sites the pre-scan
    // synthesizes (src/emit/worker.cpp). `inlineWorkerOrder_` keeps the inline
    // entry functions' emission order deterministic.
    std::unordered_map<std::uint32_t, WorkerSite> workerSites_;
    // Protocol reply sites proven pending by the flow pass for this unit.
    std::unordered_set<std::uint32_t> safeWorkerReplies_;
    std::vector<std::uint32_t> inlineWorkerOrder_;
    // The inline form's entry arrow per site (needed to emit its function).
    std::unordered_map<std::uint32_t, const ArrowFunction*> inlineWorkerArrows_;
    bool topLevelAwait_ = false;   // an `await` appeared at top level
    bool inAsyncBody_ = false;     // current function body lowers to a coroutine
    int nestingDepth_ = 0;         // function + arrow nesting (0 == top level)
    int uniqueCounter_ = 0;        // fresh names for generated scaffolding
    std::string currentReturn_ = "int";
    // The cp3 type of the value the enclosing function/lambda returns, and the
    // type the context expects of the next expression (a binding annotation, a
    // call argument, an object field, a return type). Contextual typing fixes
    // an otherwise untyped arrow's parameters and return value.
    std::optional<Type> currentReturnType_;
    std::optional<Type> expected_;
    // The closure-capture analysis (support/captures.cpp): the shared cells of
    // every frame, and the arrow each `let f = (...) => ...` binding names.
    detail::CaptureInfo captures_;
    std::uint32_t currentFrameId_ = 0;  // Program / function / arrow being emitted
    bool currentReturnTuple_ = false;  // current function returns a std::tuple
    // Structs reifying object-literal arguments to generic functions
    // (support/generic.cpp), prepended to the decls section.
    std::string genericDecls_;

    std::vector<std::unordered_map<std::string, detail::Binding>> env_;
    // The spec 15 object surface: forward declarations (classFwdDecls_), structs
    // and `cp3_ts` overloads (classDecls_, objectDecls_), and out-of-line
    // method definitions (classDefs_).
    std::string classFwdDecls_;
    std::string classDecls_;
    std::string classDefs_;
    std::string objectDecls_;
    std::unordered_set<std::uint32_t> modelEmitted_;
    // Module-scope value names: globals emit at namespace scope and are not in
    // `env_`, so a lowering that must tell a value binding from a type name
    // (a class used as a static receiver) consults this set too.
    std::unordered_set<std::string> moduleValues_;
    // The class whose method/constructor body is currently emitting; `super`
    // lowers against its base (spec 15, D22).
    std::vector<const detail::ClassModel*> classStack_;
    std::size_t thisUses_ = 0;
    // Codegen type hints for the std/network field reads; the open marker
    // hides their type in sema, so networkFieldType checks these.
    std::unordered_map<std::uint32_t, Type> exprTypeHints_;
    // Whole-program imports (emit/program.cpp): local spelling -> linked name.
    std::unordered_map<std::string, detail::LinkedName> linkedNames_;
    // Native bindings keyed by import declaration, with their generated includes.
    std::unordered_map<std::uint32_t, const NativeModule*> nativeAliases_;
    std::vector<std::string> nativeHeaders_;
    // Whole-program build: module-link export forms carry no C++ of their own.
    bool programMode_ = false;
    // The source file this unit was compiled from, when the unit's AST is the
    // one being generated. In whole-program mode the class registry is shared
    // across units (deps emit first); `emitAllClasses` uses this to emit only
    // the classes declared in THIS unit's file instead of re-emitting every
    // imported class's struct into each unit.
    const SourceFile* unitSourceFile_ = nullptr;
    // The current unit's program (set in runUnit): consulted by the
    // exact-reduction snapshot proof, which needs whole-unit fill facts.
    const Program* currentProgram_ = nullptr;
    std::unordered_set<std::string> functions_;
    // Local names introduced by imports. A builtin rewrite must not fire when
    // one of these shadows the builtin (e.g. `import { sleep } from "./lib"`).
    std::unordered_set<std::string> importBindings_;
    std::unordered_map<std::string, const FunctionDeclaration*> functionDecls_;
    // Entry-body int64 locals: the proven records (by source name), the
    // statements the rewrite consumes, and node-id lookups for the loop and the
    // recurrence assignment.
    std::unordered_map<std::string, TopInt64Binding> topInt64Bindings_;
    std::unordered_set<std::uint32_t> int64SkipStmts_;
    std::unordered_map<std::uint32_t, const TopInt64Binding*> int64Loops_;
    std::unordered_map<std::uint32_t, const TopInt64Binding*> int64Writes_;
    // Counted-loop condition proofs (support/int/loop_proof): node ids whose
    // `checked::add`/`checked::sub` is dead - the `AssignmentExpr` of a proven
    // `x += 1`, the inner `BinaryExpr` of a proven `x = x + 1`, or the
    // `UpdateExpr` of a proven `x++`. Recorded at loop emission in
    // emit/control/control.cpp; consulted by emit/control/assignment.cpp and
    // emit/expr/expr.cpp, which then emit the plain operator.
    std::unordered_set<std::uint32_t> loopProvenNoOverflow_;
    // Declaration ids of every `ref` parameter in the unit (both the
    // `Parameter` node id and its identifier node id), from
    // `detail::collectRefParamBindings`. Populated once per unit by the
    // runUnit hookup in code_generator.cpp, which also raises
    // `refParamBindingsPopulated_`; until then the loop-proof scan stays
    // silent and every checked add/sub is kept (fail-closed).
    std::unordered_set<std::uint32_t> refParamBindings_;
    // Declaration ids of every parameter in the unit (both node ids per
    // parameter), from `detail::collectParamBindings`. The loop-proof scan
    // rejects parameter counters in v1 (params are not cellified, so a
    // closure-captured parameter counter could be written between the head
    // test and the step). Populated with `refParamBindings_` in runUnit.
    std::unordered_set<std::uint32_t> paramBindings_;
    bool refParamBindingsPopulated_ = false;
    // Compile-time numeric module consts, keyed by sema's declaration binding.
    // Used by value-preserving lowering such as constant-divisor remainder.
    std::unordered_map<std::uint32_t, double> numericConstBindings_;
    // Top-level `const` string bindings whose initializer is a compile-time
    // ASCII string literal (CodeGenerator::collectNumericConstants): feeds
    // the `append(charAt(CONST, i))` byte-append transform in
    // std/string/codegen.cpp (byte index == code-point index needs ASCII).
    std::unordered_map<std::uint32_t, std::string> constStringLiterals_;
    // Immutable module strings with ASCII content, including repeats whose
    // expanded value is unavailable at compile time.
    std::unordered_set<std::uint32_t> asciiStringBindings_;
    const BinaryExpr* streamedPipelineRange_ = nullptr;
    std::unordered_set<std::string> asyncFunctions_;   // `async function` names
    std::vector<std::string> thrownBindings_;          // active `catch (e)` names
    std::vector<FlowFrame> flowStack_;   // innermost breakable statement last
    std::vector<LabelFrame> labelStack_;  // active JS labels (loops + blocks)
    // Declarators whose array index read — or field read rooted at a
    // tracked binding — is a proven-safe const reference
    // (support/core/array_refs.cpp; the field lane shares this set).
    std::unordered_set<std::uint32_t> arrayRefDecls_;
    // Declarators whose slice/substring result is proven to observe an
    // owner string that no code in the unit can mutate while the view is
    // alive, spelled `const std::string_view` (support/core/string_refs.cpp).
    std::unordered_set<std::uint32_t> stringRefDecls_;
    // Declarators proven private byte-valued arrays (support/core/
    // narrow_arrays.cpp): the cp3 type is `i64[]`/`number[]` but the
    // storage spells `Array<std::uint8_t>`, with checked narrowing on
    // every store and widening on every read.
    std::unordered_set<std::uint32_t> narrowU8ArrayDecls_;
    // Local class allocations proven not to escape their declaration frame.
    // Those sites lower to an automatic object plus a raw local pointer.
    std::unordered_set<std::uint32_t> stackAllocDecls_;
    // Same-frame aliases of stack objects proven not to escape. The alias is
    // a borrowed raw pointer, so copying it cannot touch a reference count.
    std::unordered_set<std::uint32_t> stackAliasDecls_;
    // Interprocedural fresh-return lane (escape_analysis.cpp Pass B): top-level
    // functions proven to return a fresh plain class value (never a handle),
    // keyed by FunctionDeclaration node id. Their signature spells the plain
    // model type instead of the counted handle (decl.cpp).
    std::unordered_set<std::uint32_t> freshReturnFunctions_;
    // R1 declarators of committed fresh-return functions: stack locals whose
    // bare-identifier return copies the object out (`return *x;`, stmt.cpp).
    // Also inserted in stackAllocDecls_ while admitted.
    std::unordered_set<std::uint32_t> freshResultDecls_;
    // R2 direct `new C(...)` return expressions of committed functions,
    // spelled by value at the return site (stmt.cpp).
    std::unordered_set<std::uint32_t> freshDirectReturnExprs_;
    // S1 declarators initialized directly by a committed fresh-return call:
    // `auto tmp = f(...); auto* const x = &tmp;` (stmt.cpp). Also inserted
    // into stackAllocDecls_ so the pointer-receiver dispatches apply.
    std::unordered_set<std::uint32_t> freshCallDecls_;
    // Arrays whose class elements are provably observed only through scalar
    // fields can store values instead of owning Ref<T> handles.
    std::unordered_set<std::uint32_t> stackValueArrayDecls_;
    // Read-only index bindings snapshot a class value, so subsequent pushes
    // cannot invalidate the binding by growing the array.
    std::unordered_set<std::uint32_t> valueArrayIndexBindings_;
    std::unordered_map<std::uint32_t, std::string> interfaceValueArrayTypes_;
    struct ScalarArrayField {
        std::string name;
        Type type;
    };
    std::unordered_map<std::uint32_t, ScalarArrayField> scalarArrayFields_;
    // Function parameters proven to be used only through read-only field
    // getters. These can be lowered as non-owning C++ references.
    std::unordered_set<std::uint32_t> nonOwningParamDecls_;
    // Subset of nonOwningParamDecls_ whose body may return the parameter
    // itself: spelled `const Handle&` (not `T&`) so the identity return
    // copy-constructs an owning handle (escape_analysis.cpp).
    std::unordered_set<std::uint32_t> identityBorrowParamDecls_;
    // Function parameters proven callable only through inline arrows at
    // every call site (or admitted forwarding): spelled as template
    // parameters so the closures instantiate concretely and inline
    // (decl.cpp monomorphization). Keyed by host binding id; the
    // program stamp guards cross-unit staleness.
    std::unordered_map<std::uint32_t, std::unordered_set<std::uint32_t>>
        monoCallbackParams_;
    const Program* monoCallbackProgram_ = nullptr;
    // Declarators/parameters proven to have exactly one use, a transfer into
    // a call argument in their declaring frame, with no later, captured,
    // loop, alternate-path, or exceptional-path use (escape_analysis.cpp).
    // Moving the handle at that transfer cancels the retain/release pair a
    // copy would emit; recorded for emit consumers.
    std::unordered_set<std::uint32_t> lastUseMoveDecls_;
    struct FastDataViewRead {
        std::uint32_t loopNode = 0;
        std::string receiver;
        const Expr* offset = nullptr;
        std::size_t width = 0;
        bool float64 = false;
    };
    struct FastDataViewLoop {
        std::string receiver;
        const Expr* bound = nullptr;
        std::size_t width = 0;
        bool exactReduction = false;
    };
    struct FastTypedArrayWrite {
        std::uint32_t receiverBinding = 0;
        std::string receiver;
        const Expr* index = nullptr;
        std::size_t width = 0;
        std::string tag;
    };
    struct FastTypedArrayLoop {
        const Expr* bound = nullptr;
        std::vector<FastTypedArrayWrite> writes;
    };
    std::unordered_map<std::uint32_t, FastDataViewRead> fastDataViewReads_;
    std::unordered_map<std::uint32_t, FastDataViewLoop> fastDataViewLoops_;
    std::unordered_map<std::uint32_t, FastTypedArrayLoop> fastTypedArrayLoops_;
    std::unordered_map<std::uint32_t, FastTypedArrayWrite>
        fastTypedArrayWriteSites_;
    std::unordered_map<std::uint32_t, std::string> activeFastTypedArrays_;
    std::unordered_map<std::string, std::string> activeFastDataViews_;
    // One active regular-array loop snapshot (emit/control/control.cpp):
    // keyed by the receiver's sema binding, mirroring activeFastTypedArrays_.
    // `data` is the generated raw element pointer taken before the loop;
    // `gate` is empty when the counter start is proven non-negative integral
    // (for-init literal), else the pre-loop flag that re-checks it at runtime
    // (while loops, whose start control.cpp cannot see). Only index sites
    // whose affine offset from the counter binding lies in
    // [minOffset, maxOffset] may use the pointer (typed-arrays
    // codegen_methods.cpp); every other site keeps the checked accessors.
    std::unordered_map<std::uint32_t, ArraySnapshot> activeArraySnapshots_;
    // String-receiver loop snapshots (emit/control/control.cpp), keyed by
    // root sema binding + member path; dispatched in src/std/string/codegen.cpp
    // (`charCodeAt`) and the typed-arrays `byteAt` bracket arm.
    std::unordered_map<std::string, StringSnapshot> activeStringSnapshots_;
    // Loop-local int64 promotion (support/int/int_mode.cpp analysis,
    // emit/control/control.cpp emission): the plan in force while an int64
    // loop body is emitted, and the recursion guard that keeps the double
    // fallback emission from re-planning the same loop.
    ActiveLoopInt64 activeLoopInt64_;
    int loopInt64Suppress_ = 0;
    // DP rolling-rows plans by candidate binding (analyzeRollingRows);
    // `activeRollingPlans_` is the save/restore stack emitWhile pushes
    // while emitting a proven outer nest (mirrors activeArraySnapshots_),
    // and `rollingShrunkBindings_` records the bindings whose init loop
    // was actually emitted shrunk (post-read rewriting keys off it, so a
    // nest whose init loop took an unshrunk path can never rewrite).
    std::unordered_map<std::uint32_t, RollingPlan> rollingPlans_;
    std::vector<const RollingPlan*> activeRollingPlans_;
    std::unordered_set<std::uint32_t> rollingShrunkBindings_;
    // Promise-executor parameter names currently being emitted (stack;
    // emitPromiseNew in emit/async/async.cpp pushes one set per executor).
    // An executor runs synchronously once, so its resolve/reject
    // parameters die when it returns; a nested arrow capturing one by
    // reference (`[&]`) would dangle once stored/invoked later (the
    // classic `signal.addEventListener(() => reject(...))` shape).
    // emitArrow forces by-value capture for arrows naming one of these
    // (copies of the resolve/reject wrappers own the promise state).
    std::vector<std::unordered_set<std::string>> executorParamNameScopes_;
    std::unordered_set<std::uint32_t> reported_;
};

}  // namespace cp3
