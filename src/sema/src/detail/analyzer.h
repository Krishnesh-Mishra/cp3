// =============================================================================
// src/sema/src/detail/analyzer.h - PRIVATE declaration of the sema implementation.
//
// Declares `Analyzer`, the class that owns all sema state and does the actual
// name resolution + type checking. The frozen public boundary stays in
// `cp3/sema.hpp` (class `SemanticAnalyzer`), which is a thin shell that builds
// an `Analyzer` and runs it.
//
// Method definitions are grouped by concern across the module's translation
// units (STYLE.md §8):
//
//   semantic_analyzer.cpp   entry + top-level orchestration
//   support/scopes.cpp      scope/declaration tables, builtins, hoisting
//   support/declarations.cpp declaration/publishing passes (vars, patterns, sigs)
//   support/symbols.cpp     SymbolInfo/FunctionInfo/nodeTypes publishing
//   checks/type_check.cpp   type resolution, widening, shapes
//   checks/assignability.cpp assignability + object-diff diagnostics
//   checks/expr_check.cpp   primary expression inference
//   checks/member_check.cpp member/index/call inference
//   checks/call_check.cpp   call inference + overload resolution
//   checks/generic_check.cpp generic function substitution/inference
//   checks/ops_check.cpp    operator expression inference
//   checks/stmt_check.cpp   statements, control flow, return analysis
//   checks/banned.cpp       banned-pattern diagnostics (delete/arguments/for-in/any)
//   checks/std_check.cpp    std-namespace dispatch + `String(x)`
//   checks/enum_check.cpp   the enum declaration model (spec 04)
//   support/docs.cpp        the doc-comment reader (JSDoc-style comments)
//   src/std/<family>/sema.cpp per-family std member tables (math / path / os /
//                           process / console / JSON)
//   src/language/typed-arrays/sema.cpp the JS-compat typed-array family (D69)
//   checks/parallel_check.cpp      parallel.* capture safety: statements + hook
//   checks/parallel_expr_check.cpp parallel.* capture safety: expressions + scopes
//
// This header is implementation detail: it lives under `src/sema/src/detail/` and is
// never included by another module (STYLE.md §3).
// =============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cp3/core/analysis.hpp"
#include "cp3/core/ast.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/host/native_bindings.hpp"
#include "cp3/host/options.hpp"
#include "cp3/sema.hpp"
#include "cp3/std_surface.hpp"
#include "detail/enums.h"
#include "detail/scopes.h"

namespace cp3 {

// One argument of a native call: the parameter it is checked against, the
// argument's inferred type, its 1-based position and where it was written.
struct NativeArgSite {
    const NativeParam* param = nullptr;
    Type type;
    std::size_t position = 0;
    SourceSpan span{};
};

// The sema implementation. One instance per `SemanticAnalyzer::analyze` call;
// it owns the scope stack, the private shape/signature tables and the
// references to the sink + result it publishes into.
class Analyzer {
public:
    Analyzer(DiagnosticSink& sink, SemaResult& out,
             const CompileOptions& options = CompileOptions{},
             const ImportedBindings* imports = nullptr)
        : sink_(sink), out_(out), options_(options), imports_(imports) {
        shapes_[kAmbientLabel] = Shape{};
        shapes_[kAmbientLabel].open = true;
    }
    // Top-level orchestration: builtins + program body (semantic_analyzer.cpp).
    void run(Program& program);
    // Stage 1: cycle-capability analysis over class field types.
    void computeCycleCapable();
    // Stage 1.5: a class that implements an interface must declare every
    // member the interface requires, with a type the interface accepts.
    void checkInterfaceConformance();
    // Stage 1.7: report unused imports (CP3307) - a module's imports that
    // were never referenced anywhere in the module body.
    void checkUnusedImports(Program& program);
    // The whole-program reference graph behind the automatic cycle
    // collector (detail/cycle_analysis.h): the strongly connected components
    // and the cycle-capable verdict per class.
    void computeCycleComponents();
    std::unordered_set<std::string> cycleCapableClasses_;

    // The narrowing entry for `if (bus.isValidEventName(x))`: the checked
    // identifier narrows to the union of the map's declared event keys in the
    // true branch (v0.2.4).
    struct EventNameNarrowing {
        std::string name;
        Type type;
    };

    // Slice A: the flattened shape of a (possibly nested) union for the
    // performance-cost gate: its non-nullish parts and nullish flavors.
    struct PerfHeteroInfo {
        std::vector<Type> nonNullish;
        bool hasNull = false;
        bool hasUndefined = false;
        bool grandfathered = false;
    };

    // Slice A: snapshot taken at a loop head (stmt_check.cpp) so narrowed
    // views of bindings declared outside the loop widen to their declared
    // types for the body and the pre-loop views are restored afterwards.
    struct LoopWidenState {
        std::unordered_map<std::uint32_t, Type> savedByKey;
        std::unordered_map<std::string, Type> savedMembers;
        std::vector<std::unordered_map<std::string, Type>> savedScopeTypes;
        std::size_t scopeDepth = 0;
    };

private:
    // --- diagnostics ----------------------------------------------------------
    // Anchors diagnostics to column 1 of the offending node's begin line (D2).
    SourceSpan anchorSpan(const SourceSpan& s) const;
    void report(const char* code, const SourceSpan& span, std::string message);
    // Reports at the exact span (columns preserved). Reserved for diagnostics
    // that name a sub-expression whose column is part of the contract, such
    // as the `parseTo` callee in a literal-source fit check.
    void reportAt(const char* code, const SourceSpan& span, std::string message);
    // A warning-level diagnostic: rendered as a squiggle but does not count
    // against the compile gate (warningCount() != 0 does not fail a build).
    void reportWarning(const char* code, const SourceSpan& span, std::string message);
    // ----- suggestions for the arithmetic/width diagnostics --------------------
    // `number` (or the native width of the other side) is what the mixed
    // arithmetic rule actually wants; name the conversion with the source text
    // the user sees so the fix is copy-pastable.
    std::vector<std::string> mixedMathHints(const BinaryExpr* be,
                                            const Type& l, const Type& r) const;
    std::string sourceSlice(const Expr* e) const;
    // CP3411-family diagnostic: suggestion when available, plain report otherwise.
    void reportOrSuggest(const char* code, const SourceSpan& span,
                         const BinaryExpr* be, const Type& l, const Type& r,
                         std::string message);
    // Like report(), plus `help:` entries for the pretty renderer.
    void reportSuggestive(const char* code, const SourceSpan& span,
                          std::string message,
                          std::vector<std::string> suggestions,
                          std::optional<DiagnosticEdit> edit = std::nullopt);
    // CP3301 for an unresolved name, with suggestions.
    void reportUndefinedName(const SourceSpan& span, const std::string& name);
    // CP3305 for a miss on a known receiver.
    void reportMemberMiss(const std::string& receiver, const std::string& prop,
                          const SourceSpan& span,
                          const std::vector<std::string>& candidates);
    // Every name bound in the current scope stack (suggestion candidates).
    std::vector<std::string> visibleNames() const;
    // --- banned patterns (banned.cpp) ----------------------------------------
    void checkBannedAny(const SourceSpan& span);
    void reportBannedArguments(const SourceSpan& span);
    void checkBannedDelete(const SourceSpan& span);
    // Reports CP3805 when a `for...in` target is a fixed-shape plain object.
    void checkBannedForIn(const Type& right, const SourceSpan& span);

