// =============================================================================
// cp3/native_bindings.hpp - the declaration model behind `native-install`.
//
// OWNERSHIP: common module. `cp3c native-install` builds this model from
// libclang and writes it as `.cp3/native/<id>/native.json`; the generated
// `index.cp3` is the human-readable view. The compiler half (the module
// resolver, sema and codegen) reads the same model back through
// `readNativeBinding` below (spec 19).
//
// This is deliberately the slice the binding command needs: one module, its
// functions, simple classes and enums, and the cp3 value types those map to.
// =============================================================================
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "cp3/core/types.hpp"

namespace cp3 {

struct ObjectProperty;
struct Expr;

// Type-name prefixes carried in `Type::name`. The module id after the first
// prefix is how a type finds its binding again:
//   $native:<id>:<qualified-cpp-name>
//   $nativeEnum:<id>:<qualified-cpp-name>
constexpr const char* kNativeClassTypePrefix = "$native:";
constexpr const char* kNativeRecordTypePrefix = "$nativeRecord:";
constexpr const char* kNativeHandleTypePrefix = "$nativeHandle:";
constexpr const char* kNativeEnumTypePrefix = "$nativeEnum:";
constexpr const char* kNativePointerTypePrefix = "$nativePointer:";
constexpr const char* kNativeOverloadTypePrefix = "$nativeOverload:";

// How one cp3 argument reaches the native call. Buffer/array parameters consume
// two C++ arguments (pointer and length) and are declared as one cp3 parameter.
enum class NativeParamKind {
    Value,
    CStr,         // std::string / const char* -> cp3 string
    ByteBuffer,   // (const char*|uint8_t*, size_t) -> cp3 Buffer
    MutableByteBuffer,
    RecordPointer,
    Callback,
    NumberArray,  // (const T*, size_t) -> cp3 number[]
    MutableInt32Array,
    BufferRecord,
    StringArray,
    HandleArray,
    RecordArray,  // contiguous call-scoped copies of owned C records
    CppSequence,
    CppSharedPointer,
    CppReference,
    PointerArguments,
    WideCStr,     // const wchar_t* -> cp3 UTF-8 string
    FileHandle,   // borrowed std/fs FILE*
};

struct NativeField {
    std::string name;     // cp3 name
    std::string cppName;  // the real C++ member spelling
    Type type;
    std::string cppType;
    std::string cppDeclaration;
    std::size_t arrayLength = 0;
};

struct NativeParam {
    std::string name;
    Type type;
    NativeParamKind kind = NativeParamKind::Value;
    // The exact C++ parameter spelling, for reference and diagnostics.
    std::string cppType;
    // Buffer/array pointer spelling, for example "const unsigned char*".
    std::string cppPointer;
    std::string cppLength;
    // Number of C++ arguments this one cp3 parameter expands to (1 or 2).
    std::size_t cppArgCount = 1;
    // A call-scoped C record with a Buffer-backed data field. Its size
    // member is filled from the view and is not part of the CP3 literal.
    std::string recordType;
    std::vector<NativeField> recordFields;
    // Source objects accepted by a public one-argument converting constructor.
    std::vector<Type> implicitFrom;
    bool hasDefault = false;
    // A C array parameter decays to one pointer, with an optional known minimum.
    bool arrayParameter = false;
    std::size_t arrayLength = 0;
    bool consumesFile = false;
};

struct NativeUnionCase {
    std::string tag;
    std::string field;
    Type type;
};

struct NativeOutput {
    std::string name;
    Type type;
    std::string cppType;
    std::size_t cppIndex = 0;
};

struct NativeTemplateParameter {
    std::string name;
    // Unknown denotes a type parameter. Integral types denote value parameters.
    Type valueType;
};

struct NativeFunction {
    std::string name;       // cp3 name
    std::string cppName;    // qualified free function, or method name
    std::vector<NativeParam> params;
    Type returnType;
    bool returnsCStr = false;
    bool returnsWideCStr = false;
    bool scalarOutput = false;
    // C storage type for the hidden scalar output. Older bindings imply int.
    std::string scalarOutputType;
    bool scalarOutputZeroSuccess = false;
    bool handleOutputZeroSuccess = false;
    bool handleOutputVoid = false;
    // A borrowed native byte pointer plus a hidden size_t output. The call
    // copies the bytes before the source can expire.
    bool copiesByteResult = false;
    std::string bufferRetentionGroup;
    bool releasesBuffer = false;
    bool variadic = false;
    std::string queuedCallbackStopCpp;
    // Unannotated callback arguments may be retained by the SDK. A call
    // accepting a CP3 closure then returns an explicitly released registration.
    bool manualCallbacks = false;
    std::string callbackRetentionGroup;
    bool releasesCallbacks = false;
    // The bounded generic surface is one type parameter, used by all inputs and the result.
    bool functionTemplate = false;
    std::vector<NativeTemplateParameter> templateParameters;
    char macroOperator = '\0';
    std::string unionOutput;
    std::vector<NativeUnionCase> unionCases;
    bool isStatic = false;  // class method callable without a receiver
    bool isConst = false;
    bool returnsReference = false;
    bool returnsSmartPointer = false;
    // Optional source declaration excerpt for editor display.
    std::string cppDeclaration;
    // The C spelling of a hidden length output for a borrowed pointer result.
    std::string pointerLengthType;
    std::vector<NativeOutput> outputs;
    // The original return status is included alongside explicitly named output slots.
    bool preserveOutputStatus = false;
    std::vector<NativeFunction> overloads;
    // Exact function-pointer type for a supported free function with C linkage.
    std::string cAbiType;
    std::size_t requiredArgs() const;
};

struct NativeGlobal {
    std::string name;
    std::string cppName;
    Type type;
    bool readOnly = true;
    std::string cppDeclaration;
    bool macroConstant = false;
};

struct NativeBoundClass {
    std::string name;          // cp3 name
    std::string cppQualified;  // namespaces::Class
    bool plainRecord = false;
    std::vector<NativeField> fields;
    std::vector<NativeFunction> methods;
    std::string cppDeclaration;
    bool unionRecord = false;
    bool flexibleRecord = false;
    std::vector<NativeFunction> constructors;

