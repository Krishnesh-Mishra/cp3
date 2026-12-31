// =============================================================================
// src/codegen/src/detail/generator.h - PRIVATE declaration of the codegen
// emitter.
//
// Declares `Generator`, the class that owns all codegen state and lowers one
// checked `Program` to a C++20 `.hpp`/`.cpp` pair. The frozen public boundary
// (`CodeGenerator`, `GeneratedModule`, `generate(...)`) stays in `cp3/codegen.hpp`;
// `CodeGenerator::generate` is a thin shell that builds a `Generator` and runs it.
//
// Method definitions are grouped by concern across the module's translation
// units (STYLE.md §8):
//
//   code_generator.cpp     entry (generate), module namespace, synthesized main()
//   support/mangle.cpp     identifier/namespace mangling (free helpers)
//   support/cpp_writer.cpp indentation buffer + low-level literal/string helpers
//   support/type_map.cpp   cp3 type -> C++ type mapping + type resolution
//   support/value_shapes.cpp  primitive unions + object value shapes
//   support/helper_blocks.cpp the generated-code helper blocks (new families)
//   support/int_mode.cpp   the guarded int64 fast path + `%` lowering
//   support/int_reads.cpp  the read-only-inside-return analysis for int mode
//   emit/expr.cpp          expression lowering (operators, literals, tsCall/cond)
//   emit/objects.cpp       object value shapes: member reads + literal values
//   emit/assignment.cpp    assignment lowering (compounds, bitwise, logical)
//   emit/call.cpp          call lowering (dispatch only, D72)
//   emit/async.cpp         await / arrow functions / timers / Promise.*
//   emit/stmt.cpp          statement lowering
//   emit/decl.cpp          forward decls, function definitions, declarations
//   emit/enum.cpp          enum declarations, member access, same-enum switch
//                          (spec 04)
//   src/language/typed-arrays/codegen.cpp  the JS-compat typed-array family (D69)
//   emit/std/common.cpp               ambient std surface: shared helpers +
//                                     dispatch
//   src/std/<family>/codegen.cpp      Math / path / os / process / JSON /
//                                     string / console lowering
//
// This header is implementation detail: it lives under
// `src/codegen/src/detail/` and is never included by another module
// (STYLE.md §3).
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"
#include "cp3/codegen.hpp"
#include "cp3/codegen_program.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "detail/class/class_model.h"
#include "detail/generator/fragment_cache.hpp"
#include "detail/int/enums.h"
#include "detail/generator/generator_state.h"
#include "detail/expr/listener.h"
#include "detail/generator/type_map.h"
#include "detail/worker/worker.h"

namespace cp3 {

// The narrowed receiver payload for a model-based member read/call: the
// use-site (possibly narrowed) type, the receiver text with any optional
// deref unwrap already applied, and the flags the read/call paths need.
struct NarrowedModelReceiver {
    Type rt;                    // use-site type
    std::string recv;           // receiver text with any optional unwrap applied
    bool unwrap = false;
    bool nonOwningReceiver = false;
};

class Generator;

// The regular-array method surface (src/language/arrays/codegen_methods.cpp): push/
// pop, the callback set, searching, slicing, the in-place mutators, a
// `for...of` and its `for await` form; a friend of Generator, defined in that
// unit.
namespace detail {
struct ArrayEmitter {
    static std::string methodCall(Generator& g, const CallExpr& c,
                                  const MemberExpr& m);
    static std::string callbackText(Generator& g, const CallExpr& c,
                                    const MemberExpr& m, const CppInfo& ec,
                                    const std::string& recvText);
    static void forOf(Generator& g, const ForOfStatement& f,
                      const std::string& jsLabel, std::string& out, int indent);
    // The `for...of` source: the C++ type of one element (its cp3 type is
    // `ec.type`), and whether the source is a string (its code points)
    // rather than an array. False when the source is not one cp3 can walk.
    static bool forOfSource(Generator& g, const ForOfStatement& f, CppInfo& ec,
                             bool& isString);
    // The assignment the loop makes to a target that is not a binding (a
    // member field or an array element).
    static std::string forOfTargetAssign(Generator& g, const Node& target,
                                         const std::string& item);

    static void forAwait(Generator& g, const ForOfStatement& f,
                         const std::string& jsLabel, std::string& out,
                         int indent);
    // The shared `for...of` lowering; `awaitValues` is the `for await` form.
    static void forOfImpl(Generator& g, const ForOfStatement& f,
                          const std::string& jsLabel, std::string& out,
                          int indent, bool awaitValues);
};
struct ProgramAssembly;  // detail/program_assembly.h (emit/program.cpp)
// The identifier a parameter binds directly, unwrapping a trailing `...rest`
// (emit/patterns.cpp); nullptr for a destructuring pattern.
const Identifier* parameterIdentifier(const Parameter& p);
struct CallBuilder;
struct PatternEmitter;
struct ModuleVarEmitter;
struct AssignEmitter;
struct PushReserveEmitter;  // emit/push_reserve.cpp
// Exact f64 array-reduction proof for snapshot loops
// (support/core/escape_analysis.cpp): proves every write to the receiver
// binding in the unit is integer-valued with |v| <= elementBoundOut, so a
// `maxTrips`-bounded accumulation is exact in f64 under reassociation.
bool proveExactF64ArrayReduction(const Program& program, const SemaResult& sema,
                                 std::uint32_t receiverBinding,
                                 std::int64_t maxTrips,
                                 double& elementBoundOut);
}  // namespace detail

// One destructuring source: the C++ text of the value being unpacked, its cp3
// type and whether the pattern's bindings are `const`.
struct PatternSource {
    std::string text;
    Type type;
    bool isConst = false;
};

// The spec 15 models are referenced by value in the private method signatures.
using detail::ClassMemberModel;
using detail::ClassModel;
using detail::ObjectModel;

// The codegen implementation. One instance per `CodeGenerator::generate` call;
// it owns the declaration-type environment, the set of functions declared in the
// unit, and the diagnostic dedup set (the state block inherited from
// `GeneratorState`, detail/generator_state.h).
class Generator : private GeneratorState {
public:
    Generator(DiagnosticSink& sink, const SemaResult& sema,
              const std::string& moduleName, bool lineDirectives = false,
              const CodegenOptions& options = CodegenOptions{});

    // Top-level orchestration: collect names, emit every statement, assemble.
    GeneratedModule run(const Program& program);

    // The whole-program entry and its per-unit emission (emit/program.cpp).
    GeneratedModule runProgram(const ModuleGraph& graph,
                               const std::vector<CheckedModuleUnit>& units);
    GeneratedProgramModules runProgramModules(
        const ModuleGraph& graph, const std::vector<CheckedModuleUnit>& units);

private:
    // The assembly both pipelines share (link + virtual set + per-unit texts).
    detail::ProgramAssembly buildAssembly(
        const ModuleGraph& graph, const std::vector<CheckedModuleUnit>& units);
    void runUnit(const Program& program, std::string& decls, std::string& defs,
                 std::string& mainBody, std::string& globals);
    // A reused fragment contributes no emit walk; its top-level declarations
    // still have to be spellable by the units emitted after it (the shared
    // registry is what every unit's `classify` reads). Registers exactly
    // those names, under the reused unit's own namespace.
    void registerFragmentUnitModels(const CompilationUnit& unit);
    void emitProgramUnit(const detail::ProgramLink& link,
                         const CompilationUnit& unit,
                         detail::ProgramAssembly& assembly,
                         const std::unordered_set<std::string>* virtualSet);
    // The program-wide override analysis (support/class/virtual_set.cpp): the
    // `<className>::<methodName>` pairs that lower as C++ `virtual` members.
    // Non-owning; null when the program has no classes. Set by the entry
    // points (run/runProgram/runWorkerModule) before any unit is emitted.
    const std::unordered_set<std::string>* virtualMethodSet_ = nullptr;
    // v0.2.5 Phase 2 incremental reuse (plural dev/incremental builds only):
    // set by buildAssembly when CP3_INCREMENTAL_FRAGMENTS points at the
    // CLI-validated cache; the splice path consumes verified records and
    // records freshly emitted fragments for the cache rewrite.
    const detail::FragmentCache* fragmentCache_ = nullptr;
    std::string fragmentCachePath_;
    std::vector<detail::FragmentRecord> fragmentOut_;

private:
    friend struct detail::ArrayEmitter;  // src/language/arrays/codegen_methods.cpp
    friend struct detail::PatternEmitter;  // emit/destructure.cpp
    friend struct detail::ModuleVarEmitter;  // emit/module_var.cpp
    friend struct detail::AssignEmitter;  // emit/assignment.cpp
    friend struct detail::PushReserveEmitter;  // emit/push_reserve.cpp
    friend struct detail::ListenerBuilder;  // detail/listener.h (emit/call.cpp)
    // --- diagnostics (code_generator.cpp) ------------------------------------
    // A hard type error at a use site: the form is known and known to be
    // wrong (an element type with no spelling, an element type that cannot
    // be inferred), so the diagnostic says why.
    void reportTypeError(const Node& node, const std::string& message);
    // A codegen-stage diagnostic with its own code: the construct is a program
    // error (a member outside a documented surface, a value no C++ spelling can
    // carry).
    void reportCodegenError(const Node& node, const std::string& code,
                             const std::string& message);
    // A real compile error: the construct has no lowering at all, so the
    // program must not compile. Same dedup and int-path bail as the other
    // codegen diagnostics.
    void reportUnsupported(const Node& node, const char* code,
                           const std::string& message);