    // --- scopes + hoisting (scopes.cpp) --------------------------------------
    // `restoreFlow` marks a scope that forks the flow (an `if` arm, the
    // right operand of `??`): the identifier narrowings it established are
    // undone when it closes. A block scope continues the same flow and keeps
    // them.
    void pushScope(bool restoreFlow = false);
    void popScope();
    bool lookup(const std::string& name, Binding& out,
                bool countAsUse = true) const;
    // Declares a binding in the current scope; reports CP3303 on a duplicate.
    void declareBinding(const std::string& name, const Type& type,
                        const SourceSpan& span, const BindingSpec& spec = {});
    void declareAmbient(const std::string& name, const SourceSpan& span,
                        std::uint32_t nodeId);
    // Declares a resolved cross-module import with its exported type/signature.
    void declareImported(const std::string& name, const ImportedBinding& binding,
                         const SourceSpan& span, std::uint32_t nodeId);
    // The exported name `local` is bound to, resolving a named std-import alias
    // (`import { Map as M } from "std/collections"` -> M resolves to "Map").
    // Any other spelling resolves to itself.
    std::string importedName(const std::string& local) const;
    void overrideBinding(const std::string& name, const Type& type,
                         const SourceSpan& span);
    void declareBuiltins();
    void hoistType(Stmt& s);
    // Registers the *name* of every type declaration in the block before any
    // body resolves, so an annotation may name a sibling declared later in
    // the same block regardless of hoist order.
    void placeholderTypeDecl(Stmt& s);
    void hoistFunction(FunctionDeclaration& fn);
    void hoistVars(StmtList& body);
    void hoistVarsIn(Stmt& s);
    void hoistVarBody(StmtPtr& body);
    void registerTypeParams(TypeParamList& typeParams);
    // Generic class scopes: save/restore type parameter names.
    using TypeParamScope =
        std::vector<std::pair<std::string, std::optional<Type>>>;
    void enterClassTypeParams(const TypeParamList& typeParams,
                              TypeParamScope& saved);
    void leaveClassTypeParams(const TypeParamScope& saved);
    // Substitute instantiation arguments for class type parameters.
    Type substituteClassTypeParams(const Type& t, const ClassInfo& ci,
                                   const std::vector<Type>& args) const;
    // --- declarations (declarations.cpp) -------------------------------------
    FuncSig buildSig(const std::string& name, ParamList& params, TypePtr& retType,
                     const SourceSpan* spanForTypeParams);
    void declareVariableDeclaration(VariableDeclaration& vd);
    void declareDeclarator(VariableDeclarator& d, VarKind kind);
    bool isMixedArray(const Type& t) const;
    void checkArrayLiteral(ArrayLiteral& lit, const Type& target);
    void declarePattern(Node* id, const Type& type, bool isConst,
                        std::uint32_t declNodeId, bool isVar = false);
    void declareRestPattern(RestElement& re, const Type& type, bool isConst,
                            std::uint32_t declNodeId);
    void declareArrayPattern(ArrayPattern& ap, const Type& type, bool isConst,
                             std::uint32_t declNodeId);
    void declareObjectPattern(ObjectPattern& op, const Type& type, bool isConst,
                              std::uint32_t declNodeId);
    void declareForBinding(Node* left, const Type& elemType);
    void analyzeImport(ImportDeclaration& d);
    void registerInterface(InterfaceDeclaration& i);
    // A generic interface's members and type parameters (D26): every use
    // substitutes its type arguments into the members.
    struct GenericInterface {
        std::vector<Field> fields;
        bool open = false;
        bool hasIndex = false;
        Type indexType;
        std::vector<std::string> typeParams;
    };
    // A type alias declares a compile-time name for a type (declarations.cpp).
    void declareTypeAlias(TypeAliasDeclaration& t);
    // The aliased type of `name`, with `args` substituted for the alias's own
    // type parameters.
    Type resolveTypeAlias(const std::string& name,
                          const std::vector<Type>& args) const;
    // The type `t` with the type arguments `args` substituted for the type
    // parameters `names` (the parameter at the same position).
    Type substituteTypeParams(const Type& t,
                              const std::vector<std::string>& names,
                              const std::vector<Type>& args) const;
    // The instantiated shape of a generic interface (D26).
    Type resolveGenericInterface(const std::string& name,
                                 const std::vector<Type>& args);
    // The primitive a type name spells; false when the name is not one.
    bool primitiveTypeOf(const std::string& name, Type& out,
                         const SourceSpan& span);
    // The closed-world type query resolvers (v0.2.6). Each caches its result
    // in `typeQueryCache_` so a double-resolved annotation reports once.
    Type resolveTypeofType(TypeofType& tt);
    Type resolveKeyofType(KeyofType& tt);
    Type resolveIndexedAccessType(IndexedAccessType& tt);
    // The enumerable member set of a statically closed shape, in declaration
    // order (D44). Handles object shapes, classes (instance members), enums
    // and type parameters with a `extends` constraint. False when the shape is
    // not closed (open index signature, ambient object, unknown, a nominal
    // class the unit does not know, a union, a tuple).
    bool closedMembersOf(const Type& t, std::vector<Field>& out,
                         unsigned depth = 0);
    // `keyof T`: the union of the member-name literal types of a closed T.
    // Reports CP3620 (message contains "closed") and returns an error type
    // when the shape is not closed.
    Type closedKeyUnion(const Type& t, const SourceSpan& span, unsigned depth = 0);
    // `T[K]` on a single closed member type: the union of the selected
    // property types (declaration order of K's literals). Reports CP3622
    // (key not a subtype of keyof T) and returns an error type on failure.
    Type selectIndexedMembers(const std::vector<Field>& members,
                              const std::vector<std::string>& keyLits,
                              const Type& object, const SourceSpan& span);
    // Enum declaration model (enum_check.cpp).
    void registerEnum(EnumDeclaration& e);

    // --- classes (class_check.cpp) -------------------------------------------
    // Resolve class declarations into member tables before the body pass.
    void resolveClasses(StmtList& body);
    void resolveClass(ClassDeclaration& c, bool publishBinding = true,
                      const std::string& importedName = {});
    void collectClassMembers(const ClassDeclaration& c, ClassInfo& info);
    void collectClassMember(ClassMember& m, ClassInfo& info);
    void collectClassProperty(PropertyDeclaration& p, ClassInfo& info);
    void collectClassMethod(MethodDeclaration& md, ClassInfo& info);
    const ClassInfo* findClass(const std::string& name) const;
    // The nearest class in `ci`'s base chain that declares a constructor
    // (including `ci` itself), or nullptr when no class in the chain has one.
    // A derived class without its own constructor inherits this signature.
    const ClassInfo* constructorOwner(const ClassInfo& ci) const;
    const ClassMemberInfo* findClassMember(const ClassInfo& ci,
                                           const std::string& name) const;
    const ClassMemberInfo* findClassMemberChain(
        const ClassInfo& ci, const std::string& name, const ClassInfo** owner) const;
    bool classIsOrDerivesFrom(const ClassInfo& ci, const std::string& base) const;
    bool classAccessAllowed(const ClassInfo& owner, const ClassMemberInfo& m) const;
    // True when `name` is a static member of `className` (an unresolved or
    // unknown class reports false). Used to reject static access through an
    // instance receiver.
    bool classStaticMember(const std::string& className, const std::string& name) const;
    // True when `receiver` names the class itself (the class reference),
    // false when it's an instance or some other value. Used to gate static
    // access through a receiver to the class's own table.
    bool staticLikeReceiver(const Type& cls, const Expr& receiver);
    bool memberImplementedInClass(const ClassInfo& ci,
                                  const std::string& name) const;
    Type classMemberType(const ClassMemberInfo& m) const;
    // Member access on a user-class instance: privacy/weak/CP3305/CP3802 (15).
    Type userClassMember(const Type& cls, const std::string& prop,
                         const SourceSpan& span);
    void checkAbstractConformance(const ClassDeclaration& c,
                                  const ClassInfo& ci);
    void checkClassHierarchy(const ClassDeclaration& c, const ClassInfo& ci);
    void checkClassBodies(ClassDeclaration& c);
    // Spec §15 (v0.2.2): a class field without an initializer must be assigned
    // somewhere (or marked `!:`); otherwise the class may not be constructed.
    void checkDefiniteAssignment(const ClassDeclaration& c, const ClassInfo& ci);
    void checkClassMemberBody(ClassMember& m);
    void analyzeMethodBody(MethodDeclaration& md);
    void analyzeCtorBody(ConstructorDeclaration& cd);
    void analyzeAccessorBody(AccessorDeclaration& ad);
    Type thisType() const;
    // True when `t` is the built-in Error class or a user class deriving from
    // it. Only such a value may be thrown (v0.2 Error model).
    bool isErrorType(const Type& t) const;
    // --- classes: conformance + `new` (class_conform_check.cpp) --------------
    Type inferUserConstruct(Identifier& id, Binding& b, NewExpr& n);
    // `super(...)` in a derived constructor: checks the arguments against the
    // nearest base constructor and marks the frame as having called it.
    Type inferSuperCall(CallExpr& call, Identifier& id);
    // The callable form of the built-in Error constructors (`Error("x")`).
    Type inferErrorCall(CallExpr& call, Identifier& id, Binding& b,
                        const ClassInfo& ci);
    bool functionTypesEquivalent(const Type& a, const Type& b);
    // Structural class -> object/interface conformance (spec 15).
    bool classConformsToShape(const ClassInfo& ci, const Type& to);
    // Fresh object literal -> class conformance (excess-property rule).
    bool literalConformsToClass(const Type& from, const ClassInfo& ci,
                                bool fresh);
    bool emitClassAssignDiff(const Type& from, const Type& to,
                             const SourceSpan& span, bool fresh);
    bool emitClassToShapeDiff(const ClassInfo& ci, const Type& to,
                              const SourceSpan& span);
    bool emitLiteralToClassDiff(const Type& from, const ClassInfo& ci,
                                const SourceSpan& span, bool fresh);

