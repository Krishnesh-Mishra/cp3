// =============================================================================
// cp3/diagnostic_codes.hpp - the canonical diagnostic code table.
//
// FROZEN INTERFACE (Beta One). See ARCHITECTURE.md.
//
// Every diagnostic carries a stable "CP3xxx" code so tests can assert on it
// (see tests/cases/README.md). Codes are grouped by owning stage; new codes
// are appended inside their existing range and never renumbered.
//
//   3100-3199  lexical        (lexer)
//   3200-3299  syntax         (parser)
//   3300-3399  name/resolution(sema)
//   3400-3499  types          (sema)
//   3500-3599  statements/control flow (sema)
//   3600-3699  modules/imports(pipeline / sema)
//   3700-3799  classes/interfaces (sema)
//   3800-3899  banned JS patterns (sema)   -- see language-spec 08 / 23
//   3900-3999  concurrency    (sema)
//   3001-3009  internal
// =============================================================================
#pragma once

namespace cp3::diagcode {

// --- internal -----------------------------------------------------------------
inline constexpr const char* kInternalError     = "CP3001";

// --- lexical (lexer) ----------------------------------------------------------
inline constexpr const char* kInvalidCharacter  = "CP3101";
inline constexpr const char* kUnterminatedString = "CP3102";
inline constexpr const char* kUnterminatedTemplate = "CP3103";
inline constexpr const char* kUnterminatedComment = "CP3104";
inline constexpr const char* kInvalidNumericLiteral = "CP3105";
inline constexpr const char* kInvalidEscape     = "CP3106";
inline constexpr const char* kInvalidRegExp     = "CP3107";

// --- syntax (parser) ----------------------------------------------------------
inline constexpr const char* kUnexpectedToken   = "CP3201";
inline constexpr const char* kExpectedToken     = "CP3202";
inline constexpr const char* kUnexpectedEof     = "CP3203";
inline constexpr const char* kInvalidAssignmentTarget = "CP3204";
inline constexpr const char* kInvalidStatement  = "CP3205";
inline constexpr const char* kExpectedDeclaration = "CP3206";
inline constexpr const char* kMissingSemicolon  = "CP3207";
// Ledger K (docs/design/remove-void-unknown.md): `JSON.parse` without an
// explicit type argument. Interim parser-side check.
inline constexpr const char* kJsonParseMissingTypeArgument = "CP3208";
// An empty named import list: `import {} from "..."` binds nothing, so the
// parser rejects it instead of accepting it silently.
inline constexpr const char* kEmptyImportSpecifier = "CP3209";

// --- name resolution (sema) ---------------------------------------------------
inline constexpr const char* kUndefinedIdentifier = "CP3301";
inline constexpr const char* kUndefinedType     = "CP3302";
inline constexpr const char* kDuplicateDeclaration = "CP3303";
// A module-level import that is never used anywhere in the module body.
// Reported at the specifier's span when the binding name is never read
// anywhere in the body (name-based, like the TS rule). CP3307 is the first
// code of the names family reserved for this; the older codes (3301..3306)
// stay as they are.
inline constexpr const char* kUnusedImport = "CP3307";
inline constexpr const char* kUnresolvedImport  = "CP3304";
inline constexpr const char* kMemberNotFound    = "CP3305";
inline constexpr const char* kUndefinedLabel    = "CP3306";

// --- types (sema) -------------------------------------------------------------
inline constexpr const char* kTypeMismatch      = "CP3401";
inline constexpr const char* kNotAssignable     = "CP3402";
inline constexpr const char* kArityMismatch     = "CP3403";
inline constexpr const char* kNotCallable       = "CP3404";
inline constexpr const char* kNotIndexable      = "CP3405";
inline constexpr const char* kInvalidOperandTypes = "CP3406";
inline constexpr const char* kUnknownTypeArgument = "CP3407";
inline constexpr const char* kConstReassignment = "CP3408";
inline constexpr const char* kExcessProperty    = "CP3409";
inline constexpr const char* kMissingProperty   = "CP3410";
inline constexpr const char* kMixedTypeArithmetic = "CP3411";
inline constexpr const char* kConstraintNotSatisfied = "CP3412";
inline constexpr const char* kCannotInstantiateAbstract = "CP3413";
inline constexpr const char* kUnknownType       = "CP3414";
inline constexpr const char* kInvalidCondition  = "CP3415";
inline constexpr const char* kNoMatchingOverload = "CP3416";
inline constexpr const char* kTypeArgsOnNonGeneric = "CP3417";
// The console event name is outside the documented set (D75).
inline constexpr const char* kInvalidArgumentValue = "CP3419";
// Ledger K (docs/design/remove-void-unknown.md): the retired annotation
// spellings. Any annotation position counts (variables, params, returns,
// aliases, type args); internal sentinels are unaffected.
inline constexpr const char* kVoidTypeBanned    = "CP3420";
inline constexpr const char* kUnknownTypeBanned = "CP3421";
// Slice A heterogeneous unions/arrays: a heterogeneous union (or array of
// one) needs an explicit performance acknowledgement, by directive or by
// package config, and an acknowledgement category must be one of the two
// known names.
inline constexpr const char* kPerfCostUnion = "CP3422";
inline constexpr const char* kPerfCostArray = "CP3423";
inline constexpr const char* kPerfCostUnknownCategory = "CP3424";
// A generic class instantiation without the explicit type arguments (D25).
inline constexpr const char* kInvalidTypeArgument = "CP3418";

// --- statements / control flow (sema) ----------------------------------------
inline constexpr const char* kReturnOutsideFunction = "CP3501";
inline constexpr const char* kBreakOutsideLoop  = "CP3502";
inline constexpr const char* kContinueOutsideLoop = "CP3503";
inline constexpr const char* kMissingReturn     = "CP3504";
inline constexpr const char* kUnreachableCode   = "CP3505";
inline constexpr const char* kAwaitOutsideAsync = "CP3506";
inline constexpr const char* kMissingDestructuringInit = "CP3507";

inline constexpr const char* kContinueNonIterationLabel = "CP3508";
// v0.2 Error model: `throw` only accepts Error/subclass handles.
inline constexpr const char* kThrowNonError = "CP3509";
// A `return` inside a `finally` block of a try statement:
// cp3 ignores the value (CP3 semantics), unlike JS/TS where finally wins.
inline constexpr const char* kFinallyReturnIgnored = "CP3510";
// CP3511 - warning. A `type: package` entry module exports nothing.
inline constexpr const char* kPackageNoExports = "CP3511";
// CP3520 - warning. Comparing a nullish literal (`null`/`undefined`) with
// loose `==`: cp3 matches only the same flavor; JS coerces them to equal.
inline constexpr const char* kLooseEqualityNullish = "CP3520";
// CP3521 - warning (v0.3.0 §3.6). `parseTo` with a non-literal string source
// outside a `try` block can throw SyntaxError/RangeError at run time.
inline constexpr const char* kParseToUncheckedString = "CP3521";

// --- modules / imports --------------------------------------------------------
inline constexpr const char* kModuleNotFound    = "CP3601";
inline constexpr const char* kPackageNotFound   = "CP3602";
inline constexpr const char* kNativeImportUnsupported = "CP3603";
inline constexpr const char* kMissingDefaultExport = "CP3604";
inline constexpr const char* kPreludeError      = "CP3605";
// --- native interop (the `import native "id" as alias` surface) ---------------
inline constexpr const char* kNativeBindingNotFound = "CP3606";
inline constexpr const char* kNativeBindingInvalid  = "CP3607";
inline constexpr const char* kNativeBindingStale    = "CP3608";
inline constexpr const char* kNativeUnknownMember   = "CP3609";
inline constexpr const char* kNativeArgumentType    = "CP3610";

// --- classes / interfaces (sema) ---------------------------------------------
inline constexpr const char* kMissingInterfaceMember = "CP3701";
inline constexpr const char* kPrivateFieldInLiteral = "CP3702";
inline constexpr const char* kMultipleInheritance = "CP3703";
inline constexpr const char* kInvalidOverride   = "CP3704";
inline constexpr const char* kDuplicateMember   = "CP3705";
inline constexpr const char* kMixedEnumBacking  = "CP3706";
inline constexpr const char* kGenericLocalMethod = "CP3707";
// A computed class member name: only a literal names a member of a class
// with a fixed member set.
inline constexpr const char* kComputedMemberName = "CP3708";
// A class field declared without an initializer must be assigned by some
// constructor (or marked `!:`) so the class is constructible.
inline constexpr const char* kUninitializedField = "CP3709";

// --- banned JS patterns (sema) - language-spec 08 / 23 -----------------------
inline constexpr const char* kDeleteBanned      = "CP3801";
inline constexpr const char* kUndeclaredProperty = "CP3802";
inline constexpr const char* kIndexSignatureBanned = "CP3803";
inline constexpr const char* kArgumentsBanned   = "CP3804";
inline constexpr const char* kForInPlainObjectBanned = "CP3805";
inline constexpr const char* kAnyTypeBanned     = "CP3806";
inline constexpr const char* kGeneratorsUnsupported = "CP3807";
inline constexpr const char* kDecoratorsUnsupported = "CP3808";
// CP3809 (v0.3.0 §3.4): a numeric condition. `if (3)` is banned JavaScript
// syntax - a condition must be a boolean in BOTH modes.
inline constexpr const char* kNumericConditionBanned = "CP3809";

// --- concurrency (sema) - language-spec 13 -----------------------------------
inline constexpr const char* kParallelSharedMutation = "CP3901";
inline constexpr const char* kParallelCaptureReassign = "CP3902";
inline constexpr const char* kParallelRunMixedResultTypes = "CP3904";
inline constexpr const char* kWorkerMissingAnnotation = "CP3905";
inline constexpr const char* kWorkerVoidSend = "CP3906";
inline constexpr const char* kWorkerPayloadNotCopyable = "CP3907";
inline constexpr const char* kWorkerPayloadMismatch = "CP3908";
inline constexpr const char* kWorkerEnclosingCapture = "CP3909";
inline constexpr const char* kWorkerComputedPath = "CP3910";
inline constexpr const char* kWorkerHandleMember = "CP3911";
inline constexpr const char* kParallelClosureShape = "CP3912";
inline constexpr const char* kParallelAccumulatorType = "CP3913";
inline constexpr const char* kWorkerEntryShape = "CP3914";
inline constexpr const char* kWorkerListenerParameter = "CP3915";
inline constexpr const char* kWorkerModuleForm = "CP3916";

// --- closed-world type queries (v0.2.6) --------------------------------------
// `keyof T` requires a statically closed shape (an interface, class, type
// alias or exact object literal type, or an enum member set). The message
// contains "closed" (the v0.2.6 corpus contract).
inline constexpr const char* kKeyofOpenWorld = "CP3620";
// Indexed access `T[K]` requires a statically closed shape T. The message
// contains "closed" (the v0.2.6 corpus contract).
inline constexpr const char* kIndexedAccessOpenWorld = "CP3621";
// Indexed access key is not a subtype of keyof T.
inline constexpr const char* kIndexedAccessKey = "CP3622";
// `Parameters` / `ReturnType` require a function type. The message
// contains "closed" (the v0.2.6 corpus contract).
inline constexpr const char* kUtilityNotFunction = "CP3623";
// `ConstructorParameters` / `InstanceType` require a class type. The message
// contains "closed" (the v0.2.6 corpus contract).
inline constexpr const char* kUtilityNotClass = "CP3624";
// Mutating a property of an `as const` value (readonly-like semantics). The
// message contains "const" (the v0.2.6 corpus contract).
inline constexpr const char* kAsConstMutation = "CP3625";
// CP3626-CP3629 stay free for this wave.

}  // namespace cp3::diagcode