    // --- source mapping (support/line_map.cpp) --------------------------------
    // `#line <line> "<source>"` for `node` (DWARF/gdb); no-op without mapping.
    void emitLineDirective(const Node& node, std::string& out);
    // Pin each physical line of a raw structural chunk (int64 prologue).
    void emitMappedRaw(const Node& node, const std::string& raw, std::string& out);

    // --- user classes / interfaces / object shapes (emit/class_decl.cpp) ------
    // Models keyed as sema keys them; structs/methods land in the decl/def text.
    void collectModels(const Program& program);
    void collectClassNames(const Stmt& s);
    void collectInterfaces(const Program& program);
    void registerInterface(const InterfaceDeclaration& i);
    void collectBodyModels(const Stmt& s);
    void collectClassMemberModels(ClassModel& cm);
    void collectClassMethodModel(ClassModel& cm, const MethodDeclaration& md);
    void collectClassAccessorModel(ClassModel& cm, const ClassMember& mp);
    void emitTopLevelClass(const ClassDeclaration& c);
    void emitAllClasses();
    // Whole-program builds share the class registry; a class declared in
    // another unit's source file must not be (re-)emitted by this one.
    bool classOwnedByThisUnit(const detail::ClassModel& cm) const;
    void emitLocalClass(const ClassDeclaration& c, std::string& out, int indent);
    void emitClassStruct(const ClassModel& cm, std::string& out, int indent,
                         std::string* defs);
    void emitClassMember(const ClassModel& cm, const ClassMemberModel& m,
                         std::string& out, int indent, std::string* defs);
    // The statements of a `static { ... }` block, emitted as the body of a
    // generated function (shared by the class-member anchor and the
    // namespace-scope anchor used for non-generic classes).
    std::string staticBlockBodyText(const ClassModel& cm, const StaticBlock& sb,
                                    int bodyIndent);
    void emitClassMethodMember(const ClassModel& cm, const ClassMemberModel& m,
                                std::string& out, int indent, std::string* defs);
    void emitClassAccessorMember(const ClassModel& cm,
                                 const ClassMemberModel& m, std::string& out,
                                 int indent, std::string* defs);
    std::string memberFieldText(const ClassMemberModel& m);
    Type memberStorageType(const ClassMemberModel& m) const;
    std::string methodReturnType(const MethodDeclaration& md,
                                 const ClassModel* cm = nullptr,
                                 const std::vector<std::string>& methodTypeParams = {});
    std::string methodParamText(const Parameter& p,
                                const ClassModel* cm = nullptr,
                                const std::vector<std::string>& methodTypeParams = {});
    std::string accessorReturnType(const AccessorDeclaration& ad,
                                   const ClassModel* cm = nullptr);
    std::string accessorBodyText(const AccessorDeclaration& ad,
                                 const ClassModel& cm, int indent);
    std::string methodBodyText(const MethodDeclaration& md, const ClassModel& cm,
                               int indent,
                               const std::vector<std::string>& methodTypeParams = {});
    std::string ctorBodyText(const ConstructorDeclaration& cd,
                             const ClassModel& cm, int indent);
    // The C++ base-constructor initializer (` : Base(args)`) for a derived
    // constructor whose body calls `super(...)`; "" when there is none.
    std::string ctorBaseInitText(const ConstructorDeclaration& cd,
                                 const ClassModel& cm);
    detail::WeakPointee weakPointee(const Type& fieldType);

    // --- model expressions + initializers (emit/class_expr.cpp) ---------------
    std::string emitModelNew(const NewExpr& n, bool byValue = false);
    // The built-in Error constructors. `new Error(...)` and the callable
    // `Error(...)` share this lowering: plain arguments plus an options object
    // whose `cause` becomes the runtime constructor's second/third argument.
    std::string emitErrorCtor(const ExprList& args, const ClassModel& cm,
                              const SourceSpan& span);
    std::string emitErrorCall(const CallExpr& c, const ClassModel& cm);
    std::string emitModelMember(const MemberExpr& m);
    // The narrowed receiver machinery for a model-based member read/call:
    // computes the use-site type, the receiver text (occurrence of `(*(x))` or
    // `((x).value())` for optional storage), and whether a deref unwrap is
    // required. Returns nullopt when the declared shape is optional/nullable
    // but the use site has no narrowing to lean on.
    std::optional<NarrowedModelReceiver> narrowedModelReceiver(
        const MemberExpr& m);
    // A member read (`x.y`) whose use-site narrowed type is a primitive or
    // enum shape while the storage type is nullable/union (`optional<T>`,
    // `Maybe<T>`, or an all-distinct-member std::variant family): spell the
    // through-value form instead of the raw slot. Falls back to the storage
    // text unchanged for anything else.
    std::string narrowedMemberStorageRead(const std::string& storageText,
                                          const Type& storageType,
                                          const Type& narrowedType);
    std::string emitModelCall(const CallExpr& c, const MemberExpr& m);
    std::string emitModelAssign(const AssignmentExpr& a, const MemberExpr& m);
    std::string emitSuperMemberAssign(const AssignmentExpr& a,
                                      const MemberExpr& m,
                                      const ClassModel& derived);
    std::string emitModelObjectLiteral(const ObjectLiteral& lit);
    std::string modelInitText(const VariableDeclarator& d, const Type& declared);
    std::string objectInitText(const ObjectModel& om, const ObjectLiteral& lit);
    std::string classLiteralInit(const ClassModel& cm, const ObjectLiteral& lit);
    // `new C(...args)`: the spread array's elements are the constructor's
    // arguments.
    std::string newSpreadText(const ClassModel& cm, const std::string& self,
                               const ExprList& arguments, std::size_t spreadAt);
    std::string detachedMethodLambda(
        const ClassModel& cm, const ClassMemberModel& m, const std::string& recv);
    std::string objectFieldDefaultText(const Type& t);
    // One field store (weak/optional/compound); "" when the caller must report.
    std::string storeText(const ClassMemberModel& m, const std::string& lvalue,
                          const AssignmentExpr& a, const std::string& value);

    // --- declarations (emit_decl.cpp) ----------------------------------------
    void collectDeclaredNames(const Stmt& s);
    void emitTopLevel(const Stmt& s, std::string& decls, std::string& defs, std::string& mainBody);
    void emitTopLevelStatements(const Program& program, std::string& decls,
                                std::string& defs, std::string& mainBody);
    void emitExport(const ExportDeclaration& ed, std::string& decls,
                    std::string& defs, std::string& mainBody);
    void addFunction(const FunctionDeclaration& fd, std::string& decls, std::string& defs);
    std::string plainBody(const FunctionDeclaration& fd, const std::string& ret);
    void emitModuleVar(const VariableDeclaration& vd, std::string& decls,
                       std::string& mainBody);
    // A module-variable type with no C++ spelling reports a type error.
    void reportModuleVarType(const VariableDeclarator& d);
    void emitModuleVarNoInit(const detail::CppInfo& ci, const std::string& name,
                             const std::string& cv, std::string& decls);
    std::optional<Type> parameterType(const Parameter& p,
                                      const FunctionDeclaration& fd,
                                      std::size_t index) const;
    // The C++ spelling of a parameter's own type ("" when it has none: an
    // untyped parameter is spelled as a template parameter instead).
    std::string parameterCppType(const Parameter& p,
                                 const FunctionDeclaration& fd,
                                 std::size_t index);
    // The template parameter carrying an untyped parameter's type.
    std::string untypedParamTemplate(std::size_t index) const;
    std::string parameterText(const Parameter& p, const FunctionDeclaration& fd,
                              std::size_t index, bool includeDefault);
    std::string functionReturnType(const FunctionDeclaration& fd);
    // The cp3 type of the value a function returns (annotation, sema, then the
    // first `return`): it fixes `expected_` and the literal shape.
    std::optional<Type> returnValueType(const FunctionDeclaration& fd) const;
    Type asyncValueType(const FunctionDeclaration& fd) const;
Type asyncValueType(const MethodDeclaration& md) const;
    const Expr* firstReturnedExpr(const Stmt& s) const;