    // --- type resolution + shapes (type_check.cpp) ---------------------------
    Shape* shapeOf(const Type& t);
    Type makeObjectType(std::vector<Field> fields, bool open, bool tuple,
                        std::vector<Type> tupleElems, Type indexType = Type{},
                        bool hasIndex = false);
    // The source's shape minus the properties a pattern named: the type of a
    // rest object binding (TypeScript's Omit). `unknown` when the source has
    // no enumerable shape (an open shape, a class, a primitive).
    Type omitShape(const Type& source, const std::vector<std::string>& named);
    const Field* findField(const Shape* shape, const std::string& name) const;
    Type resolveType(TypeNode& node);
    Type resolveTypeInner(TypeNode& node);
    Type resolveNamedType(NamedType& nt);
    Type resolveUnionType(UnionType& ut);
    Type resolveArrayType(ArrayType& at);
    Type resolveTupleType(TupleType& tt);
    Type resolveFunctionType(FunctionType& ft);
    Type resolveObjectType(ObjectType& ot);
    Type resolvePrefixedType(PrefixedType& pt);
    // The native default of an un-annotated literal binding (v0.3.0 §3.2):
    // `defaultLiteralType` plus the CP3401 diagnostic a literal above u128
    // gets.
    Type defaultLiteralTypeFor(const Type& t, const SourceSpan& span);
    // The Slice A heterogeneous-union/array gate (native_types.cpp): a
    // direct UnionType annotation with >= 2 non-nullish parts needs a
    // performance acknowledgement unless grandfathered; marks `result`
    // perfAcked when an acknowledgement satisfies it.
    void rejectNativeUnion(Type& result, const SourceSpan& span);
    // The flattened hetero shape of `t` (union/nullable parts spliced).
    PerfHeteroInfo perfHeteroInfoFor(const Type& t) const;
    // Grandfathered shapes never need an acknowledgement: the tagged
    // native-import permutation, and the {f64,string,bool}-family shapes
    // (>= 2 distinct families, at most one nullish flavor).
    bool perfIsGrandfathered(const Type& original,
                             const PerfHeteroInfo& info) const;
    bool configAllowsPerfCost(const std::string& category) const;
    // True when the line immediately above `span`'s line carries
    // `@allowPerfCost("<category>")`; also reports unknown directive
    // categories in `span`'s file (CP3424, once per directive line).
    bool perfDirectiveSatisfies(const SourceSpan& span,
                                const std::string& category);
    void reportUnknownPerfDirectives(const SourceFile& file);
    void emitPerfCostError(const Type& shownType, const SourceSpan& span,
                           const std::string& category,
                           const PerfHeteroInfo& info);
    void emitPerfDuplicateError(const Type& first, const Type& second,
                                const std::string& spelling,
                                const SourceSpan& span);
    void emitPerfBothNullishError(const Type& shownType,
                                  const SourceSpan& span);
    // Post-substitution acknowledgement check for an expanded type
    // (generic alias/function instantiation, alias used as an array
    // element): emits CP3422/CP3423 when no acknowledgement covers the
    // hetero shape `result` now has, and marks it perfAcked when one does.
    void requirePerfAckForExpandedType(Type& result, const SourceSpan& span,
                                       bool unwrapArrays,
                                       const std::string* aliasName = nullptr);
    // CP3411 when a numeric literal fits more than one native-integer
    // alternative of a hetero-requiring union target (native_types.cpp).
    void checkAmbiguousNumericLiteral(const Type& literal, const Type& target,
                                      const SourceSpan& span);
    Type resolveLiteralType(LiteralType& lt);
    void addPropertySignature(std::vector<Field>& fields, bool& open,
                              PropertySignature& ps);
    void addIndexSignature(std::vector<Field>& fields, Type& indexType,
                           bool& hasIndex, IndexSignature& is);
    void addMethodSignature(std::vector<Field>& fields, bool& open,
                            MethodSignature& ms);
    std::string keyName(Expr* key) const;
    // A class member's name: "" when the key is a computed name that is not a
    // literal (a cp3 class has a fixed set of members).
    std::string classMemberName(Expr* key, bool computed);
    // The argument types of a `new` call; a spread argument's type is unknown.
    void inferNewArgs(const ExprList& args, std::vector<Type>& types,
                      std::vector<bool>& spread, const std::vector<Type>& targets = {});
    void resolveParamSig(Parameter& p, std::vector<Type>& out);
    Type nullableIf(bool cond, const Type& t);
    Type withoutMember(const Type& t, const Type& remove);
    // Filters a union (or nullable) to the members whose typeof answer is
    // `kind`; when `inverted` is true keeps the members whose answer is NOT
    // `kind`. A non-union is returned when it (individually) matches; the
    // other side returns `Type::never` so the branch can be dropped.
    Type selectByTypeof(const Type& t, std::string_view kind, bool inverted);
    // --- assignability (assignability.cpp) -----------------------------------
    bool wouldAccept(const Type& from, const Type& to, bool freshLiteral);
    bool objectAccepts(const Type& from, const Type& to, bool fresh);
    void checkAssign(const Type& from, const Type& to, const SourceSpan& span,
                     bool freshLiteral);
    bool emitObjectDiff(const Type& from, const Type& to, const SourceSpan& span,
                        bool fresh);