    const NativeFunction* findMethod(const std::string& methodName) const;
    const NativeFunction* findMethod(const std::string& methodName, bool isStatic) const;
};

struct NativeEnumMember {
    std::string name;     // cp3 name
    std::string cppName;  // the real C++ enumerator spelling
};

struct NativeEnum {
    std::string name;          // cp3 name
    std::string cppQualified;  // namespaces::Enum
    std::vector<NativeEnumMember> members;
    std::string cppDeclaration;
};

// A compact graph of compile-time namespaces. Header nodes may be shared
// by several include edges (including cycles); no runtime objects are built.
struct NativeHeaderMember {
    std::string name;
    std::string bindingName;
};

struct NativeHeaderEdge {
    std::string name;
    std::size_t target = 0;
};

struct NativeHeaderScope {
    std::string label;
    std::vector<NativeHeaderEdge> children;
    std::vector<NativeHeaderMember> members;
};

struct NativeModule {
    std::string id;
    std::string source;
    std::vector<std::string> includeDirs;
    std::vector<std::string> defines;
    std::vector<std::string> headers;
    std::vector<std::string> libDirs;
    std::vector<std::string> linkNames;
    std::vector<std::string> staticLibraries;
    std::vector<std::string> sharedLibraries;
    std::vector<std::string> runtimeDlls;
    std::string isolatedRuntime;
    std::string isolatedRuntimeHash;
    std::string abi;
    std::string target;
    std::string libclangVersion;
    std::string contentHash;
    bool cHeaders = false;
    std::vector<NativeFunction> functions;
    std::vector<NativeGlobal> globals;
    std::vector<NativeBoundClass> classes;
    std::vector<NativeEnum> enums;
    // Declarations bindgen deliberately did not expose, each with the reason.
    std::vector<std::string> rejected;
    // Index zero stands for the existing import namespace. Other nodes
    // contain aliases for declarations in a physical header or include path.
    std::vector<NativeHeaderScope> headerScopes;
    std::vector<std::string> headerOnly;
};

std::filesystem::path isolatedNativeRuntimePath(const NativeModule& module);

// --- type-name helpers -------------------------------------------------------

// The qualified C++ name encoded after the module id.
std::string nativeTypeCpp(const std::string& name, const char* prefix);

Type nativeClassType(const std::string& id, const std::string& cppQualified);
Type nativeEnumType(const std::string& id, const std::string& cppQualified);

Type nativeRecordType(const std::string& id, const std::string& cpp);
Type nativeHandleType(const std::string& id, const std::string& cpp);
Type nativePointerType(Type element, const std::string& cpp, bool bounded);
bool isNativePointerType(const Type& type);
bool nativePointerBounded(const Type& type);
bool nativePointerReadOnly(const Type& type);
Type boundedNativePointerType(const Type& type);
Type nativePointerCastType(const Type& type, Type element, const std::string& cpp);
bool acceptsNativeArrayView(const NativeParam& param, const Type& actual);
bool isNativeRecordType(const Type& t);
bool isNativeHandleType(const Type& t);
inline constexpr const char* kNativeCallbackSubscriptionCppName =
    "cp3::runtime::NativeCallbackSubscription";
inline bool isNativeCallbackSubscriptionType(const Type& t) {
    return isNativeRecordType(t) &&
           nativeTypeCpp(t.name, kNativeRecordTypePrefix) == kNativeCallbackSubscriptionCppName;
}
inline constexpr const char* kNativeCallbackRegistrationCppName =
    "cp3::runtime::NativeCallbackRegistration";
inline Type nativeCallbackRegistrationType(Type result) {
    auto type = nativeRecordType("runtime", kNativeCallbackRegistrationCppName);
    type.parts.push_back(std::move(result));
    return type;
}
inline bool isNativeCallbackRegistrationType(const Type& type) {
    return isNativeRecordType(type) && type.parts.size() == 1 &&
        nativeTypeCpp(type.name, kNativeRecordTypePrefix) == kNativeCallbackRegistrationCppName;
}
inline constexpr const char* kNativeFunctionPointerTypePrefix = "$nativeFunctionPointer:";
inline bool isNativeFunctionPointerType(const Type& type) {
    return type.kind == TypeKind::Function && type.name.starts_with(kNativeFunctionPointerTypePrefix);
}
bool acceptsNativeHandle(const NativeParam& param, const Type& actual);
std::string_view nativeTypedArrayName(const NativeParam& param);
bool isNativeVariadicArgument(const Type& type);
bool isNativePointerArgument(const Type& type);
bool isNativeClassType(const Type& t);
std::string nativeTypeModule(const Type& t);
const NativeFunction* findNativeMethod(const NativeModule& module, const Type& receiver,
                                       const std::string& name);
const NativeFunction* findNativeClassMethod(const NativeModule& module, const Type& receiver,
                                           const std::string& name);
const NativeField* findNativeField(const NativeModule& module, const Type& receiver,
                                   const std::string& name);
std::string nativePropertyName(const ObjectProperty& property);
bool isNativeEnumType(const Type& t);

// --- lookups -----------------------------------------------------------------

// The free function / class / enum a binding exposes under `name`, or nullptr.
const NativeFunction* findNativeFunction(const NativeModule& module,
                                         const std::string& name);
const NativeGlobal* findNativeGlobal(const NativeModule& module, const std::string& name);
const NativeBoundClass* findNativeClass(const NativeModule& module,
                                         const std::string& name);
const NativeEnum* findNativeEnum(const NativeModule& module,
                                 const std::string& name);

struct NativeScopeRef {
    const NativeModule* module = nullptr;
    std::size_t index = 0;
    explicit operator bool() const { return module != nullptr; }
    NativeScopeRef child(const std::string& name) const;
    const NativeHeaderScope* scope() const;
};

// Peel a static property chain from outside to inside, then reverse it.
// The caller verifies the root identifier against its own resolved imports.
const Expr* nativeAccessPath(const Expr& expression, std::vector<std::string>& path);
bool nativeHeaderOnly(const NativeModule& module, const std::string& bindingName);
const NativeFunction* findNativeFunction(NativeScopeRef scope, const std::string& name);
const NativeGlobal* findNativeGlobal(NativeScopeRef scope, const std::string& name);
const NativeBoundClass* findNativeClass(NativeScopeRef scope, const std::string& name);
const NativeEnum* findNativeEnum(NativeScopeRef scope, const std::string& name);
const NativeEnum* findNativeEnumerator(NativeScopeRef scope, const std::string& name);

// --- the reader (compiler half) ----------------------------------------------

// The metadata schema this compiler reads and writes.
inline constexpr const char* kNativeMetadataSchema = "cp3-native-binding/1";

// Why a binding could not be loaded. `Ok` is the only status that carries a
// usable module.
enum class NativeReadStatus {
    Ok,
    Missing,        // the binding directory has no native.json
    IoError,        // the file exists but could not be read
    ParseError,     // the text is not a JSON object
    SchemaMismatch, // `schema` is not "cp3-native-binding/1"
    Invalid,        // a required field is missing or malformed
    Stale,          // `contentHash` does not match the on-disk index.cp3
};

// The outcome of reading one binding.
struct NativeReadResult {
    NativeReadStatus status = NativeReadStatus::Ok;
    // What went wrong (empty when the status is Ok).
    std::string message;
    // What the user can do about it (empty when the status is Ok).
    std::string remedy;
    // The parsed binding (populated only when the status is Ok).
    NativeModule module;
};

// Parses and validates one `native.json` document. The schema must be
// "cp3-native-binding/1"; every function/class/enum is checked for the
// fields the compiler half relies on.
NativeReadResult readNativeMetadata(std::string_view text);

// Reads `<dir>/native.json` and verifies its `contentHash` against the
// on-disk `<dir>/index.cp3`. A binding whose index was edited or replaced
// after the metadata was written is reported as Stale, with the remedy
// `re-run 'cp3 native-install <sdk> --name <id> --force'`.
NativeReadResult readNativeBinding(const std::filesystem::path& dir,
                                   const std::string& target = {});
std::string nativeTargetKey(std::string_view triple);
std::string hostNativeTarget();

// The remedy text a stale binding reports.
std::string nativeStaleRemedy(const std::string& id);

// One native binding a program imports (`import native "id" as alias`).
struct NativeBinding {
    std::string id;       // the binding id ("demo")
    std::string alias;    // the local alias ("dm")
    std::string dir;      // the binding directory
    NativeModule module;  // the parsed binding
    std::vector<std::string> packageRoots;  // packages that imported this binding
};

}  // namespace cp3