    // --- declaration-type environment + type resolution (type_resolve.cpp) ---
    void pushScope();
    void popScope();
    // `cell`: shared `Cell<T>`; `global`: module-scope (reference via moduleRef).
    void declare(const std::string& name, const std::optional<Type>& type,
                 bool cell = false, bool global = false);
    std::optional<detail::Binding> lookup(const std::string& name) const;
    // The C++ spelling of a module-scope entity, qualified with its namespace.
    std::string moduleRef(const std::string& name) const;
    void emitModuleGlobal(std::string& decls, const std::string& binding,
                          const std::string& init = "{}", int indent = 1);
    // True for a value binding; false for a class/interface name.
    bool hasValueBinding(const std::string& name) const;
    std::optional<Type> bindingType(const VariableDeclarator& d) const;
    std::optional<Type> resolvedBindingType(const VariableDeclarator& d) const;
    // The storage shape of an unannotated `let x = a.b ...` initializer: the
    // member's declared type (`Node | undefined`), not the engaged narrowed
    // view sema records at the read. std::nullopt when the initializer is
    // not a member read with nullable storage.
    std::optional<Type> memberStorageShape(const VariableDeclarator& d) const;
    // An annotation -> Type, with enum-named Class parts rewritten to Enum.
    std::optional<Type> typeOfNode(const TypeNode& tn) const;
    void rewriteEnumTypes(Type& t) const;
    Type effectiveType(const Expr& e) const;
    // The value of a temporary `Promise.resolve(v)` over a non-promise, or
    // nullptr when the awaited expression is not that shape.
    const Expr* temporaryResolveValue(const Expr* argument) const;
    Type memberReadType(const MemberExpr& m) const;
    Type inferBinary(const BinaryExpr& b) const;
    Type inferLogical(const LogicalExpr& l) const;
    Type inferUnary(const UnaryExpr& u) const;
    detail::CppInfo info(const Expr& e) const;

    // --- expressions (emit_expr.cpp) -----------------------------------------
    std::string exprPlain(const Expr& e);
    std::string expr(const Expr& e);
    std::string exprWithIntegerLiteralTarget(const Expr& e, const Type& target);
    std::string exprCmp(const Expr& e);
    std::string emitIdentifier(const Identifier& id);
    std::string emitMemberRead(const MemberExpr& m);
    std::string emitTemplate(const TemplateLiteral& tl);
    std::string tsCall(const Expr& e);
    std::string cond(const Expr& e);
    // The condition for a parenthesizing test site (an if/while/do-while/for
    // header): cond() minus one redundant paren pair around the whole
    // comparison, so `if (depth == 0)` prints instead of `if ((depth == 0))`.
    std::string condCondition(const Expr& e);
    // A whole array in a formatter/truthiness test pulls the arr family (D69).
    void noteFamilyUse(const Expr& e);
    std::string emitBinary(const BinaryExpr& b);
    std::string emitStringAddition(const BinaryExpr& b);
    // The `in` operator: a Map/Set membership test, an index-in-range test
    // over an array or a typed view, a field test over a fixed-shape object.
    std::string emitInOperator(const BinaryExpr& b);
    std::string emitInObject(const BinaryExpr& b, const Type& container);
    std::string emitInstanceof(const BinaryExpr& b);
    // A construction: the class / worker / network / collections / emitter /
    // family dispatch.
    std::string emitNewExprValue(const NewExpr& n);
    // Native `%`, bitwise and shift lowering (nullopt keeps the number path).
    std::optional<std::string> nativeBinaryText(const BinaryExpr& b,
                                                const detail::CppInfo& L,
                                                const detail::CppInfo& R,
                                                const std::string& lhs,
                                                const std::string& rhs);
    std::string emitEquality(const BinaryExpr& b, const detail::CppInfo& L,
                             const detail::CppInfo& R, const std::string& lhs,
                             const std::string& rhs);
    std::string unionEqualityText(const BinaryExpr& b, const detail::CppInfo& L,
                                  const detail::CppInfo& R, const std::string& lhs,
                                  const std::string& rhs);
    std::string emitLogical(const LogicalExpr& l);
    std::string emitNullish(const LogicalExpr& l);
    std::string emitUnary(const UnaryExpr& u);
    std::string emitTypeof(const UnaryExpr& u);
    // The answer of a nullish option (the empty slot and the held value).
    std::string emitTypeofOption(const UnaryExpr& u, const detail::CppInfo& ci);
    std::string emitUpdate(const UpdateExpr& u);
    // An update of a target that is not a name: a property or an element.
    std::string emitUpdateTarget(const UpdateExpr& u);
    std::string emitUpdateMember(const UpdateExpr& u, const MemberExpr& m);
    std::string emitUpdateIndex(const UpdateExpr& u, const IndexExpr& ix);
    // The C++ lvalue of a writable member (a field of a value shape or of a
    // class) plus the field's cp3 type.
    bool memberFieldTarget(const MemberExpr& m, std::string& lvalue,
                           Type& fieldType);
    // The expression forms the ordinary table does not own: the weak-link
    // wrapper (`{ weak: value }`, spec §11), a range used as a value
    // (`0..5`) and a spread outside its legal position.
    std::string emitExtendedExpr(const Expr& e);
    std::string emitWeakValue(const WeakExpr& w);
    std::string emitRangeValue(const RangeExpr& r);
    std::string emitConditional(const ConditionalExpr& c);
    std::string emitAssignment(const AssignmentExpr& a);

    // --- calls (emit/call.cpp) -----------------------------------------------
    std::string emitCall(const CallExpr& c);
    // A call to an imported binding of a whole-program build: the linked
    // qualified C++ name ("" when the name is not linked, so the caller keeps
    // its ambient lowering); a link miss reports an unresolved-import error at
    // the use site.
    std::string emitLinkedCall(const CallExpr& c, const std::string& name);
    // Linked-call helpers (emit/call_args.cpp): the member miss at the use
    // site, and the identifier-callee chain (imports, builtins, user
    // functions).
    std::string linkedMemberMiss(const MemberExpr& m) const;
    std::string emitBase64Builtin(const CallExpr& c, const std::string& name);
    std::string emitParseToBuiltin(const CallExpr& c);
    std::string emitCloneBuiltin(const CallExpr& c);
    // `Boolean(value)`, `isNaN(value)`, `isFinite(value)`:
    // the scalar coercion globals (STDLIB docs §03).
    std::string emitCoercionBuiltin(const CallExpr& c, const std::string& name);
    // Argument lowering and calls through a function value (emit/call_args.cpp).
    friend struct detail::CallBuilder;
    bool isConsoleMember(const CallExpr& c) const;

    // --- native interop (emit/native_call.cpp) --------------------------------
    // The native bindings this unit imports, keyed by their local alias, and
    // the headers the generated .cpp must include for them.
    void collectNativeImports(const Program& program);
    // One imported binding: the alias map, the headers and the enums.
    void collectNativeBinding(const NativeBinding& binding,
                              const ImportDeclaration& imp);
    // The binding's enums join the enum table (the C++ enum class itself
    // comes from the native library).
    void collectNativeEnums(const NativeModule& module);
    // The C++ arguments of one native call (a buffer or number array
    // parameter expands to a pointer and a length).
    // The name of the temporary a twice-read argument is bound to.
    std::string nativeTempName(std::size_t index);
    // The cp3 spelling of a native result (a number is a double, a
    // `const char*` result the empty string for a null pointer).
    std::string nativeResultText(const NativeFunction& fn,
                                  const std::string& call);
    // `alias.f(...)` -> the recorded C++ call; "" when it is not one.
    std::string emitNativeCall(const CallExpr& c, const MemberExpr& m, bool cStringLength = false);
    NativeScopeRef nativeScopeFor(const Expr& receiver) const;
    // `dm.Color` / `dm.Color.Red` -> the enum's C++ name / member.
    const NativeGlobal* nativeGlobalFor(const MemberExpr& m) const;
    std::string emitNativeMember(const MemberExpr& m, bool asTarget = false);