    // --- primary expressions (expr_check.cpp) --------------------------------
    Type typeOfExpr(Expr& e);
    Type inferExpr(Expr& e);
    Type inferTemplate(TemplateLiteral& tl);
    Type inferIdentifier(Identifier& id);
    Type inferArray(ArrayLiteral& al);
    Type inferForTarget(Expr& expr, const Type& target);
    Type inferObject(ObjectLiteral& ol, const Type* target = nullptr);
    Type inferNew(NewExpr& n);
    Type inferAwait(AwaitExpr& a);
    Type inferRange(RangeExpr& r);
    Type inferAs(AsExpr& a);
    Type inferNonNull(NonNullExpr& n);
    Type inferWeak(WeakExpr& w);
    Type inferSpread(SpreadElement& sp);
    Expr* dynamicExpr(Node& n);
    Type inferArrow(ArrowFunction& arrow);
    void buildArrowParamTypes(ArrowFunction& arrow, std::vector<Type>& params,
                              std::vector<bool>& optional,
                              const Type* contextualType = nullptr);
    void declareArrowParams(ArrowFunction& arrow, const std::vector<Type>& params);
    Type inferArrowReturn(ArrowFunction& arrow, const std::vector<Type>& params);
    // --- member / index / call expressions (member_check.cpp) ----------------
    Type inferMember(MemberExpr& m);
    Type memberOf(const Type& ot, const std::string& prop, const SourceSpan& span,
                  bool optional);
    // Promise members (spec §14): `.then`/`.catch`/`.catchError`/`.finally`.
    Type promiseMemberOf(const Type& ot, const std::string& prop);
    Type memberOfProbe(const Type& ot, const std::string& prop,
                       const SourceSpan& span);
    // The builtin EventEmitter member table (D74, spec 14); a miss is CP3305.
    Type eventEmitterMember(const std::string& prop, const SourceSpan& span);
    Type arrayMember(const Type& arr, const std::string& prop);
    // v0.3.0 §3.5: a native-mode array/string/typed-array index must be an
    // integer type. Reports CP3411 for a `number`/float index.
    void checkNativeIndexType(const IndexExpr& ix);
    // Enum member access (`Color.Green`, spec 04; checks/enum_check.cpp).
    Type enumMember(const Type& ot, const std::string& prop, const SourceSpan& span);
    Type stringMember(const std::string& prop);
    // f64 formatting methods (`toFixed`, `toString`, ...). The `Number`
    // facade statics were removed; only instance methods remain.
    Type numberMember(const std::string& prop);
    // Ambient std namespaces and the `String(x)` global.
    std::optional<Type> stdNamespaceMember(const std::string& ns,
                                           const std::string& prop);
    std::optional<Type> mathMember(const std::string& prop);
    std::optional<Type> pathMember(const std::string& prop);
    std::optional<Type> osMember(const std::string& prop);
    std::optional<Type> processMember(const std::string& prop);
    // Documented `process` shapes (`$process:` markers).
    Type processObjectType(const std::string& name);
    // Promise settlement / resolver records (`$settled` / `$withResolvers`).
    // The records are registered as fixed shapes in the member table, so
    // member reads type normally (member_check.cpp).
    Type promiseSettledRecordType(const Type& value);
    Type promiseWithResolversRecordType(const Type& value);
    // The combinator operand: the array's element type (or the unwrapped value
    // type). Private because typeOfExpr is.
    Type combinatorOperandValue(CallExpr& call, const std::string& prop);
    std::optional<Type> envMember(const std::string& prop);
    std::optional<Type> consoleMember(const std::string& prop);
    std::optional<Type> jsonMember(const std::string& prop);
    Type jsonStreamParserType(const Type& elem);
    // Native std modules; nullopt keeps the ambient shape.
    std::optional<Type> cryptoMember(const std::string& prop);
    std::optional<Type> networkMember(const std::string& prop);
    // std/date statics and instance members.
    std::optional<Type> dateMember(const std::string& prop);
    std::optional<Type> urlMember(const std::string& prop);
    Type inferUrlConstruct(const std::string& name, ExprList& args,
                           const SourceSpan& span);
    Type urlClassMember(const Type& recv, const std::string& prop,
                        const SourceSpan& span);
    std::optional<Type> timeMember(const std::string& prop);
    std::optional<Type> timeInstanceMember(const Type& recv,
                                           const std::string& prop);
    std::optional<Type> hashMember(const std::string& prop);
    std::optional<Type> readlineMember(const std::string& prop);
    std::optional<Type> dnsMember(const std::string& prop);
    bool tryInferDnsCall(CallExpr& call, const Identifier& id, Type& out);
    bool tryInferDnsMemberCall(CallExpr& call, MemberExpr& m, Type& out);
    Type webserverObjectType(const std::string& name);
    std::optional<Type> webserverObjectMember(const Type& recv,
                                            const std::string& prop);
    std::optional<Type> webserverRequestMember(const Type& recv,
                                             const std::string& prop);
    std::optional<Type> dateInstanceMember(const Type& recv,
                                           const std::string& prop);
    // RegExp value members (`test`/`match`/`exec`/`source`/`flags`).
    std::optional<Type> regexInstanceMember(const Type& recv,
                                            const std::string& prop);
    // RegExp probe; a miss is CP3305.
    Type memberOfRegex(const Type& recv, const std::string& prop,
                       const SourceSpan& span);
    std::optional<Type> fsMember(const std::string& prop);
    // std/fs `FileStats` fields; nullopt keeps ambient fallthrough.
    std::optional<Type> fsReceiverMember(const Type& recv,
                                         const std::string& prop);
    // `fs.readdir` / `fs.readdirSync` call-site result typing
    // (src/std/fs/sema.cpp): string[] vs Dirent[] from the options
    // argument, with the union as the documented fallback.
    bool tryInferFsMemberCall(CallExpr& call, MemberExpr& m, Type& out);
    // std/io fd readiness and poll helper.
    std::optional<Type> ioMember(const std::string& prop);
    // std/io call-site typing (src/std/io/sema.cpp): options shapes,
    // fromCallback/runBlocking generic inference and the capture-free
    // worker check.
    bool tryInferIoMemberCall(CallExpr& call, MemberExpr& m, Type& out);
    // std/concurrency `SharedResource<T>` (src/std/concurrency/sema.cpp):
    // the constructor statics (`create` / `getOrCreate`) and the handle
    // member surface (`release`, adapters, forwarded T methods).
    std::optional<Type> sharedResourceCtorMember(const std::string& prop);
    std::optional<Type> sharedResourceHandleMember(const Type& ot,
                                                   const std::string& prop,
                                                   const SourceSpan& span);
    bool tryInferSharedResourceCall(CallExpr& call, MemberExpr& m, Type& out);
    void registerSharedMemoryImportTypes(const ImportDeclaration& decl);
    void registerMessagingImportTypes(const ImportDeclaration& decl);
    bool declareMessagingImport(const ImportDeclaration& decl, const ImportSpecifier& spec);
    Type inferMessagingNew(NewExpr& expr, const Type& ctor);
    Type resolveMessagingType(const Type& nominal, std::vector<Type> args, const SourceSpan& span);
    std::optional<Type> messagingMember(const Type& receiver, const std::string& prop, const SourceSpan& span);
    bool tryInferMessagingCall(CallExpr& call, MemberExpr& m, Type& out);
    bool declareSharedMemoryImport(const ImportDeclaration& decl,
                                  const ImportSpecifier& specifier);
    Type inferSharedMemoryNew(NewExpr& expr, const Type& ctor);
    bool tryInferAtomicsCall(CallExpr& call, MemberExpr& member, Type& out);
    bool tryInferSharedResourceHandleCall(CallExpr& call, MemberExpr& m,
                                          Type& out);
    bool tryInferStringBuiltin(CallExpr& call, const Identifier& id, Type& out);