    // --- generic functions + tuples (support/generic.cpp) ---------------------
    // Real C++ function templates: the `template <typename T, ...>` prefix
    // from the declared type parameters, the callee spelling with any explicit
    // call-site type arguments (`identity<number>(...)`), the tuple lowering
    // (`std::make_tuple`, `std::get<N>`) and the object-literal argument
    // reification (`getX({ x: 5 })` -> a struct named after the literal).
    std::string templatePrefix(const FunctionDeclaration& fd);
    std::string calleeText(const std::string& name, const CallExpr& c);
    std::string typeArgText(const TypeNode& tn);
    // The explicit type arguments of a generic call, resolved to cp3 types,
    // and the substitution of the callee's type parameters by them.
    std::vector<Type> resolvedTypeArgs(const CallExpr& c) const;
    Type substituteTypeArgs(const Type& t, const FunctionDeclaration& fd,
                            const CallExpr& c) const;
    Type substituteTypeParams(const Type& t, const FunctionDeclaration& fd,
                              const std::vector<Type>& args) const;
    std::string reifyObjectArg(const ObjectLiteral& lit);
    std::string emitTupleLiteral(const ArrayLiteral& lit);
    std::string emitGenericIndexRead(const IndexExpr& ix);
    // A generic arrow (`<T,>(x: T) => x`): a binding whose value is one, the
    // declarator that holds one, and the callee text of a call that names the
    // arrow's type parameters explicitly.
    bool isGenericArrowBinding(const std::string& name) const;
    bool isGenericArrowInit(const VariableDeclarator& d) const;
    std::string genericArrowCallee(const std::string& callee, const CallExpr& c);

    // --- parallel.* / worker(...) (emit/parallel.cpp, emit/worker.cpp) --------
    std::optional<Type> parallelCallType(const CallExpr& c) const;
    bool parallelRange(const Expr& range, std::string& begin, std::string& end);
    bool parallelClosureShape(const ArrowFunction& a, std::size_t count) const;
    std::string emitParallelCall(const CallExpr& c, const MemberExpr& m);
    std::string emitParallelFor(const CallExpr& c);
    std::string emitParallelReduce(const CallExpr& c);
    std::string emitParallelRun(const CallExpr& c);
    std::string parallelLoopCaptures(const Node& body, bool byValue);
    std::string emitParallelClosure(
        const ArrowFunction& a, const std::vector<Type>& paramTypes,
        const std::vector<std::string>& contextParams, bool byValue);
    // --- worker handles (emit/worker.cpp, emit/worker_scan.cpp) --------------
    // File and inline `new Worker` sites resolve to a worker unit (D80).
#include "pool.inc"
    std::optional<Type> workerMemberType(const Type&, const std::string&) const;
    std::string workerMemberText(const MemberExpr&);
    std::string workerProtocolListener(const ArrowFunction&, const Type&, bool);
    void checkProtocolHandlers(const ArrowFunction&, const WorkerChannel&);
    std::string threadSignature(const WorkerChannel& channel, const std::string& name,
                                const std::string& parameter) const;
    void collectWorkerSites(const Program& program);
    void emitInlineWorkerEntries(std::string& decls, std::string& defs);
    std::string emitWorkerNew(const NewExpr& n);
    std::string emitMessagingNew(const NewExpr& n);
    std::string emitMessagingCall(const CallExpr& c, const MemberExpr& m);
    std::string emitMessagingMember(const MemberExpr& m);
    std::string emitWorkerHandleCall(const CallExpr& c, const MemberExpr& m);
    std::string workerOnText(const CallExpr& c, const std::string& recv,
                             const Type& direction, const std::string& ownerNS,
                             bool workerSide);
    std::string workerSendText(const CallExpr& c, const std::string& recv,
                               const WorkerChannel& channel,
                               const std::string& ownerNS,
                               detail::WorkerSendSurface surface);
    std::string workerTerminateText(const CallExpr& c, const std::string& recv);
    std::string workerListenerText(const ArrowFunction& arrow, const Type& direction,
                                   const std::string& ownerNS, bool error,
                                   bool workerSide);
    std::string workerListenerLambda(const ArrowFunction& arrow,
                                     const std::string& paramType,
                                     const Type& bound, bool workerSide);
    std::string workerPayloadText(const Type& t, const std::string& ownerNS) const;
    std::optional<Type> workerSendArgumentType(const Expr& arg) const;
    bool workerPayloadAccepts(const Type& expected, const Type& actual,
                              const std::string& ownerNS) const;
    std::string workerPayloadConversion(const Type& expected, const std::string& expectedCpp,
                                        const Type& actual, const std::string& text) const;
    std::string workerObjectConversion(const Type& expected, const Type& actual,
                                       const std::string& text, const std::string& ownerNS) const;
    std::string objectLiteralForType(const ObjectLiteral& lit,
                                     const Type& declared);
    std::optional<Type> workerCallType(const CallExpr& c) const;
    std::optional<Type> workerBindingFor(const NewExpr& n) const;
    const WorkerSite* workerSiteAt(std::uint32_t nodeId) const;
    std::size_t workerInlineIndex(std::uint32_t nodeId) const;
    void emitWorkerEntryBody(const ArrowFunction& arrow, const Type& in,
                             const Type& outType, std::string& out);
    void reportWorkerCode(const Node& node, const std::string& code,
                          const std::string& message);
    // A message listener's destructuring parameter: the payload arrives whole
    // and the pattern binds its fields at the top of the body.
    void workerListenerPattern(const Parameter& p, const Type& payload,
                               const std::string& src, std::string& body);
    // The worker side: lowers a worker unit's full module (imports, functions,
    // enums, `thread_local` module vars, and its default-export arrow as
    // `void cp3_default(ThreadHandle<In, Out>& thread)`).
    void emitWorkerTopLevel(const Stmt& s, std::string& decls,
                            std::string& defs, std::string& prologue);
    void emitWorkerModuleVar(const VariableDeclaration& vd, std::string& defs,
                             std::string& prologue);
    void emitWorkerUnitBody(const Program& program, std::string& decls,
                             std::string& defs, std::string& prologue);
    bool resolveWorkerUnitEntry(const Program& program,
                                detail::WorkerUnitEntry& out);
    GeneratedModule runWorkerModule(const Program& program);

    // --- std/console lowering (src/std/console/codegen.cpp) ------------------
    // Each member lowers onto cp3/std/console.hpp; an object-literal argument
    // gets the explicit D49 object form.
    std::string emitConsoleCall(const CallExpr& c, const MemberExpr& m);
    std::string emitConsoleLogCall(const CallExpr& c);
    std::string emitConsoleStreamCall(const CallExpr& c, const std::string& method);
    std::string emitConsoleAssert(const CallExpr& c);
    std::string emitConsoleTable(const CallExpr& c);
    std::string emitConsoleInput(const CallExpr& c);
    std::string emitConsoleListener(const CallExpr& c, const std::string& method);
    std::string consoleListenerArg(const Expr& arg);
    std::string consoleArgText(const Expr& arg);
    std::string consoleObjectText(const ObjectLiteral& literal);
    std::string consoleNestedValue(const Expr& value);
    // The parts form of a console call that carries a spread argument.
    std::string consolePartsText(const CallExpr& c, std::size_t from);

    // --- the builtin EventEmitter (D74, cp3/async/emitter.hpp) ----------------
    // Construction, the boxed-listener value form and the on/once/off/emit
    // calls; each returns "" for a form it does not own.
    std::string emitEventEmitterNew(const NewExpr& n);
    // A function value in a generic expression position (spec 10): boxed as a
    // Listener when the context wants one, else a `std::function`.
    std::string emitArrowValue(const Expr& e, const ArrowFunction& a);
    std::string emitListenerValue(const Expr& e);
    std::string emitEventEmitterCall(const CallExpr& c, const MemberExpr& m);