    // --- std/network (src/std/network/sema.cpp) ------------------------------
    // One documented shape per network member.
    Type networkObjectType(const std::string& name);
    // Documented marker field reads keep their declared type.
    std::optional<Type> networkObjectMember(const Type& recv,
                                            const std::string& prop);
    // Named-import call sites: `fetch(...)` / `createServer()`.
    bool tryInferNetworkCall(CallExpr& call, const Identifier& id, Type& out);
    // D79 options check for `createServer(options?)`: reports CP3401 for an
    // invalid shape/value and returns true when the call opts into scale mode
    // (a `threads` value that is not the literal 1).
    void checkCreateServerOptions(CallExpr& call);
    void checkCompressionOptions(CallExpr& call);
    // `tls({...})` / `createServer({tls: {...}})` options validation: walks
    // the literal, checks the key set and the string shapes, reports the
    // first problem (see validateTlsOptionsLiteral in src/std/network).
    void validateTlsOptionsLiteral(const ObjectLiteral& options, const SourceSpan& span);
    // The generic instance member (`res.json<T>()` / `req.json<T>()`): the
    // explicit T substitutes into Promise<T>, matching `JSON.parse<T>`.
    bool tryInferNetworkMemberCall(CallExpr& call, MemberExpr& m, Type& out);
    // `new WebSocket(url)` / `new WebSocketServer({ port })`; unknown -> unknown.
    Type inferNetworkConstruct(const std::string& name, ExprList& args,
                               const SourceSpan& span);
    Type inferIndex(IndexExpr& ix);
    Type indexOf(const Type& ot, IndexExpr& ix);
    Type indexOfProbe(const Type& ot, IndexExpr& ix);
    Type indexOfObject(const Type& ot, IndexExpr& ix);
    Type tupleIndexAt(const Shape& sh, IndexExpr& ix);
    Type inferCall(CallExpr& call);
    bool tryTimerBuiltinCall(CallExpr& call, const Identifier& id, Type& out);
    bool tryInferCoercionBuiltin(CallExpr& call, const Identifier& id, Type& out);
    bool tryInferBase64Builtin(CallExpr& call, const Identifier& id, Type& out);
    bool tryInferParseToBuiltin(CallExpr& call, const Identifier& id, Type& out);
    bool tryInferCloneBuiltin(CallExpr& call, const Identifier& id, Type& out);
    bool textIsNumber(const std::string& text, double& value);
    void reportUndefinedCall(CallExpr& call, Identifier& id);
    bool tryInferJsonCall(CallExpr& call, MemberExpr& m, Type& out);
    // `Object.keys` / `.values` / `.entries` over a statically known object
    // shape (src/std/object/sema.cpp).
    bool tryInferObjectCall(CallExpr& call, MemberExpr& m, Type& out);
    bool tryInferPromiseStaticCall(CallExpr& call, MemberExpr& m, Type& out);
    // `Map.groupBy(list, callback)` (src/std/collections/sema.cpp).
    bool tryInferCollectionsStaticCall(CallExpr& call, MemberExpr& m, Type& out);
    // Date zero-arg getters called as methods (src/std/date/sema.cpp).
    bool tryInferDateMemberCall(CallExpr& call, MemberExpr& m, Type& out);
    // `Math.<fn>(args)` with native-argument result typing (src/std/math/sema.cpp).
    bool tryInferMathCall(CallExpr& call, MemberExpr& m, Type& out);
    // `Error.captureStackTrace(error, fn?)` (src/std/object/sema.cpp).
    bool tryInferErrorStaticCall(CallExpr& call, MemberExpr& m, Type& out);
    // `env.get<T>`: explicit T, else `{ default }`, else `string`.
    bool tryInferEnvCall(CallExpr& call, MemberExpr& m, Type& out);
    // Member-call inference chain (JSON, Promise, env, family, Buffer).
    bool tryInferMemberCall(CallExpr& call, MemberExpr& m, Type& out);
    // Typed `EventEmitter<Events>` handler: argument checking and contextual
    // typing against the Events map (v0.2.4). Returns true when the receiver
    // is an EventEmitter with a map and the call was handled here.
    bool tryInferEventEmitterCall(CallExpr& call, MemberExpr& m, Type& out);
    // One event in the map: its listener signature (from the named member or
    // the index signature). Type::unknown() when the event doesn't exist;
    // void() when the map is the untyped empty map.
    Type eventMapListenerFor(const Type& map, const std::string& event,
                             const SourceSpan& span);
    // The proven literal values of an event-name expression: a string
    // literal, a literal-typed binding, or an all-literal union.
    std::optional<std::vector<std::string>> eventNameLiteralValues(Expr& first);
    // Contextual function type for an `onAny` handler: the event name string
    // followed by the index signature's parameter slots.
    Type onAnyContextType(const Shape* mapShape);
    // Narrowing entry for `if (bus.isValidEventName(x))`: the checked
    // identifier narrows to the union of the map's declared event keys.
    std::optional<EventNameNarrowing> detectEventNameNarrowing(
        Expr& cond);
    // The annotated parameters of a listener must agree with the map's
    // listener signature; the handler may not exceed the map's arity.
    void checkListenerAnnotations(const ArrowFunction& arrow,
                                  const Type& fn,
                                  const SourceSpan& span);
    void inferArgs(CallExpr& call);
    void sigFromFunctionType(const Type& ct, FuncSig& localSig);
    void inferArg(Expr* a);
    void checkArgs(const FuncSig& sig, CallExpr& call);
    // The signature the call's arguments are checked against.
    const FuncSig* callSig(const CallExpr& call, const Type& ct,
                           FuncSig& localSig);
    // The element type a spread argument carries, checked against the
    // parameters it reaches.
    void checkSpreadArg(const FuncSig& sig, Expr* a, std::size_t index);
    // The signature of the class method a member call names (the rest flag and
    // the optional parameters live in the class member table, not in the
    // function type the member read yields).
    const FuncSig* classMemberSig(const MemberExpr& m, FuncSig& scratch);
    // A type argument list on a non-generic callee is a type error
    // (generic_check.cpp).
    void checkTypeArgs(const FuncSig& sig, CallExpr& call);
    std::string arityText(std::size_t required, std::size_t maxArgs,
                          bool rest) const;
    // --- generic functions (generic_check.cpp) -------------------------------
    // Resolves a call to a generic function (spec §16): explicit type arguments
    // are checked against the constraints, the rest are inferred, then the
    // substituted signature runs the ordinary arity/assignability check.
    Type inferGenericCall(CallExpr& call, const FuncSig& sig);
    // Replaces every type-parameter leaf of `t` by its binding in `subst`.
    Type substituteType(const Type& t,
                        const std::unordered_map<std::string, Type>& subst);
    // Binds the type parameters of `param` from the argument type `arg`
    // (structural: arrays, tuples, class type arguments). Never fails; a
    // mismatch surfaces later through the substituted parameter check.
    void unifyParam(const Type& param, const Type& arg,
                    std::unordered_map<std::string, Type>& subst);

    // --- overload resolution (member_check.cpp) ------------------------------
    // Overload resolution for a callee naming an overload set.
    Type inferOverloadCall(CallExpr& call, const Binding& binding,
                           Identifier& id);
    void collectArgTypes(CallExpr& call, std::vector<Type>& out,
                         bool& hasSpread);
    bool overloadViable(const FuncSig& sig, const std::vector<Type>& argTypes,
                        bool hasSpread);

    // --- the JS-compat typed-array family (src/language/typed-arrays/sema.cpp) ----
    // Family constructors and nominal types (D69); codegen owns the C++.
    Type inferFamilyConstruct(const std::string& cls, const TypeList& typeArgs,
                              ExprList& args, const SourceSpan& span);
    // Family call/member typing.
    Type inferCallOrFamily(CallExpr& call);
    bool tryInferFamilyMethodCall(CallExpr& call, MemberExpr& member, Type& out);
    Type inferArrayConstruct(const ExprList& args,
                             const std::vector<Type>& types,
                             const SourceSpan& span);
    Type inferBufferConstruct(const std::string& cls, const ExprList& args,
                              const std::vector<Type>& types,
                              const SourceSpan& span);
    Type inferDataViewConstruct(const ExprList& args,
                                const std::vector<Type>& types,
                                const SourceSpan& span);
    Type inferTypedViewConstruct(const std::string& cls, const ExprList& args,
                                 const std::vector<Type>& types,
                                 const SourceSpan& span);
    bool tryInferArrayStaticCall(CallExpr& call, MemberExpr& m, Type& out);
    bool tryInferFillCall(CallExpr& call, MemberExpr& m, Type& out);
    // Array `map`/`reduce` result types.
    bool tryInferArrayCall(CallExpr& call, MemberExpr& m, Type& out);
    // The typed `parallel.for` / `parallel.reduce` call forms: the closure's
    // parameter types come from the range (induction = `number`) and the
    // initial accumulator's value type.
    bool tryInferParallelMemberCall(CallExpr& call, MemberExpr& member,
                                    Type& out);
    Type typedArrayMember(const Type& recv, const std::string& prop);
    Type bufferMember(const Type& recv, const std::string& prop);
    Type dataViewMember(const std::string& prop);
    Type typedIndexRead(IndexExpr& ix);
    // Typed-array proof machinery (src/language/typed-arrays/sema_index.cpp): the
    // constant-value and length helpers, the in-range proof for an index, and
    // the for-loop induction analysis that feeds it.
    std::optional<double> constantNumber(const Expr& e) const;
    std::optional<double> knownTypedLength(const Expr& e) const;
    bool typedIndexProvedInRange(const IndexExpr& ix) const;
    // Pattern recognized by analyzeFor: `for (let i: i64 = 0; i < N; ...)`
    // whose body does not write `i`. Returns {name, exclusive upper bound}.
    struct IndexRangeFact {
        std::string induction;
        double upper = 0.0;
    };
    std::optional<IndexRangeFact> forLoopRange(ForStatement& stmt);
    // True for the `Array(n)` length form (family owns its element type).
    bool checkArrayCtorDeclarator(const VariableDeclarator& d, bool hasAnn,
                                  const Type& annType, const Type& initType);
    bool isReadOnlyFamilyProp(const Type& ot, const std::string& prop) const;
    // --- std/collections (src/std/collections/sema.cpp) ----------------------
    // `new Map/Set`: nominal types carrying their arguments.
    Type inferCollectionsConstruct(const std::string& name, TypeList& typeArgs);
    // Map/Set member surface; a miss is CP3305.
    Type collectionsMember(const Type& recv, const std::string& prop,
                           const SourceSpan& span);
    // --- std/text (class family) ----------------------------------------------
    Type inferTextConstruct(const std::string& name, ExprList& args,
                            const SourceSpan& span);
    Type textMember(const Type& recv, const std::string& prop,
                    const SourceSpan& span);
    bool checkTextEncoding(const Expr* arg, const std::string& cls);
    // --- std/readline --------------------------------------------------------
    Type readlineObjectType(const std::string& name);