    // --- the JS-compat typed-array family (src/language/typed-arrays/codegen.cpp) ---
    // Constructors, statics, method tables, indexed access and the declarator
    // forms whose element type comes from the binding; "" outside the family.
    std::string emitFamilyCtorCall(const CallExpr& c, const std::string& name);
    // `emitCall` with the `new`-less constructor spelling tried first.
    std::string emitCallOrFamily(const CallExpr& c);
    std::string emitFamilyCtorText(const std::string& cls, const ExprList& args,
                                   const Type& resultElem, const Node& site);
    std::string emitFamilyNew(const NewExpr& n);
    std::string emitFamilyMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitFamilyMember(const MemberExpr& m);
    std::string emitFamilyIndexRead(const IndexExpr& ix);
    bool isStackValueArray(const Expr& expression) const;
    std::optional<std::uint32_t> valueArrayBindingId(const Expr& expression) const;
    const std::string* interfaceValueArrayType(const Expr& expression) const;
    const ScalarArrayField* scalarArrayField(const Expr& expression) const;
    std::string valueArrayElementCpp(const Type& element, std::uint32_t binding) const;
    std::string indexOperandText(const Expr& index);  // enum member -> number
    // The `IndexExpr` dispatch: the family read, else a type-error report.
    std::string emitIndexExpr(const IndexExpr& ix);
    std::string emitFamilyIndexWrite(const AssignmentExpr& a);
    // The element write of a family index target (`a[i] = v`), with the
    // assigned value already spelled (the `for...of` loop stores the element
    // it bound).
    std::string familyIndexWriteText(const IndexExpr& ix,
                                     const std::string& value);
    // Family method receiver; a ctor/literal takes the call's element type.
    std::string familyReceiverText(const Expr& obj, const Type& elem, const Node& site);
    std::string arrayCtorText(const ExprList& args, const Type& elem, const Node& site);
    // The diagnostic for an element type an array cannot hold: the type is
    // unknown (nothing says what the elements are) or it has no C++ spelling.
    void reportArrayElementType(const Type& elem, const Node& site,
                                const std::string& what);
    // `push`/`unshift` of a freshly constructed element into a stack value
    // array (escape analysis): the storage is `Array<T>` of pointee structs,
    // so the factory handle the shared array lowering would pass by reference
    // does not type-check; unwraps it to the pointee value instead. "" when
    // the shape does not apply (the shared lowering handles it).
    std::string emitValueArrayPush(const CallExpr& c, const MemberExpr& m);
    std::string typedCtorText(const std::string& cls, const ExprList& args, const Node& site);
    // `new Int8Array([1, 2])` / `new Int8Array([...a, 1])`: the element list
    // becomes the view's values.
    std::string typedCtorLiteralText(const std::string& t,
                                     const ArrayLiteral& lit);
    std::string arrayStaticCallText(const CallExpr& c, const std::string& prop);
    std::string arrayFillCallText(const CallExpr& c, const MemberExpr& m, const Type& recv);
    std::string arrayJoinCallText(const CallExpr& c, const MemberExpr& m, const Type& recv);
    std::string arraySortCallText(const CallExpr& c, const MemberExpr& m, const Type& recv);
    std::string arrayIncludesCallText(const CallExpr& c, const MemberExpr& m, const Type& recv);
    std::string typedMethodCallText(const CallExpr& c, const MemberExpr& m, const char* tag);
    std::string dataViewCallText(const CallExpr& c, const MemberExpr& m);
    std::string arrayLiteralText(const ArrayLiteral& lit, const Type& elemOverride);
    // The tuple declarator's initializer: src/codegen/src/support/generic.cpp.
    std::string tupleDeclaratorInitText(const VariableDeclarator& d,
                                         const Type& declared);
    std::string declaratorInitText(const VariableDeclarator& d, const Type& declared);

    // --- object value shapes (emit/objects.cpp) -------------------------------
    std::string emitObject(const Expr& e);         // `o.a` / `o?.a` reads
    std::string emitObjectLiteral(const Expr& e);  // `{...}` literal values

    // --- binding patterns + records (emit/patterns.cpp) -----------------------
    // An existing record spelling: a `$o{...}` value struct or a materialized
    // std/json interface record; false when neither represents the shape.
    bool recordLayout(const Type& t, std::string& structName, std::vector<std::string>& fieldNames);
    // A literal built for a known record type, including spread properties.
    std::string recordLiteralText(const ObjectLiteral& lit, const Type& expected);
    // A literal filling a structural object model's struct.
    std::string recordModelText(const ObjectLiteral& lit, const ObjectModel& om);
    // The statements that copy a spread source's fields into a record.
    bool spreadCopyText(const Expr& argument,
                        const std::vector<std::string>& targetFields,
                        const std::string& outName, const std::string& outAccess,
                        std::string& out);
    // The excess-property diagnostic for an object literal.
    void reportExcessProperty(const Node& site, const std::string& name);
    bool emitDestructureDecl(const VariableDeclarator& d, VarKind kind,
                             std::string& out, int indent);
    // The element-type hint an array binding pattern lends an empty array
    // literal initializer (`const [x = 7] = []`): the unified types of the
    // pattern's defaults, recursing into nested array patterns; nullopt when
    // no default carries a known, element-representable type, so the empty
    // literal stays the "annotate the binding" diagnostic it was.
    std::optional<Type> arrayDestructureHint(const Node& pattern) const;
    void emitPatternParams(const FunctionDeclaration& fd, std::string& out, int indent);
    void unpackPattern(const Node& pattern, const PatternSource& src, std::string& out, int indent);
    void unpackArrayPattern(const ArrayPattern& p, const PatternSource& src,
                            std::string& out, int indent);
    void unpackObjectPattern(const ObjectPattern& p, const PatternSource& src,
                             std::string& out, int indent);
    // The runtime value of a rest object binding: a fresh object shape that
    // holds the source's fields except the ones the pattern named (the
    // TypeScript Omit). `source` is the C++ expression holding the source
    // value and `sourceType` its cp3 type; `restType` is filled with the
    // Omit type. Empty when the source has no enumerable shape - the caller
    // reports the reason.
    std::string restObjectText(const ObjectPattern& p, const std::string& source,
                                const Type& sourceType, Type& restType);
    void bindPatternTarget(const Node& target, const PatternSource& value,
                           std::string& out, int indent);
    // A destructuring *assignment* (`[a, b] = expr`, `{ x } = expr`): the
    // right side is evaluated once and every target of the pattern is
    // written. The expression's value is the right side (JS).
    std::string emitDestructuringAssign(const AssignmentExpr& a);
    // One target of a destructuring assignment: an identifier is written, a
    // nested array/object literal is unpacked in turn. `access` is the C++
    // expression that reads the value. False when the target has a form the
    // write does not cover.
    bool assignDestructuringTarget(const Node& target, const std::string& access,
                                    const Type& source, std::string& body);
    // The object-literal half of a destructuring assignment.
    bool assignDestructuringFields(const ObjectLiteral& lit,
                                    const std::string& access, const Type& source,
                                    std::string& body);
    // The array-literal half of a destructuring assignment.
    bool assignDestructuringElements(const ArrayLiteral& lit,
                                     const std::string& access, const Type& source,
                                     std::string& body);

    // A structural object's field write (`o.a = v`); "" when not one.
    std::string emitMemberAssign(const AssignmentExpr& a, const MemberExpr& m);

    // --- closures (emit/destructure.cpp) --------------------------------------
    // Is `name` a shared `Cell<T>` of the frame? (reads/writes use get/set)
    bool isCell(const std::string& name) const;
    // --- std/collections (src/std/collections/codegen.cpp) --------------------
    // `new Map<K, V>()` / `new Set<T>()` and the member calls; "" otherwise.
    std::string emitCollectionsNew(const NewExpr& n);
    std::string emitCollectionsMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitCollectionsMember(const MemberExpr& m);
    // The `forEach` callback (inline arrow or a named function / function
    // value) against the collection's own parameter list.
    std::string collectionsForEachCallback(const CallExpr& c,
                                           const std::vector<std::string>& expected);
    // WS2.8: `const v = m.get(k) ?? d;` immediately followed by
    // `m.set(k, value)` lowers to one probe plus an in-place store when the
    // pure-read proof holds; consumes both statements and returns true.
    bool emitFusedMapUpdate(const StmtList& body, std::size_t& index,
                            std::string& out, int indent);
    bool emitByteTestBinding(const StmtList& body, std::size_t index,
                             std::string& out, int indent);

    // --- std namespaces + primitive methods (src/std/*/codegen.cpp) ----------
    // `Math.*`/`path.*`/`os.*`/`JSON.stringify`/`process.*`, primitive methods
    // and builtin reads; "" for an unimplemented form (the caller reports).
    std::string emitBuiltinCall(const CallExpr& c, const MemberExpr& m);
    // `Object.keys` / `.values` / `.entries` over a static object shape
    // (src/std/object/codegen.cpp).
    std::string emitObjectCall(const CallExpr& c, const MemberExpr& m);
    // A `Object.assign` call whose target is a fresh literal: the
    // JavaScript merged-shape semantics (new object). NULL for a target that
    // is not a fresh literal (the reused-variable in-place form handles it).
    std::string emitAssignMergedText(const CallExpr& c);
    std::string emitBuiltinMember(const MemberExpr& m);
    std::string emitMathCall(const CallExpr& c, const MemberExpr& m);
    std::string emitMathMember(const MemberExpr& m);
    std::string emitPathCall(const CallExpr& c, const MemberExpr& m);
    std::string emitPathMember(const MemberExpr& m);
    std::string emitUrlCall(const CallExpr& c, const MemberExpr& m);
    std::string emitUrlNew(const NewExpr& n);
    std::string emitUrlMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitUrlMember(const MemberExpr& m);
    std::string emitOsCall(const CallExpr& c, const MemberExpr& m);
    std::string emitJsonCall(const CallExpr& c, const MemberExpr& m);
    // The JSON record surface (STDLIB §04 / language spec §23): interfaces are
    // registered up front; a record is reified only when `JSON.parse<T>` names
    // it, so a registered declaration emits nothing by itself.
    void collectJsonShapes(const Program& program);
    void emitJsonInterface(const InterfaceDeclaration& i);
    std::string emitJsonStringify(const CallExpr& c);
    // The legacy fast paths shared by `stringify(value)` and the file-oriented
    // stringify forms.
    std::string stringifyFastValue(const Expr& arg, const std::string& indent);
    std::string emitJsonParse(const CallExpr& c);
    // The `parse<T>` expression for a text C++ expression (interface record,
    // inline object record, then the primitive/array reader ladder). When
    // `resultCppType` is given it receives the C++ spelling of `T` on success
    // (classify of the sema-published type, else the annotation's type).
    std::string parseExprForTypeNode(const TypeNode& tn,
                                     const std::string& textCppExpr,
                                     std::string* resultCppType);
    std::string emitJsonParser(const CallExpr& c);
    std::string jsonRecordParse(const std::string& shape, const std::string& text);
    std::string jsonValueText(const Expr& e);
    std::string emitJsonMember(const MemberExpr& m);
    // The `JSON.*File` family (`JSON.parseFile[Sync]<T>`,
    // `JSON.stringifyToFile(Sync)<T>`, `JSON.verify<T>`): the record builder
    // text shared by the parse/verify/file wrapper sites. nullopt when T
    // denotes no record this unit can lower. The pair is
    // (struct spelling, builder body incl. the final `return cp3_out;`).
    std::optional<std::pair<std::string, std::string>> jsonRecordBuildFor(
        const TypeNode& tn);
    std::string emitJsonParseFile(const CallExpr& c, bool sync);
    std::string emitJsonStringifyToFile(const CallExpr& c, bool sync);
    std::string emitJsonVerify(const CallExpr& c);
    // `std/json` streaming-parser handle (`$json:StreamParser` receivers):
    // `write(chunk)` / `end()` lower verbatim onto the runtime handle.
    bool isJsonStreamReceiver(const Expr* e) const;
    std::string emitJsonStreamMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitProcessCall(const CallExpr& c, const MemberExpr& m);
    std::string emitProcessMember(const MemberExpr& m);
    // `std/process` marker receivers: SpawnHandle members and argv lowering.
    bool isProcessObject(const Expr* e) const;
    std::string emitProcessObjectCall(const CallExpr& c, const MemberExpr& m);
    std::string processArgs(const Expr& e);
    // std/env (src/std/env/codegen.cpp): the `{ env }` named import's
    // get/has/load calls, backed by cp3/std/env.hpp (composed on process).
    std::string emitEnvCall(const CallExpr& c, const MemberExpr& m);
    std::string emitStringMethodCall(const CallExpr& c, const MemberExpr& m,
                                     bool borrowSlice = false);
    std::string emitBorrowedStringRange(const Expr& e);
    bool isKnownAsciiString(const Expr& e) const;
    // `String.fromCharCode(...)` (src/std/string/codegen.cpp).
    std::string emitStringStaticCall(const CallExpr& c, const MemberExpr& m);
    // Language-level Number methods/statics (src/language/number/codegen.cpp).
    std::string emitNumberMethodCall(const CallExpr& c, const MemberExpr& m);
    // Native std modules: one lowering unit per module; "" = not this family
    // (the caller's other hooks may still own the member).
    std::string emitCryptoCall(const CallExpr& c, const MemberExpr& m);
    std::string emitNetworkCall(const CallExpr& c, const MemberExpr& m);
    // `std/fs`: namespace table plus the `$fs:` marker receivers.
    std::string emitFsCall(const CallExpr& c, const MemberExpr& m);
    bool isFsReceiver(const Expr* e) const;
    std::string emitFsMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitFsMemberRead(const MemberExpr& m);
    std::string emitFsStreamOn(const CallExpr& c, const MemberExpr& m);
    // std/io (src/std/io/codegen.cpp): fd readiness, pollUntilDone and POLL_*.
    std::string emitIoCall(const CallExpr& c, const MemberExpr& m);
    std::string emitIoMember(const MemberExpr& m);
    // std/concurrency `SharedResource<T>` (src/std/concurrency/codegen.cpp):
    // the `create`/`getOrCreate` statics and the handle member surface
    // (`release`, adapters, forwarded T methods); "" = not this family.
    bool isSharedResourceCtorCall(const CallExpr& c, const MemberExpr& m) const;
    std::string emitSharedResourceCall(const CallExpr& c, const MemberExpr& m);
    std::string emitSharedResourceHandleCall(const CallExpr& c,
                                             const MemberExpr& m);
    std::string emitSharedResourceHandleMember(const MemberExpr& m);
    std::string emitSharedMemoryNew(const NewExpr& n);
    std::string emitSharedMemoryMember(const MemberExpr& m);
    std::string emitAtomicsCall(const CallExpr& c, const MemberExpr& m);
    // std/date (src/std/date/codegen.cpp): the `Date.*` statics and the Date
    // value's instance methods; pure family, backed by cp3/std/date.hpp.
    std::string emitDateCall(const CallExpr& c, const MemberExpr& m);
    std::string emitDateNew(const NewExpr& n);
    std::string emitDateMember(const MemberExpr& m);
    std::string emitTimeCall(const CallExpr& c, const MemberExpr& m);
    std::string emitHashCall(const CallExpr& c, const MemberExpr& m);
    std::string emitReadlineCall(const CallExpr& c, const MemberExpr& m);
    std::string emitReadlineMember(const MemberExpr& m);
    std::string emitReadlineObjectCall(const CallExpr& c, const MemberExpr& m);
    bool isReadlineObject(const Expr* e) const;
    std::string emitTextNew(const NewExpr& n);
    std::string emitTextMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitTextMember(const MemberExpr& m);
    std::string emitDnsCall(const CallExpr& c, const MemberExpr& m);
    std::string emitDnsIdentifier(const CallExpr& c, const std::string& name);