    // --- the std/data `Buffer` family (src/std/data/sema.cpp) ------------
    // Buffer member table, statics, and the D47 encoding check.
    Type byteBufferMember(const Type& recv, const std::string& prop);
    bool tryInferBufferStaticCall(CallExpr& call, MemberExpr& m, Type& out);
    bool tryInferBufferCall(CallExpr& call, MemberExpr& m, Type& out);
    bool checkByteBufferEncoding(const Expr* arg);
    // `new Blob(parts, options?)` / `new File(parts, name, options?)`
    // (std/data, src/std/data/sema.cpp).
    Type inferDataConstruct(const std::string& name, ExprList& args,
                            const SourceSpan& span);
    // --- parallel.* capture safety (parallel_check.cpp) ----------------------
    // Parallel closure capture safety (CP3901/CP3902).
    void checkParallelCall(CallExpr& call);
    // --- v0.4.0 proof side tables (parallel_check.cpp) -----------------------
    // Silent post-pass proofs published into SemaResult (cp3/core/analysis.hpp):
    // per-function purity/capture summaries (`functionEffects`), folded
    // scalar module-level constants (`staticInitializers`), and
    // proved-concrete method calls (`devirtualizedCalls`). None of them
    // reports a diagnostic; all fail closed (no entry / `pure == false`)
    // whenever the proof cannot be established by reading the AST.
    void computeFunctionEffects(Program& program);
    void computeStaticInitializers(Program& program);
    void computeDevirtualizedCalls(Program& program);
    // Per-literal regex classification (checks/regex_check.cpp), published
    // from the RegExpLiteral inference case in expr_check.cpp.
    void publishRegexLiteral(RegExpLiteral& re);
    // --- native interop (checks/native_check.cpp) -----------------------------
    // The alias -> binding map, built before the statements are checked.
    void collectNativeAliases(const Program& program);
    void registerStdImportTypes(const Program& program);
    void preRegisterImportTypes();
    const SemaResult* importedClassOwnerSema_ = nullptr;
    void registerImportedObjectShape(const std::string& label);
    // The binding's enums join the enum table (`dm.Color.Red`).
    void registerNativeEnums(const NativeModule& module);
    // The binding a native alias names, or nullptr.
    const NativeModule* nativeModuleFor(const std::string& alias) const;
    NativeScopeRef nativeScopeFor(const Expr& receiver) const;
    // The cp3 type of one member of a binding (a function, class or enum).
    // Type::error() means "not a native member": the receiver is not a native
    // alias, so the caller keeps its own lowering.
    Type nativeMemberType(MemberExpr& m);
    const NativeGlobal* nativeGlobalFor(const MemberExpr& member) const;
    Type nativeMemberTypeOf(NativeScopeRef scope, const std::string& name,
                            const SourceSpan& span);
    // The call check of a native call: the arity, then every argument.
    void checkNativeCall(const CallExpr& call, const NativeFunction& fn, std::size_t skip = 0);
    Type nativeCallResult(const NativeFunction& fn, const CallExpr* call = nullptr, std::size_t skip = 0);
    void checkNativeArgument(const NativeFunction& fn, const NativeArgSite& site);
    // The member-call hook: `alias.f(...)` is a call into the binding.
    bool tryInferNativeCall(CallExpr& call, MemberExpr& m, Type& out);