    std::string emitwebserverSettingsMemberCall(const CallExpr& c,
                                              const MemberExpr& m);
    std::string emitwebserverSettingsMemberRead(const MemberExpr& m);
    std::string emitwebserverLocalsIndexRead(const IndexExpr& ix);
    std::string emitwebserverLocalsAssign(const AssignmentExpr& a,
                                        const MemberExpr& m);
    std::string emitwebserverLocalsIndexWrite(const AssignmentExpr& a);
    std::string webserverSettingValueText(const Expr& value);
    std::string webserverRenderOptionsText(const CallExpr& call);
    std::string webserverSettingsArg(const CallExpr& call, std::size_t index);
    std::string webserverSettingsArgs(const CallExpr& call);
    std::string emitwebserverRequestCall(const CallExpr& c, const MemberExpr& m);
    std::string emitwebserverRequestMember(const MemberExpr& m);
    std::string emitRegexLiteral(const RegExpLiteral& lit);  // D48, cp3/core/regex.hpp
    std::string emitRegexCall(const CallExpr& c, const MemberExpr& m);  // test/match/exec
    std::string emitRegexMember(const MemberExpr& m);  // source/flags reads
    // `Buffer` statics, `buf.toString`/`slice`/`length`; "" = not mine.
    std::string emitByteBufferStaticCall(const CallExpr& c, const MemberExpr& m);
    std::string emitByteBufferMethodCall(const CallExpr& c, const MemberExpr& m);
    std::string emitByteBufferMember(const MemberExpr& m);
    // `new Blob(parts, options?)` / `new File(parts, name, options?)`
    // (std/data); "" = not mine.
    std::string emitByteBufferNew(const NewExpr& n);
    // `std/network` receivers are recognised by the sema marker names
    // ("$network:*"): named imports, `new` forms, member calls/reads.
    bool isNetworkObject(const Expr* e) const;
    // Network field reads (Map-shaped or scalar), re-derived from the hints
    // below when sema only sees an ambient handler parameter.
    std::optional<Type> networkFieldType(const Expr& e) const;
    std::string emitNetworkMapFieldCall(const CallExpr& c, const MemberExpr& m);
    std::string emitNetworkMapFieldMember(const MemberExpr& m);
    std::string emitNetworkIdentifier(const CallExpr& c, const std::string& name);
    std::string emitUnresolvedCall(const CallExpr& c, const std::string& name);
    // `String(value)`: the scalar conversion global (emit/call.cpp).
    std::string emitStringBuiltin(const CallExpr& c);
    std::string emitNetworkNew(const NewExpr& n);
    std::string emitNetworkMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitNetworkMemberRead(const MemberExpr& m);
    std::string emitNetworkFetch(const CallExpr& c, const ExprList& args);
    // `json<T>()` with a reified interface, and `json(payload, status?)`.
    std::string networkJsonRecord(const MemberExpr& m, const CallExpr& c);
    // `res.json<T>(data, status?)`: the response's typed JSON writer.
    std::string networkJsonWriter(const MemberExpr& m, const CallExpr& c,
                                  const std::string& name);
    // The json value tree text of a response payload literal (a computed key
    // and a spread element included).
    std::string networkJsonValueText(const Expr& e);
    // The C++ spelling of one field read of a record value (`u.id`).
    std::string networkFieldRead(const std::string& recv, const Type& type,
                                 const std::string& field);
    std::string networkResponseJson(const CallExpr& c, const MemberExpr& m);
    std::string fetchInitText(const Expr& init);
    std::string networkArg(const Type& receiver, const std::string& property,
                           const CallExpr& c, const Expr& arg, std::size_t index);
    std::string networkArgs(const Type& receiver, const std::string& property, const CallExpr& c);
    std::vector<std::string> emitPlainArgs(
        const CallExpr& c, const std::vector<Type>* literalTargets = nullptr);
    // The argument list of a class method / constructor call: a rest parameter
    // takes the trailing arguments as one array (spec 15).
    std::vector<std::string> classRestArgs(const std::vector<std::string>& args,
                                           const ParamList* params);
    // The argument list of a class method call: a rest parameter takes the
    // trailing arguments as one array (spec 15).
    std::vector<std::string> classMethodArgs(const CallExpr& c,
                                             const ClassMemberModel& mem);

    // --- async / promises / errors (emit_async.cpp) --------------------------
    std::string emitAwait(const AwaitExpr& a);
    // The coroutine requirement of an `await` (an `async function` body or the
    // top level); false when the enclosing code cannot suspend.
    bool awaitContextOk(const Node& site);
    std::string emitArrow(const ArrowFunction& a,
                          const std::vector<std::string>& contextParams,
                          bool byValue = false);
    // A generic arrow's own template parameter list (`<typename T>`), "" for an
    // ordinary arrow.
    std::string arrowTemplatePrefix(const ArrowFunction& a);
    std::vector<std::string> arrowParamText(
        const ArrowFunction& a, const std::vector<std::string>& contextParams,
        const std::optional<Type>& expectedFn);
    // A rest parameter's check: it must be the last parameter and its element
    // type must be known.
    void checkRestParam(const Parameter& p, bool last,
                        std::optional<Type>& type);
    std::optional<Type> arrowReturnCpType(
        const ArrowFunction& a, const std::optional<Type>& expectedFn);
    std::string arrowReturnType(const ArrowFunction& a,
                                const std::optional<Type>& expectedFn);
    // --- closures (emit/closures.cpp) ----------------------------------------
    // The cp3 type of an arrow's parameter (annotation, sema, then context).
    std::optional<Type> arrowParamType(const ArrowFunction& a,
                                       std::size_t index,
                                       const std::optional<Type>& expectedFn);
    // The arrow's body statements and its C++ signature (the out-parameter).
    std::string arrowBodyText(const ArrowFunction& a, bool isAsync,
                              const std::optional<Type>& expectedFn,
                              std::string& signature);
    std::string emitTimerBuiltin(const CallExpr& c, const std::string& name);
    // The delay a timer call's spread argument supplies.
    std::string timerSpreadDelay(const SpreadElement& sp);
    std::string emitPromiseMemberCall(const CallExpr& c, const MemberExpr& m);
    std::string emitPromiseStatic(const CallExpr& c, const MemberExpr& m);
    std::string emitPromiseResolve(const CallExpr& c);
    std::string emitPromiseReject(const CallExpr& c);
    // `new Promise<T>(executor)` (spec §14): a pending promise shared with two
    // resolver lambdas, handed to the executor synchronously. "" outside the
    // builtin.
    std::string emitPromiseNew(const NewExpr& n);
    // The Promise combinators (`Promise.all` / `race` / `allSettled` / `any`):
    // the operand is an array of promises (or of plain values, which are
    // already resolved), in emit/async_promise.cpp.
    std::string emitPromiseCombinator(const CallExpr& c, const std::string& prop);
    // A `$settled` / `$withResolvers` record member read (`.ok` / `.value` /
    // `.reason` / `.promise` / `.resolve` / `.reject`).
    std::string emitPromiseRecordMember(const MemberExpr& m);
    // `Promise.withResolvers()` — constructs the resolver pair.
    std::string emitPromiseWithResolvers(const CallExpr& c);

    // --- spread arguments / spread elements (emit/spread.cpp) ----------------
    // The C++ text of a spread source's first element (`f(...values)` in a
    // one-parameter call); "" when the source is not an array with a known
    // element type. `wantCpp` is the spelling the element must have.
    std::string spreadFirstText(const SpreadElement& sp,
                                const std::string& wantCpp);
    // The C++ text of a spread source that is an array whose elements have the
    // wanted spelling; "" when the source is not such an array.
    std::string spreadArrayText(const SpreadElement& sp,
                                 const std::string& wantCpp);
    // The C++ text of a runtime-built `std::vector<E>`: the parts in order,
    // each either an element expression or a spread of an array.
    std::string spreadListText(const Type& elemType, const ExprList& parts);

    // --- statements (emit/stmt.cpp) ------------------------------------------
    void stmt(const Stmt& s, std::string& out, int indent);
    void emitBranch(const Stmt& s, std::string& out, int indent);
    void emitIf(const IfStatement& is, std::string& out, int indent);
    void emitWhile(const WhileStatement& ws, std::string& out, int indent);
    void emitDoWhile(const DoWhileStatement& dw, std::string& out, int indent);
    void emitVarDecl(const VariableDeclaration& vd, std::string& out, int indent);
    // One declarator as a statement: a plain binding is one C++ declaration, a
    // binding pattern is the source temporary plus one binding per name.
    void emitDeclaratorStmt(const VariableDeclarator& d, VarKind kind,
                            std::string& out, int indent);
    // The `for` header's init text (a binding pattern is emitted as
    // statements before the loop instead).
    std::string forInitText(const VariableDeclaration& vd, std::string& out,
                            int indent);
    std::string declaratorText(const VariableDeclarator& d, VarKind kind);
    // The const-reference spelling for a proven array-read binding, or "" when
    // the declarator was not proven (support/array_refs.cpp).
    std::string arrayRefDeclText(const VariableDeclarator& d,
                                 const std::string& name);
    // The borrowed-view spelling for a proven slice/substring binding, or ""
    // when the declarator was not proven (support/core/string_refs.cpp).
    std::string stringRefDeclText(const VariableDeclarator& d,
                                  const std::string& name);
    void emitPushReserveHint(const WhileStatement& ws, std::string& out,
                             int indent);
    void emitReturn(const ReturnStatement& r, std::string& out, int indent);
    void emitThrow(const ThrowStatement& t, std::string& out, int indent);
    void emitTry(const TryStatement& ts, std::string& out, int indent);

    // One destructuring parameter: the bindings are emitted at the top of the
    // body (emit/destructure.cpp).
    void emitDestructuringParam(const Parameter& p, const FunctionDeclaration& fd,
                                std::size_t index, std::string& body);
    // The arguments of a class method call: a method with a rest parameter
    // takes the trailing arguments packed into the one array it declares
    // (emit/class_expr.cpp).
    std::string modelCallArgs(const CallExpr& c, const ClassMemberModel& m);
    // The bindings a member's parameter list introduces in its body
    // (emit/class_decl.cpp).
    void declareMemberParams(const ParamList& params);
    // --- control flow (emit/control.cpp) -------------------------------------
    // Generated labels plus `goto` lower break/continue and JS labels.
    std::string freshLabel(const char* tag);
    void pushFlowFrame(bool isLoop, const std::string& breakLabel,
                       const std::string& continueLabel, const std::string& jsLabel);
    void popFlowFrame();
    std::string emitWhile(const WhileStatement& w, const std::string& jsLabel,
                          std::string& out, int indent);
    std::string emitDoWhile(const DoWhileStatement& d, const std::string& jsLabel,
                            std::string& out, int indent);
    std::string emitFor(const ForStatement& f, const std::string& jsLabel,
                        std::string& out, int indent);
    void emitForOf(const ForOfStatement& f, const std::string& jsLabel,
                   std::string& out, int indent);
    void emitForIn(const ForInStatement& f, const std::string& jsLabel,
                   std::string& out, int indent);
    // The `for...in` binding (the key bound to the loop variable).
    void emitForInBinding(const ForInStatement& f, const std::string& keyExpr,
                          const std::string& keyCpp, std::string& out,
                          int indent);
    std::string emitSwitch(const SwitchStatement& s, const std::string& jsLabel,
                           std::string& out, int indent);
    // The `===` comparison of a switch case test against the discriminant.
    std::string switchCaseCompare(const std::string& disc,
                                  const detail::CppInfo& discInfo,
                                  const std::string& test,
                                  const detail::CppInfo& testInfo);
    void emitLabeled(const LabeledStatement& l, std::string& out, int indent);
    void emitBreak(const BreakStatement& b, std::string& out, int indent);
    void emitContinue(const ContinueStatement& c, std::string& out, int indent);
    bool emitControlDispatch(const Stmt& s, std::string& out, int indent);

    // --- enums (emit/enum.cpp) ------------------------------------------------
    // Top-level `enum class` declarations (spec 04), member reads, enum-carrying
    // literals and the same-enum switch lowering.
    void collectEnums(const Program& program);
    // One enum declaration (a top-level one, or a function-local one the walk
    // reaches): the resolved model, the `enum class` text and the table entry.
    void collectEnum(const EnumDeclaration* e);
    // A function-local enum declaration: the namespace-scoped `enum class`
    // the statement stands for (the statement itself emits nothing).
    void emitLocalEnum(const Stmt& s);
    std::string emitEnumMember(const MemberExpr& m);
    std::string emitEnumObjectLiteral(const ObjectLiteral& ol);
    bool lowerEnumSwitch(const SwitchStatement& sw, std::string& out, int indent);

    // --- array read references (support/array_refs.cpp) ----------------------
    // Mark every declarator whose `arr[i]` read is proven safe to bind by
    // const reference for the whole unit, or mark none when the proof cannot
    // see the whole unit.
    void analyzeArrayRefs(const Program& program);
    // Borrowed string views (support/core/string_refs.cpp): mark every
    // `const` declarator whose slice/substring result is proven to keep
    // observing an owner string no code in the unit can mutate or alias
    // while the binding is alive, or mark none when the proof cannot see
    // the whole unit.
    void analyzeStringRefs(const Program& program);
    // Private byte-valued arrays (support/core/narrow_arrays.cpp): mark
    // every `i64[]`/`number[]` declarator whose whole-unit uses are only
    // widened index reads, checked-narrowed index writes and single-arg
    // pushes of proven [0,255] values (storage `Array<std::uint8_t>`), or
    // mark none when the proof cannot see the whole unit.
    void analyzeNarrowU8Arrays(const Program& program);
    // The initializer text of a narrowed declarator: the literal /
    // `Array(...)` form re-spelled over `std::uint8_t` with a checked
    // narrow per element (emit/decl/stmt.cpp). "" outside that form.
    std::string narrowU8InitText(const VariableDeclarator& d);
    void analyzeEscapeAllocations(const Program& program);
    void analyzeDataViewLoops(const Program& program);

    // --- int64 fast path + `%` lowering (int_mode.cpp) ------------------------
    // A guarded int64 body plus its double wrapper (D64).
    // `analyzeTopInt64` (support/top_int64.cpp) proves the two entry-body shapes
    // that stay integral for their whole life and records them for the
    // statement/expression emitters.
    void analyzeTopInt64(const Program& program);
    void collectNumericConstants(const Program& program);
    bool moduleUsesBeforeDecl(const Program& program) const;
    void decideModuleScope(const Program& program);
    bool intEligible(const FunctionDeclaration& fd, const std::string& ret) const;
    std::string intBody(const FunctionDeclaration& fd, bool& kept);
    std::string intSignature(const FunctionDeclaration& fd) const;
    std::string intWrapperPrologue(const FunctionDeclaration& fd) const;
    bool intOn() const;
    void intFail();
    // `name` resolves to a plain frame-local binding (not a module global and
    // not a shared closure cell).
    bool intLocal(const std::string& name) const;
    bool numberTyped(const Expr& e) const;
    std::string intNumberExpr(const Expr& e);
    std::string intLiteral(const Expr& e);
    std::string intIdentifier(const Identifier& id);
    std::string intBinary(const BinaryExpr& b);
    // `x % k == 0` in force on the current branch path -> a proven divisor.
    std::optional<std::pair<std::string, std::int64_t>> divisibleGuard(
        const Expr& e);
    // An observable effect or a `ref` argument discards the fast attempt.
    bool intEffectful(const Expr& e) const;
    // The guard every expression of the fast body passes.
    void intGuardExpr(const Expr& e);
    // The read text of an entry-body int64 binding (empty when it is none).
    std::string int64ReadText(const std::string& name);
    // The declaration text of an entry-body int64 binding (empty when none).
    std::string int64DeclaratorText(const VariableDeclarator& d);
    bool factStableBranch(const Stmt& branch) const;  // straight-line only
    std::string intProduct(const BinaryExpr& b);
    std::string intUnary(const UnaryExpr& u);
    std::string intUpdate(const UpdateExpr& u);
    std::string intAssignment(const AssignmentExpr& a);
    std::string intConditional(const ConditionalExpr& c);
    std::string intLogical(const LogicalExpr& l);
    // `a % b`: `modConst<K>` for an integral literal divisor, else `mod`.
    std::string modCall(const std::string& lhs, const Expr& rhs, const std::string& rhsText);
    // The C++ type of a local binding (declared, else inferred) + int-mode flag.
    detail::CppInfo bindingCpp(const VariableDeclarator& d) const;
    bool intBinding(const detail::CppInfo& ci) const;
    void declareBinding(const VariableDeclarator& d);
    // A fresh binding: a deferred-bound-check name may not be shadowed.
    void intNewBinding(const std::string& name);
    // `name` is read only in `return`s, so its check may be deferred.
    bool intDeferable(const std::string& name) const;
    // The text of `a` for the identifier target `id` (checked or deferred).
    std::string intAssignText(const AssignmentExpr& a, const Identifier& id);
    std::string intAssignValue(const Expr& e);  // `x +/- <small literal>`
    std::string intRawOperand(const Expr& e);   // a raw `+`/`-` operand

    // --- usage-based include flags (support/usage_includes.cpp) --------------
    // Usage-based family includes/helper blocks (D69/74, operator spellings).
    void applyUsageIncludes(const std::string& familyUse);

    // --- assembly (code_generator.cpp) ---------------------------------------
    std::string buildHeader(const std::string& decls,
                            const std::string& globals) const;
    std::string sourceIncludes() const;
    // Generated worker-unit header includes, emitted after the helper
    // blocks: a worker header's enum section re-exports `::cp3_ts`,
    // which the helper block declares.
    std::string workerHeaderIncludes() const;
    std::string buildSource(const std::string& decls, const std::string& defs,
                            const std::string& globals,
                            const std::string& mainBody) const;
    // `main`: process argv, top-level await, event-loop drain.
    void emitMain(std::string& out, const std::string& mainBody) const;

    // Per-unit state lives in GeneratorState (generator_state.h).
};

}  // namespace cp3