    // --- operators (ops_check.cpp) -------------------------------------------
    Type inferUnary(UnaryExpr& u);    Type arithmeticUnaryResult(UnaryExpr& u, const Type& ot);
    std::string unaryText(UnaryOp op) const;
    Type inferUpdate(UpdateExpr& up);
    Type inferBinary(BinaryExpr& be);
    // `x instanceof C`, where C is a class name (not an expression value).
    Type inferInstanceof(BinaryExpr& be);
    Type evalBinary(BinaryOp op, const Type& l, const Type& r,
                    const SourceSpan& span, const BinaryExpr* be = nullptr);
    // Native arithmetic/bitwise result; nullopt lets comparison/equality
    // decide (they always yield boolean).
    std::optional<Type> evalNativeBinary(BinaryOp op, const Type& ln,
                                         const Type& rn,
                                         const SourceSpan& span);
    std::string binaryText(BinaryOp op) const;
    Type inferLogical(LogicalExpr& le);
    Type inferConditional(ConditionalExpr& ce);
    Type inferAssignment(AssignmentExpr& ae);
    // True when the target member is a `weak` field (or `this.weakField`): the
    // read of a weak field is always `T | undefined` (the weak handle may be
    // expired), so an assignment to the slot does not narrow the type of
    // subsequent reads.
    bool isWeakMemberTarget(const MemberExpr& m) const;
    void narrowAssignmentView(Expr& ae, const Type& stored,
                              const SourceSpan& span);
    // The view a binding shows after `stored` lands in a slot declared
    // `slot` (ops_check.cpp): a union member the stored value adopts,
    // never a widened literal base.
    Type narrowedViewForStored(const Type& stored, const Type& slot);
    // Slice A call/await invalidation (ops_check.cpp): after a call,
    // mutable bindings captured by a nested function lose their narrowed
    // views (const and non-captured mutable bindings keep theirs) and
    // every member narrowing is dropped.
    void invalidateNarrowingAfterCall();
    Type compoundResult(AssignOp op, const Type& targetType, const Type& valType,
                        const SourceSpan& span);
    Type targetTypeOf(Expr& target);
    void checkAssignToTarget(Expr& target, const Type& valType,
                             const SourceSpan& span, bool constCheck = true);
    // --- statements (stmt_check.cpp) -----------------------------------------
    void checkStmts(StmtList& body);
    void visitStmt(Stmt& s);
    void visitExecStmt(Stmt& s);
    void visitDeclStmt(Stmt& s);
    void visitBreak(BreakStatement& b);
    void visitContinue(ContinueStatement& c);
    void visitLabeled(LabeledStatement& l);
    void visitClassDecl(ClassDeclaration& c);
    void visitEnumDecl(EnumDeclaration& e);
    void visitTypeAlias(TypeAliasDeclaration& t);
    void visitInterfaceDecl(InterfaceDeclaration& i);
    void visitExport(ExportDeclaration& e);
    void checkCondition(const Type& t, const SourceSpan& span);
    bool hasLabel(const std::string& label) const;
    bool hasIterationLabel(const std::string& label) const;
    // The control-flow context a function body starts in: no loop, no switch
    // and no label of the enclosing function. A `break`/`continue` (labeled or
    // not) cannot cross a function boundary - JS binds both to the function
    // they appear in - so a body analyzed with the enclosing context would
    // accept a `continue` that no loop of its own can reach.
    struct FunctionContext {
        int loop = 0;
        int switchCount = 0;
        std::vector<std::string> labels;
        std::vector<std::string> iterationLabels;
    };
    FunctionContext enterFunctionBody();
    void leaveFunctionBody(const FunctionContext& saved);
    void analyzeIf(IfStatement& stmt);
    bool detectTypeofNarrowing(Expr& cond, std::string& name, Type& type,
                               bool& negated, std::string& kind);
    // The branch type for `x` under `typeof x <tag>`: the union of the members
    // the tag selects (the `typeof ===` arm) or the members it does not select
    // (the other arm). Non-union types stay as-is, so a single-typed value is
    // never narrowed to `unknown` by a dead arm.
    Type selectUnionByTypeof(const Type& t, std::string_view kind, bool matching);
    // `x !== null` / `x != null` / `x === null` narrowing for member
    // expressions (`n.next !== null`): returns the member node ID and the
    // non-null type.
    bool detectNullNarrowing(Expr& cond, std::uint32_t& nodeId, Type& type,
                             bool& negated);
    struct ConditionNarrowing {        bool isMember = false;
        std::string name;
        std::string memberKey;
        Type type;
        Type nullish;
        bool negated = false;
    };
    void collectNullNarrowings(Expr& cond,
                               std::vector<ConditionNarrowing>& out);
    void collectCondNarrowings(Expr& cond, bool condTrue,
                               std::vector<ConditionNarrowing>& out);
    void applyConditionNarrowings(const std::vector<ConditionNarrowing>& in,
                                  bool inverted);
    std::string memberKeyFor(Expr& e);
    // Slice A loop-head widening (stmt_check.cpp): snapshots the narrowed
    // views and resets mutable bindings declared outside the loop to
    // their declared types; `endLoopWidening` restores the snapshot and
    // drops body-local narrowings.
    LoopWidenState beginLoopWidening();
    void endLoopWidening(LoopWidenState& state);
    Binding* findBindingByDeclId(std::uint32_t declNodeId);
    void analyzeWhile(WhileStatement& stmt);
    void analyzeDoWhile(DoWhileStatement& stmt);
    void analyzeFor(ForStatement& stmt);
    void analyzeForOf(ForOfStatement& stmt);
    void analyzeForIn(ForInStatement& stmt);
    void analyzeSwitch(SwitchStatement& stmt);
    void analyzeReturn(ReturnStatement& stmt);
    void analyzeTry(TryStatement& stmt);
    void analyzeFunctionBody(FunctionDeclaration& fn);
    bool allPathsReturn(Node* body);
    // True when every switch path terminates.
    bool switchCannotFallThrough(const SwitchStatement& sw);
    // --- publishing (symbols.cpp) --------------------------------------------
    void setType(const Node& n, const Type& t);
    Type withType(const Node& n, const Type& t);
    void publishSymbol(const Binding& b);
    // Publishes an interface's SymbolInfo so queries that look up
    // declarations by name (hover, definition fallback, ...) see interface
    // declarations the same way they see class declarations.
    void publishInterfaceSymbol(InterfaceDeclaration& i);
    // Publishes a type alias's SymbolInfo, like publishInterfaceSymbol: name
    // queries (hover, definition fallback, ...) see the alias the same way
    // they see an interface.
    void publishTypeAliasSymbol(TypeAliasDeclaration& t);
    void publishFunction(const FuncSig& sig, const std::string& name);
    void updateFunctionReturnType(std::uint32_t nodeId, const Type& ret);
    // Publishes the doc comment that documents the declaration starting at
    // `declSpan`, under `nodeId` (the declaration's own node id). The comment
    // is read from the source text (support/docs.cpp); a declaration without
    // one publishes nothing.
    void publishDoc(std::uint32_t nodeId, const SourceSpan& declSpan);
    // Publishes the doc comments of a class and of its members, plus the
    // members' own types (checks/class_docs.cpp).
    void publishClassDocs(ClassDeclaration& c);
    // --- state ----------------------------------------------------------------
    DiagnosticSink& sink_;
    SemaResult& out_;
    const std::vector<SourceSpan>* docComments_ = nullptr;
    CompileOptions options_;
    const ImportedBindings* imports_ = nullptr;
    std::vector<std::unordered_map<std::string, Binding>> scopes_;
    std::unordered_map<std::string, Shape> shapes_;
    std::unordered_map<std::string, Type> typeNames_;
    // Slice A: the performance categories an alias was acknowledged for at
    // its declaration (bit 1 = heterogeneous-union, bit 2 =
    // heterogeneous-array), by alias name.
    std::unordered_map<std::string, std::uint8_t> aliasPerf_;
    // Slice A: > 0 while resolving the element of an ArrayType annotation,
    // so a (possibly nested) union element is gated as heterogeneous-array.
    int arrayTypeDepth_ = 0;
    // Slice A: while re-registering an imported declaration's body in this
    // unit (preRegisterImportTypes), the perf gate is suppressed - the
    // owning unit's own analysis already judged it under its own package
    // config, and imported bodies are treated as acknowledged here.
    bool suppressPerfGate_ = false;
    // Dedupe keys for CP3424 reports (file|line|category) and for CP3422/
    // CP3423 acknowledgment failures at one line+category.
    std::unordered_set<std::string> perfUnknownReported_;
    std::unordered_set<std::string> perfErrorReported_;
    // A generic type alias's own type parameter names, by alias name: a use
    // site substitutes its type arguments into the aliased type.
    std::unordered_map<std::string, std::vector<std::string>> typeAliasParams_;
    // The generic interfaces of this unit, by name.
    std::unordered_map<std::string, GenericInterface> genericInterfaces_;
    // The declared interfaces of this unit: the shape label of the interface
    // type -> the interface names that label stands for. An interface is a
    // structural type, so a field typed with it is identified by its label.
    std::unordered_map<std::string, std::vector<std::string>> interfaceByLabel_;
    // The interface names a structural shape label stands for: an interface
    // is a structural type, so its label identifies it.
    std::vector<std::string> interfacesForLabel(const std::string& label) const {
        const auto it = interfaceByLabel_.find(label);
        if (it == interfaceByLabel_.end()) return {};
        return it->second;
    }
    // The declared spelling of a named type-parameter constraint, keyed by the
    // constraint type's canonical key (registerTypeParams, scopes.cpp): lets a
    // constraint-violation diagnostic print `Shape` instead of `object`.
    std::unordered_map<std::string, std::string> typeParamConstraintNames_;
    // The resolved enum declarations, keyed by type name (checks/enum_check.cpp).
    std::unordered_map<std::string, EnumInfo> enums_;
    std::unordered_map<std::uint32_t, FuncSig> sigs_;
    std::unordered_set<std::uint32_t> declaredFns_;
    std::unordered_set<std::uint32_t> declaredTypes_;
    std::unordered_map<std::uint32_t, FuncSig> arrowSigs_;
    // Expected function types supplied by a call/assignment context while an
    // arrow is first inferred. This gives unannotated callback parameters the
    // same useful types in the body that TypeScript-style contextual typing
    // provides (e.g. HTTP `req` and `res`).
    std::unordered_map<std::uint32_t, Type> contextualArrowTypes_;
    // Named std imports bound under another spelling (local -> exported name):
    // `import { Map as M } from "std/collections"` records M -> Map so the
    // construct tables keyed on the canonical name still match.
    std::unordered_map<std::string, std::string> stdImportAliases_;
    // The native bindings this unit imports, keyed by their local alias
    // (`import native "demo" as dm` -> dm). The models live in the compile
    // options; the map points into them.
    std::unordered_map<std::string, const NativeModule*> nativeAliases_;
    std::vector<std::string> labels_;
    // The active labels that name an ITERATION statement (a loop): a
    // `continue label;` may only target one of these (JS: "continue" needs an
    // iteration statement; a label on a block or a switch may only be broken
    // out of).
    std::vector<std::string> iterationLabels_;
    // Parallel-checked call nodes (report once).
    std::unordered_set<std::uint32_t> parallelChecked_;
    // User classes: member tables, declaration guard, class stack, weak reads;
    // `weakFieldHit_` is set by userClassMember and consumed by inferMember.
    std::unordered_map<std::string, ClassInfo> classes_;
    // v0.2.6 type queries: a `const` binding whose initializer is a literal
    // (or a negated literal), keyed by the declarator's nodeId. Consulted by
    // `typeof <identifier>` so the literal type survives (D51 otherwise
    // widens the binding to its base primitive).
    std::unordered_map<std::uint32_t, Type> constLiteralTypes_;
    // v0.2.6 `as const`: declarator nodeIds of bindings whose initializer is
    // an `as const` assertion. A write to a property of such a binding is the
    // readonly violation the assertion forbids.
    std::unordered_set<std::uint32_t> constBindings_;
    // While inferring the operand of an `as const`, literal expressions keep
    // their literal type instead of the D51 widening, and array literals
    // produce tuples of literal element types (object literals produce their
    // ordinary closed shape with literal field types).
    bool keepLiterals_ = false;
    // v0.2.6 type queries: resolved types of the three operator nodes, so a
    // double-resolved annotation never re-reports its diagnostics.
    std::unordered_map<std::uint32_t, Type> typeQueryCache_;
    // The union of every name the body inspected at a reference position,
    // for unused-import reporting. Fed by lookup. Mutable so `lookup` (a
    // const observer of the scope table) can record usages as it probes.
    mutable std::unordered_set<std::string> usedNames_;
    // For duplicate-interface detection: the set of declarations already
    // registered (skip them on re-registration) and the first file that
    // surfaced each interface name (flag a second registration in that file).
    std::unordered_set<std::string> registeredInterfaceDecls_;
    std::unordered_map<std::string, std::string> interfaceDeclsByName_;
    std::unordered_set<std::uint32_t> classResolved_;
    std::vector<std::string> classStack_;
    std::unordered_set<std::uint32_t> weakReads_;
    bool weakFieldHit_ = false;
    bool assignTarget_ = false;
    // Control-flow narrowing for member expressions (`n.next`): node IDs of
    // MemberExpr nodes whose type is narrowed by a null check, mapped to the
    // narrowed (non-null) type. Scoped like `scopes_` (save/restore on
    // pushScope/popScope).
    std::unordered_map<std::uint32_t, Type> narrowedMembers_;
    std::vector<std::unordered_map<std::string, Type>> narrowedScopes_;
    std::unordered_map<std::string, Type> narrowedMembersByKey_;
    std::vector<std::unordered_map<std::uint32_t, Type>> narrowedBindingScopes_;
    std::vector<bool> scopeRestoresFlow_;
    std::unordered_map<std::uint32_t, Type> narrowedBindingsByKey_;
    // Slice A capture tracking: the scope-stack index of the innermost
    // function body's own scope (pushed by `enterFunctionBody`, popped by
    // `leaveFunctionBody`, stmt_check.cpp), and the declNodeIds `lookup`
    // has resolved from a scope below it (scopes.cpp). Such a binding was
    // referenced from inside a nested function/arrow and may be rewritten
    // when a call runs that function, so invalidation drops its view. The
    // id set persists across `overrideBinding` shadow replacement (and
    // branch-scope pops) that would otherwise lose the `Binding::captured`
    // flag on the shadow object; `capturedDeclIds_` is mutable because
    // `lookup` is a const observer (cf. `usedNames_`).
    std::vector<std::size_t> funcScopeBases_;
    mutable std::unordered_set<std::uint32_t> capturedDeclIds_;
    // The key from the last detectNullNarrowing call (base id + property).
    std::string memberKey_;
    struct FuncCtx {
        bool annotated = false;
        Type ret;
        bool sawReturn = false;
        std::vector<Type> returnTypes;
        // The frame is an `async` function (or an async arrow): only such a
        // frame may `await` (the top level may too).
        bool isAsync = false;
        // The frame is a class constructor. A derived constructor must call
        // `super(...)` exactly once before touching `this`.
        bool isCtor = false;
        bool sawSuper = false;
    };
    std::vector<FuncCtx> funcStack_;
    // Induction facts from for-loops recognized by forLoopRange: the loop
    // variable's name and an exclusive upper bound on it, pushed while the
    // body is checked so typedIndexRead can prove the index in range.
    std::vector<IndexRangeFact> indexRanges_;
    int loopDepth_ = 0;
    int switchDepth_ = 0;
    // > 0 while the analyzer is inside the `finally {}` block of a try
    // statement. `return` there yields no substantive value (the guard waits
    // on the lambda-run finish, cp3-finally semantics), so the marker "return
    // inside a finally" can emit a warning without confusing it with an
    // ordinary return.
    int finallyDepth_ = 0;
    // > 0 while the analyzer is inside the `try {}` block of a try statement.
    // v0.3.0 §3.6: a `parseTo` on a non-literal string outside a try block can
    // throw SyntaxError/RangeError, so it warns (CP3521); inside a try the
    // throw is handled and no warning is due.
    int tryDepth_ = 0;
};

// --- std-namespace surface helpers (std_check.cpp) ---------------------------
//
// The closed families (Math / path / os / crypto / console / JSON / Date /
// fs / process / env) report CP3305 for an unknown member (member_check.cpp);
// the open ones (network, ...) keep the permissive ambient fallthrough.
bool isClosedStdNamespace(const std::string& ns);

// The implemented member names of `ns`, used as CP3305 candidates.
std::vector<std::string> stdNamespaceMemberNames(const std::string& ns);

// The implemented member names of one family's table, the CP3305 candidate
// list `stdNamespaceMemberNames` (std_check.cpp) forwards to. Each family unit
// (src/std/<family>/sema.cpp) defines its own next to the table.
std::vector<std::string> mathMemberNames();
std::vector<std::string> numberMemberNames();
std::vector<std::string> pathMemberNames();
std::vector<std::string> osMemberNames();
std::vector<std::string> processMemberNames();
std::vector<std::string> envMemberNames();
std::vector<std::string> consoleMemberNames();
std::vector<std::string> consoleMemberArgumentValues(
    const std::string& prop, std::size_t argumentIndex);
std::vector<std::string> jsonMemberNames();
std::vector<std::string> cryptoMemberNames();
std::vector<std::string> fsMemberNames();
std::vector<std::string> ioMemberNames();
std::vector<std::string> sharedResourceCtorMemberNames();
std::vector<std::string> dateMemberNames();
std::vector<std::string> dateInstanceMemberNames();
std::vector<std::string> urlMemberNames();
StdMemberDoc urlClassMemberDoc(const std::string& family,
                               const std::string& prop);
std::vector<std::string> urlClassMemberNames(const std::string& family);
std::vector<std::string> timeMemberNames();
std::vector<std::string> timeInstanceMemberNames();
std::vector<std::string> hashMemberNames();
std::vector<std::string> readlineMemberNames();
std::vector<std::string> webserverObjectMemberNames(
    const std::string& objectTypeName);
StdMemberDoc webserverObjectMemberDoc(const std::string& objectTypeName,
                                    const std::string& member);
std::vector<std::string> webserverRequestMemberNames();
StdMemberDoc webserverRequestMemberDoc(const std::string& member);
std::vector<std::string> readlineMemberArgumentValues(
    const std::string& prop, std::size_t argumentIndex);

// The documentation of one family member: the documented signature and the
// Markdown description the editor shows. Each family unit defines its own
// next to the table it already owns, so the two cannot drift apart.

StdMemberDoc mathMemberDoc(const std::string& prop);
StdMemberDoc numberMemberDoc(const std::string& prop);
StdMemberDoc pathMemberDoc(const std::string& prop);
StdMemberDoc osMemberDoc(const std::string& prop);
StdMemberDoc processMemberDoc(const std::string& prop);
StdMemberDoc envMemberDoc(const std::string& prop);
StdMemberDoc consoleMemberDoc(const std::string& prop);
StdMemberDoc jsonMemberDoc(const std::string& prop);
StdMemberDoc cryptoMemberDoc(const std::string& prop);
StdMemberDoc fsMemberDoc(const std::string& prop);
StdMemberDoc ioMemberDoc(const std::string& prop);
StdMemberDoc sharedResourceCtorMemberDoc(const std::string& prop);
StdMemberDoc fsStatsMemberDoc(const std::string& prop);
std::vector<std::string> fsStatsMemberNames();
StdMemberDoc dateMemberDoc(const std::string& prop);
StdMemberDoc urlMemberDoc(const std::string& prop);
StdMemberDoc timeMemberDoc(const std::string& prop);
StdMemberDoc timeInstanceMemberDoc(const std::string& prop);
StdMemberDoc hashMemberDoc(const std::string& prop);
StdMemberDoc readlineMemberDoc(const std::string& prop);
StdMemberDoc readlineLineReaderDoc(const std::string& prop);
std::vector<std::string> readlineLineReaderMemberNames();
StdMemberDoc dateInstanceMemberDoc(const std::string& prop);
StdMemberDoc processExecResultDoc(const std::string& prop);
StdMemberDoc processSpawnHandleDoc(const std::string& prop);
StdMemberDoc processMemoryUsageDoc(const std::string& prop);
StdMemberDoc processStdinStreamDoc(const std::string& prop);
StdMemberDoc processStdioStreamDoc(const std::string& prop);
std::vector<std::string> processExecResultMemberNames();
std::vector<std::string> processSpawnHandleMemberNames();
std::vector<std::string> processMemoryUsageMemberNames();
std::vector<std::string> processStdinStreamMemberNames();
std::vector<std::string> processStdioStreamMemberNames();
// The `Map` / `Set` members (std/collections).
StdMemberDoc collectionsMemberDoc(const std::string& family,
                                   const std::string& prop);
std::vector<std::string> collectionsMemberNames(const std::string& family);
StdMemberDoc textMemberDoc(const std::string& family, const std::string& prop);
std::vector<std::string> textMemberNames(const std::string& family);

// The array and string method surfaces.
StdMemberDoc arrayMemberDoc(const std::string& prop);
std::vector<std::string> arrayMemberNames();
StdMemberDoc stringMemberDoc(const std::string& prop);
std::vector<std::string> stringMemberNames();

// The nominal Date value type (std/date; src/std/date/sema.cpp). member_check
// routes a Date receiver's members to the family table and reports CP3305 for
// a miss, so the class never falls back to the permissive ambient shape.
bool isDateClass(const Type& t);
bool isUrlClass(const Type& t);
bool isStopwatchClass(const Type& t);
bool isTextClass(const Type& t);
bool isTextTypeName(const std::string& name);


// The nominal RegExp value type (core regex literals, D48;
// src/sema/src/checks/regex_check.cpp). expr_check types a RegExpLiteral as
// `regexLiteralType()`; member_check routes a RegExp receiver's members to the
// family table and reports CP3305 for a miss, so the class never falls back to
// the permissive ambient shape.
Type regexLiteralType();
bool isRegexClass(const Type& t);
std::vector<std::string> regexInstanceMemberNames();

// The exact default-import statement for a missing std module binding (e.g.
// `import Math from "std/math";`), or "" when `name` names no std module.
std::string stdImportHint(const std::string& name);

}  // namespace cp3
