# CP3 package management and native SDK design

**Status:** Agreed architecture and proposed manifest formats. Implementation and migration remain to be completed. Repository IDs, package versions, file names and hashes in the examples are illustrative.

Every package has its own dependency scope and native bindings. The project lock records which exact package each import resolves to. A project can combine local and private embedded packages, shared references from GitHub or a future CP3 registry, and native SDKs for several platforms.

## 1. Project structure and Git tracking

Consider a CP3 package named `sdk` that wraps a native C SDK with the binding name `sdk`, uses Logger 1.2.3 (a local CP3 package), and calls Kafka 2.1.0 (a public GitHub package providing an emit function). CP3 uses the author's chosen binding name and configured paths, and generates the starter filenames from that name. The name `sdk` throughout these examples is illustrative.

```text
sdk/
├── package.json
├── lock.json
├── src/
│   └── index.cp3
└── .cp3/
    ├── native/
    │   └── sdk/
    │       ├── native.json
    │       ├── index.cp3
    │       ├── include/
    │       └── targets/
    ├── packages/
    │   ├── embedded/
    │   │   └── logger/1.2.3/
    │   │       ├── cp3pak.json
    │   │       └── src/
    │   └── reference/
    │       └── G-67890/kafka/2.1.0/
    │           ├── cp3pak.json
    │           └── src/
    ├── build/
    ├── cache/
    └── tmp/
```

| Project path | Git tracking | Purpose |
| --- | --- | --- |
| `package.json` | Tracked | Author's configuration and requirements. |
| `lock.json` | Tracked | Exact resolved graph, sources and integrity. |
| `src/` | Tracked | Author's source code. |
| `native/` | Tracked | Author-maintained C/C++ source projects, headers and build configuration. |
| `native/<binding>/out/` (or its configured replacement) | Ignored | External compiler output before CP3 imports a validated SDK snapshot. |
| `.cp3/native/` | Tracked | Installed native SDK and generated bindings for every supported target. |
| `.cp3/packages/embedded/` | Tracked | Local or private dependency snapshots needed to restore the project. |
| `.cp3/packages/reference/` | Ignored | Downloadable packages restored from the lock. |
| `.cp3/build/`, `.cp3/cache/`, `.cp3/tmp/`, `.cp3/out/` | Ignored | Generated and temporary output. |

Project templates must allow Git to traverse the parent `.cp3/` and `.cp3/packages/` directories, and include native and embedded files even when broader rules ignore native binaries or archives. Recursively exclude generated outputs and reference installations from embedded snapshots.

After cloning, a project install verifies the committed SDKs and embedded snapshots, then restores the referenced packages from the lock. An author's original local dependency path is optional when its tracked snapshot is present. An explicit refresh can update that snapshot from the original source. A private referenced package still requires access to its repository or a verified cached artifact.

## 2. Manifest responsibilities

| File | Written by | Records |
| --- | --- | --- |
| `package.json` | Author / CLI | Project name, version, entry point, import names and version requirements, native binding names and optional full bundling. |
| `lock.json` | Installer | Resolved package graph, exact versions, installation modes, source identity, integrity and native SDK snapshots. |
| `cp3pak.json` | Packer | Published package metadata, native binding names and dependencies that must be obtained externally. |
| `native.json` | Native SDK installer | Common native interface configuration and available target SDKs. |
| `native/<binding>/native-project.json` | Author / native initializer | Build mode, source distribution, development watching and configuration for an author-maintained native source project. |

The author works with `package.json`. CP3 generates the other manifests. Generated schema revision fields allow CP3 to recognize and migrate previous formats. The revision numbers used here are proposed successors to the existing formats.

### Author's package.json

```json
{
  "name": "sdk",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "native": ["sdk"],
  "dependencies": {
    "logger": "1.2.3",
    "kafka": "^2.1.0"
  }
}
```

The dependency keys are import names in that project. Values are requested versions or ranges. Repository URLs and IDs, filesystem paths, selected versions and artifact integrity belong in the lock. The native binding name resolves to `.cp3/native/sdk/native.json` relative to the owning package, with `index.cp3` as the binding entry point.

When adding a dependency, the CLI accepts the source and version requirement and records the manifest entry and lock resolution together. Each requesting package has one dependency per import name. An author can explicitly assign an additional import alias when installing a second similarly named package; the lock records its actual package name and source identity.

### Version selection

| Requirement | Meaning |
| --- | --- |
| `1.2.3` or `=1.2.3` | Exactly 1.2.3. |
| `>=1.2.3` | 1.2.3 or a higher eligible version. |
| `^1.2.3` | Semantic-version-compatible range, here 1.2.3 through versions below 2.0.0. |

Use semantic-version precedence and ordinary caret behavior for versions below 1.0.0. A full bare version is exact. Partial versions such as `1.2` follow the existing range convention and cover its patch series. Reject malformed or unsupported requirements. The current engine-warning matcher accepts some unrecognized syntax, so package resolution requires strict validation.

Restore a valid existing lock without selecting newer releases. For a fresh resolution, share a compatible resolved artifact from the same source when available, otherwise choose an eligible release deterministically. A published reference also records the author's tested artifact; prefer that verified selection for a new edge when there is no compatible shared selection. Explicit updates may select newer versions allowed by the requirement. Incompatible requirements and distinct exact versions can coexist. Every resolution records exact versions and integrity in the root lock.

## 3. Installation source and distribution mode

| Installation source | Publication mode | Consumer requirement |
| --- | --- | --- |
| Local package folder | Embedded | Parent artifact and external references retained by the embedded package. |
| Public GitHub repository | Reference by default | Public release asset or its verified cached copy. |
| Private GitHub repository, author chooses Reference | Reference | Access to the release asset or its verified cached copy. |
| Private GitHub repository, author chooses Embed | Embedded | Parent artifact and external references retained by the embedded package. |

On a fresh GitHub resolution, CP3 queries repository metadata, obtains its repository ID and determines visibility. Public metadata may be accessible anonymously. Use existing GitHub authentication for private repositories. If CP3 cannot determine identity, visibility or access, report that failure and abort the dependency installation. A 404 may mean the repository is missing or inaccessible. Verify the specified release asset independently. A verified locked asset can be reused from cache. [GitHub repository metadata](https://docs.github.com/en/rest/repos/repos#get-a-repository) and [GitHub's 404 behavior](https://docs.github.com/en/rest/using-the-rest-api/troubleshooting-the-rest-api#404-not-found-for-an-existing-resource) describe the API.

Prompt the author at private dependency installation to select Reference or Embed. Persist the choice in the lock. Non-interactive installations must supply a choice when one is needed. Credentials stay in the user's authentication store. A public package may be bundled by choosing full bundling as described below.

Local and embedded dependencies are portable snapshots containing their package manifest, sources, relevant assets, native bindings and embedded children. The author's lock may preserve the original refresh source. The published artifact contains the snapshot and omits developer paths, private bundled repository origins and credentials. Remote references of embedded packages are still resolved recursively.

### Bundle all dependencies

To make a package self-contained, the author may set:

```json
{
  "name": "sdk",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "native": ["sdk"],
  "bundleDependencies": true,
  "dependencies": {
    "logger": "1.2.3",
    "kafka": "^2.1.0"
  }
}
```

The default is `false`, which follows the dependency modes in the lock. With `true`, the packer recursively materializes the entire resolved graph as package-owned embedded snapshots, including native bindings and available target variants. It converts each referenced dependency to an embedded child in the published copy. Every manifest in the resulting archive has an empty external dependency map. The packer uses verified locked artifacts and fails if a required artifact cannot be obtained.

Full bundling is an explicit distribution choice. It can increase archive size and requires permission to distribute the included material. Show the author which private, embedded and native content will be included before publication.


## 4. Package identity, storage and import resolution

A referenced package's identity contains its canonical source, package name, exact version and artifact integrity. A GitHub source namespace is `G-<repository-id>`, using the repository ID as a string. This distinguishes separate repositories owned by the same author. A future CP3 registry can assign package identifiers under `R-<registry-package-id>` without changing the import or resolution model for existing projects.

```text
.cp3/packages/reference/G-<repository-id>/<package-name>/<version>/
<owning-package>/.cp3/packages/embedded/<import-name>/<version>/
```

Every referenced version has its own directory in the project-wide reference store. Multiple versions of the same package from the same source can coexist. Normally, an embedded package's import name and package name are equal. An explicit alias uses the alias as its embedded directory name while retaining the actual package name in its own `cp3pak.json`. Each owner has one embedded version per import name.

In the root lock, package paths relative to the project's `.cp3/packages/` act as readable graph keys. Referenced keys encode source, name and version. Embedded keys include the containing package's path, preserving ownership even when the contents or names match other packages. Each key points to a verified artifact or snapshot and its resolved outgoing dependency edges.

### Conflicting package names

Suppose an application installs Analytics, which uses `sdk` from author A's repository, then directly installs `sdk` from author B.

```text
.cp3/packages/reference/
├── G-123/sdk/1.0.0/
├── G-456/sdk/1.0.0/
└── G-789/analytics/2.0.0/
```

| Importing scope | Import name | Resolved lock key |
| --- | --- | --- |
| Application | `sdk` | `reference/G-456/sdk/1.0.0` |
| Analytics | `sdk` | `reference/G-123/sdk/1.0.0` |

The compiler and language server look up the source file's owning package and follow its dependency edge. The application can use its declared `sdk` with the ordinary import name. If it wants to import both directly, it must declare a separate alias, for example `sdk-alt`. Two direct dependencies with the same import name in one scope produce a diagnostic and the existing declaration is preserved.

One verified referenced artifact can be shared by any number of dependents. A per-user content-addressed cache may reuse identical verified artifacts across projects, while each checkout retains its own graph. Embedded packages retain their own scope. Physical deduplication is allowed when exact content and logical ownership are preserved.

Types and compiled symbols are specific to their resolved package instance. Shared instances have shared type identities. Distinct packages' types and native handles cannot silently convert simply because their names match. Module resolution, code generation, incremental build/cache identities and the LSP must use the same scoped graph. Validate all package names and paths, including Windows case-insensitive collisions, reserved names and traversal.

## 5. Author's root lock.json

The lock contains the complete resolved dependency graph. Each dependency edge is an import name mapped to a package key, and each node contains its exact resolved identity, mode, origin, integrity and edges. The root also records the project's native SDK snapshots; SDKs inside installed packages are covered by their owning artifacts.

For the `sdk` author example:

```json
{
  "lockfileVersion": 2,
  "root": {
    "dependencies": {
      "logger": "embedded/logger/1.2.3",
      "kafka": "reference/G-67890/kafka/2.1.0"
    },
    "native": {
      "sdk": {
        "version": "1.2.0",
        "targets": [
          "x86_64-w64-mingw32",
          "x86_64-unknown-linux-gnu"
        ],
        "integrity": "sha256:3333333333333333333333333333333333333333333333333333333333333333"
      }
    }
  },
  "packages": {
    "embedded/logger/1.2.3": {
      "name": "logger",
      "version": "1.2.3",
      "mode": "embedded",
      "origin": {
        "kind": "local",
        "path": "../logger"
      },
      "integrity": "sha256:2222222222222222222222222222222222222222222222222222222222222222",
      "dependencies": {}
    },
    "reference/G-67890/kafka/2.1.0": {
      "name": "kafka",
      "version": "2.1.0",
      "mode": "reference",
      "origin": {
        "kind": "github-release",
        "repositoryId": "67890",
        "repository": "https://github.com/example/kafka",
        "tag": "v2.1.0",
        "asset": "kafka.cp3pak"
      },
      "integrity": "sha256:1111111111111111111111111111111111111111111111111111111111111111",
      "dependencies": {}
    }
  }
}
```

The local path is useful for explicitly refreshing the snapshot. Restoring the project uses its committed embedded content, so a different machine need not have that path. The same applies to a native SDK installed from a local directory or a private source. Record useful refresh provenance when available and verify the committed snapshot on restore.

Hash the exact downloaded archive bytes for referenced artifacts. For embedded and native snapshots, use a deterministic content hash over canonical relative names, file contents, supported executable modes and symlink targets. Avoid timestamps and machine-specific absolute paths. A published package's artifact integrity also covers the native and embedded content inside it.

## 6. Publishing a package

The packer derives portable metadata from the author's manifest and lock. The installed package has one package manifest, `cp3pak.json`. The author's `package.json` and root `lock.json` stay in the author project.

The published SDK package manifest contains the external Kafka requirement.

```json
{
  "formatVersion": 4,
  "name": "sdk",
  "version": "1.0.0",
  "type": "package",
  "main": "src/index.cp3",
  "native": ["sdk"],
  "dependencies": {
    "kafka": {
      "name": "kafka",
      "requirement": "^2.1.0",
      "source": {
        "kind": "github-release",
        "repositoryId": "67890",
        "repository": "https://github.com/example/kafka"
      },
      "tested": {
        "version": "2.1.0",
        "tag": "v2.1.0",
        "asset": "kafka.cp3pak",
        "integrity": "sha256:1111111111111111111111111111111111111111111111111111111111111111"
      }
    }
  }
}
```

An exact requirement pins the tested asset and integrity. A ranged requirement keeps the author's tested artifact and allows another eligible release from the same canonical source under the resolution rules in section 2. A selected version with different bytes is an integrity error.

Logger is already inside the SDK package. It needs no external declaration, since CP3 discovers it through the package-owned embedded directory and its own `cp3pak.json`. The installer validates the embedded children and their paths and rejects an alias that is declared both as an external reference and as an embedded dependency. Each embedded package's external references are resolved recursively. Full bundling converts those references to embedded children throughout the archive.

```text
sdk.cp3pak
├── cp3pak.json
├── src/
│   └── index.cp3
└── .cp3/
    ├── native/
    │   └── sdk/
    │       ├── native.json
    │       ├── index.cp3
    │       ├── include/
    │       └── targets/
    └── packages/
        └── embedded/
            └── logger/1.2.3/
                ├── cp3pak.json
                └── src/
```

Package the declared CP3 source, required assets, native bindings and embedded snapshots. For authored native libraries, include their source when the binding's `bundleSource` choice permits it and include compiled variants according to the distribution policy in section 8. Exclude the reference store, unvalidated external outputs, generated build outputs, temporary files and author-specific metadata or credentials. Validate the package entry point and paths before publication.

## 7. Consumer project

The application declares only the direct dependency it wants to import.

```json
{
  "name": "application",
  "version": "1.0.0",
  "main": "src/index.cp3",
  "dependencies": {
    "sdk": "1.0.0"
  }
}
```

CP3 obtains the SDK package, discovers its embedded Logger and installs Kafka into the shared reference store.

```text
application/
├── package.json
├── lock.json
├── src/
└── .cp3/
    └── packages/
        └── reference/
            ├── G-12345/sdk/1.0.0/
            │   ├── cp3pak.json
            │   ├── src/
            │   └── .cp3/
            │       ├── native/
            │       │   └── sdk/
            │       └── packages/
            │           └── embedded/
            │               └── logger/1.2.3/
            │                   ├── cp3pak.json
            │                   └── src/
            └── G-67890/kafka/2.1.0/
                ├── cp3pak.json
                └── src/
```

The consumer's lock records the SDK package's edges to its own bundled Logger and to the shared Kafka release.

```json
{
  "lockfileVersion": 2,
  "root": {
    "dependencies": {
      "sdk": "reference/G-12345/sdk/1.0.0"
    },
    "native": {}
  },
  "packages": {
    "reference/G-12345/sdk/1.0.0": {
      "name": "sdk",
      "version": "1.0.0",
      "mode": "reference",
      "origin": {
        "kind": "github-release",
        "repositoryId": "12345",
        "repository": "https://github.com/example/sdk",
        "tag": "v1.0.0",
        "asset": "sdk.cp3pak"
      },
      "integrity": "sha256:4444444444444444444444444444444444444444444444444444444444444444",
      "dependencies": {
        "logger": "reference/G-12345/sdk/1.0.0/.cp3/packages/embedded/logger/1.2.3",
        "kafka": "reference/G-67890/kafka/2.1.0"
      }
    },
    "reference/G-12345/sdk/1.0.0/.cp3/packages/embedded/logger/1.2.3": {
      "name": "logger",
      "version": "1.2.3",
      "mode": "embedded",
      "origin": {
        "kind": "embedded",
        "owner": "reference/G-12345/sdk/1.0.0"
      },
      "integrity": "sha256:2222222222222222222222222222222222222222222222222222222222222222",
      "dependencies": {}
    },
    "reference/G-67890/kafka/2.1.0": {
      "name": "kafka",
      "version": "2.1.0",
      "mode": "reference",
      "origin": {
        "kind": "github-release",
        "repositoryId": "67890",
        "repository": "https://github.com/example/kafka",
        "tag": "v2.1.0",
        "asset": "kafka.cp3pak"
      },
      "integrity": "sha256:1111111111111111111111111111111111111111111111111111111111111111",
      "dependencies": {}
    }
  }
}
```

Logger's original local path is absent from the consumer's lock. The parent artifact contains it, and its scoped identity preserves the dependency relationship. Kafka can be shared with any other package resolving the same release.


## 8. Native SDK ownership and multiple platforms

A native binding lives inside the package that installed it, under `.cp3/native/<binding-name>/`. An application can own native bindings directly. The installed `sdk` package owns its native SDK inside the package version's own `.cp3/native/` directory.

A multi-platform SDK exposes one consistent public CP3 interface. The author can install SDK variants for several targets in one operation or add them individually. Each variant uses the actual target's library artifacts and suitable SDK/toolchain environment.

### Authoring a native library from source

CP3 supports two ways to populate its package-owned native binding directory. `cp3 native-install` imports an existing SDK or supported header. The proposed `cp3 init-native` workflow initializes a C/C++ source project within the owning CP3 project. CP3 can compile these sources itself or import the output produced by the author's external build tools. Both routes generate the same installed SDK and binding metadata and use the existing native import mechanism and package distribution rules.

The interactive initializer asks for:

1. Binding name and optional description.
2. Starter language (C or C++) and initial target (the current compiler target by default).
3. Build mode (CP3-managed or external compiler/build system). For external mode, also request the command to build the native library.
4. Whether to include the native C/C++ source in the published package. Including source enables portable consumer-side builds when the selected build mode and dependencies permit them.
5. Whether `cp3 dev` should watch this native project (No, recommended default; Yes enables native rebuild or output-import watching). Native compilation may extend development restart times despite incremental caching.

The initializer creates conventional source files and a compact native project manifest. It adds the binding name to `package.json` and its source origin and build mode to the root lock. Reject a name already occupied by another binding and preserve existing source files. Initialization records a pending source project; validated target entries and integrity are added after successful compilation or import. A non-interactive form can accept the same fields.

```text
sdk/
├── package.json
├── lock.json
├── src/
│   └── index.cp3
├── native/
│   └── sdk/
│       ├── native-project.json
│       ├── include/
│       │   └── sdk.h
│       └── src/
│           └── sdk.cpp
└── .cp3/
    └── native/
        └── sdk/
            ├── native.json
            ├── index.cp3
            ├── include/
            └── targets/
```

The root `native/` directory contains editable source projects. Their generated SDK snapshots are installed under `.cp3/native/` and follow the same ownership, platform validation and Git tracking rules as imported SDKs. Temporary objects and generated build files go under `.cp3/build/` or `.cp3/cache/`.

For a simple source project, `native-project.json` can be as small as the following example. The manifest's `name` must match the binding registered in `package.json` and the native source project directory. The initializer records conventional source/header locations and target library declarations, all of which are configurable. `includeDirs` and `headers` are paths relative to the native source project root.

```json
{
  "name": "sdk",
  "description": "Example native SDK implementation",
  "buildMode": "cp3",
  "watchUnderDev": false,
  "bundleSource": true,
  "includeDirs": ["include"],
  "headers": ["include/sdk.h"],
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    }
  }
}
```

By convention, CP3 builds C and C++ implementation files under `src/` according to their extensions, using its selected native toolchain and supported language standards. The initializer supplies an ordinary public header and implementation, with C-compatible exports (including `extern "C"` guards for C++) when appropriate. CP3 generates or configures public symbol exports for the target. The default native build output is a shared library to support owner-specific loading; an author can explicitly select static linkage when appropriate. Native functions use the existing C/C++ interop support, including its supported C++ declarations and explicit adapters for unsupported API shapes. An authored source project needs no additional Python or shell script for the conventional build.

For advanced CP3-managed projects, the source manifest can specify explicit source lists, private include paths, language standards, compiler definitions, linkage, system library names and required native bindings from the same owning CP3 project (for example a separate compression SDK). Resolve those bindings by their declared names and selected target instead of linking every installed library. Validate their ABI and native build dependency graph. Target records can configure the SDK outputs, target-specific compiler settings and system dependencies. The common public header list and exposed interface apply to all targets. Target-specific supplemental include paths and definitions may be used for native layout and configuration details.

#### External compiler and build system

An author who chooses external mode receives an additional `out/` directory in the native source project by default. They may use CMake, Ninja, Make, their own compiler invocation or another build tool. The author declares their external build command as a string in `scripts.build` in `native-project.json`, leaving room for additional script types. CP3 invokes that command when a fresh native variant is required and validates the resulting SDK. For example:

```text
native/sdk/
├── native-project.json
├── include/sdk.h
├── src/sdk.cpp
└── out/
    ├── x86_64-w64-mingw32/
    │   ├── lib/
    │   └── runtime/
    └── x86_64-unknown-linux-gnu/
        ├── lib/
        └── runtime/
```

The source-project manifest for an external CMake-based library could look like this. The author supplies the matching CMake project and presets; the command is illustrative.

```json
{
  "name": "sdk",
  "description": "Example native SDK implementation",
  "buildMode": "external",
  "scripts": {
    "build": "cmake --preset cp3-native && cmake --build --preset cp3-native"
  },
  "watchUnderDev": false,
  "bundleSource": true,
  "includeDirs": ["include"],
  "headers": ["include/sdk.h"],
  "outputDir": "out",
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    },
    "x86_64-unknown-linux-gnu": {
      "linkLibraries": ["lib/libsdk.so"],
      "runtimeLibraries": ["runtime/libsdk.so.1"]
    }
  }
}
```

The default external output root is `out`. Each target's output directory defaults to `<outputDir>/<target>`. A target can optionally declare its own `outputDir` relative to the native source project root, overriding that default. The listed `linkLibraries` and `runtimeLibraries` are relative to the selected target's output directory. Both can be empty when the binding needs no library of that kind. Paths are configurable, relative to their documented roots, validated inside the owning source project or target output, and recorded in the generated build fingerprint. CP3-managed mode stages the same target outputs internally; its build configuration may optionally specify a persistent output location. Initializer-generated Git rules exclude the configured external output locations.

CP3 runs the script from the native source project directory using the host's documented command runner. It supplies the requested target using `CP3_NATIVE_TARGET` and the absolute fresh output directory using `CP3_NATIVE_OUT`; the author's build command can use these values to select its compiler, configuration and SDK destination. The script must terminate after producing the complete target's link and runtime libraries in the supplied output directory. It may run any required external build tool. The author is responsible for making the command usable on its intended build hosts, including any target dispatch, required compiler, SDK and other build tools.

Public headers come from the configured common `headers` and `includeDirs`, with optional target configuration headers in the target output. After `scripts.build` succeeds, CP3 validates the declared native artifacts and the public header bindings using the same SDK import pipeline and atomically promotes the completed output to the configured target output directory and the installed SDK to `.cp3/native/<binding>/`. Keep the output tree Git-ignored; the validated installed SDK snapshot follows the usual native tracking rules. Missing declared libraries or ambiguous outputs produce an explicit error. A failed or incomplete script cannot be treated as a successful build through leftover artifacts in the output directory.

Before the regular CP3 build or run, resolve the native build dependency graph and prepare the required native variants in dependency order. Reuse a compatible verified artifact when its fingerprint matches. Invoke the declared external script or CP3-managed compiler only when the native build is missing, its inputs changed, its toolchain or target changed, or its cached output is invalid. The fingerprint includes the declared script, authored source and build files (excluding generated output), headers, native dependency artifacts, target and build-tool identity. Authors can declare additional file and environment inputs used by external builds. This avoids re-running the script on every unchanged invocation. The first build and a deliberate rebuild must remain possible. CP3 waits for successful script completion, validates the fresh output, writes the resulting SDK and lock/cache records, then continues compiling the CP3 program. A failure preserves the last verified SDK and reports the binding, command, requested target and diagnostics. A manual SDK import remains available through `native-install` for libraries built separately.

Bundled source build commands are covered by the package artifact's integrity and are executed as part of building that dependency. Dependency installation/download only resolves and verifies artifacts; the script is needed when a build actually requires a source variant. CP3 executes declared commands rather than discovering executable scripts by filename. For a referenced or embedded source package, run the command from its own derived build workspace so the original installed snapshot remains intact. Binary-only publications omit source build inputs and their executable commands.

#### Development watching

On entry to `cp3 dev`, ensure the required native variant is available. With `watchUnderDev: false`, changes in the native source tree do not initiate a development rebuild; a deliberate build or restart is needed to activate source changes. Continue to use the last verified generated binding in the running development process. With `watchUnderDev: true`, watch compile-affecting source, headers and configuration, debounce changes, use the incremental native cache, and restart the CP3 development process only after the new SDK and bindings validate. CP3-managed projects invoke the selected compiler and external projects invoke their declared script. This preference applies to the project's own editable native source; a published dependency's watch preference does not launch a watcher in the consuming application. Generated artifacts must not trigger repeated rebuilds. Preserve the existing valid SDK and application on a failed native rebuild.

#### Build and lock lifecycle

- `cp3 init-native` scaffolds the source project and records its binding. The first CP3 build compiles it (CP3 mode) or runs the declared script and imports its completed target output (external mode), discovers the public header declarations, validates the generated binding and installs the resulting SDK. Imported SDKs continue to use the `native-install` path.
- Subsequent builds use a fingerprint of the source files, public and private headers, compile-affecting build configuration, selected target, toolchain/ABI, and resolved native dependencies. Reuse a verified compiled variant while its inputs match. Rebuild and regenerate binding metadata when those inputs change. Merely adding another desired target does not invalidate an existing compatible build.
- The `native-project.json` targets map identifies author-selected targets and their expected outputs. The installed `native.json` describes validated variants, and the root lock records each successful build or import's input fingerprint and snapshot integrity. Source changes invalidate outdated target builds; stale binaries are excluded from supported-target reporting and publication until refreshed. For a source-bundled package, additional targets can be built by consumers when the source and its requirements support them. CP3-managed source builds infer conventional outputs for additional targets; an external source project's build recipe and its declared output layout must allow CP3 to resolve the required target's outputs. A failed build does not replace the last verified SDK snapshot.
- Keep the native source origin, project-relative path, build mode and per-target input fingerprints and integrity in the root lock. A pending source project can have an empty validated target list. `native-project.json` records the author's source, development and build choices; the lock records the actual resolutions and validated outputs.
- Before packing, check the common interface and the integrity of every precompiled variant to be included. Build missing or stale requested cache variants using the selected CP3-managed toolchain or external script, with a compatible target build environment. A public API change establishes a new common interface and invalidates the previously generated target bindings until rebuilt. Binary-only publication requires all advertised targets to have current verified artifacts. Source-bundled publication can defer other target builds to the consumer.

For an authored binding, the following illustrates the `root.native.sdk` record in the existing lock model after a successful target build. These records are generated by CP3.

```json
{
  "version": "1.0.0",
  "origin": {
    "kind": "source",
    "path": "native/sdk",
    "buildMode": "cp3"
  },
  "targets": ["x86_64-w64-mingw32"],
  "builds": {
    "x86_64-w64-mingw32": {
      "inputFingerprint": "sha256:5555555555555555555555555555555555555555555555555555555555555555",
      "integrity": "sha256:6666666666666666666666666666666666666666666666666666666666666666"
    }
  },
  "integrity": "sha256:7777777777777777777777777777777777777777777777777777777777777777"
}
```

This lock entry describes a library whose Windows variant has completed. Other targets may be compiled by the author or, if source is bundled, subsequently by a consumer. The SDK version can inherit the owning project version unless the author explicitly defines a separate native library version. Use atomic staging for generated target variants so a partially completed native build cannot replace a previously verified binding.

#### Source distribution and binary caching

| Author's choice | Published files | Consumer behavior |
| --- | --- | --- |
| `bundleSource: true`, no binary cache requested | Native source project, build configuration, common headers and public CP3 binding | Build the required target from source and cache the derived SDK locally. |
| `bundleSource: true`, selected binary caches | Same source plus current verified compiled SDK variants for the selected targets | Reuse a compatible cached variant, or build from the bundled source for another target. |
| `bundleSource: false` | Validated compiled variants, common headers and generated bindings | Use a matching compiled SDK. Other targets are unavailable until the author publishes a compatible variant in a new release. |

Use the existing `package.json` setting `build.cacheBinary` to select optional precompiled variants for source-bundled native projects. `true` selects the current platform, an array such as `["windows-x64", "linux-x64"]` selects specific OS/architecture platforms, and `false` or omission leaves compilation to the consumer. Resolve the selected platform to the exact compatible ABI/toolchain target and record the full target identity and fingerprints for every cached SDK. A native library published without source must carry its verified compiled variants regardless of this cache setting; those are required native payloads.

The current CP3 source package packer accepts `build.cacheBinary` but intentionally ignores it for source package archives. This design requires extending that configuration to native-source SDK variants; it must not assume existing packaged-binary cache behavior works already. See [current packer](src/cli/src/commands/pkg/pack.cpp) and [cacheBinary parser](src/cli/src/pkg/cache/cache_binary.cpp).

For source distribution, include `native/<binding>/native-project.json`, the required headers, source files and declared build inputs in the published package. Retain common native interface metadata produced from at least one verified author build. Exclude the unvalidated `out/` directory and temporary build products. Generated `native.json` identifies the bundled source project by its owning-package-relative path and build mode. Separately record the targets validated by the author and the compiled variants actually included; the `targets` library records describe only included binaries. On consumer compilation, reuse a verified compatible precompiled target when present, otherwise build from the bundled source under the consumer's project cache. Key derived native results by the owning artifact, source/build fingerprints, target and toolchain ABI. Derived caches must not modify immutable release artifacts or the resolved artifact hashes in the root lock.

When an external source project has no matching binary, CP3 materializes the bundled source into a writable project-cache workspace for the selected target and executes its declared script there. Import and validate the resulting SDK through the same pipeline, preserving the original referenced or embedded package content. Both CP3-managed and external source projects can rebuild automatically. Native source files and build configuration are covered by the containing package integrity; consumers must have the required compiler, external tools, SDK and native dependencies for a successful source build.

### Installed SDK layout

```text
.cp3/native/sdk/
├── native.json
├── index.cp3
├── include/
│   └── sdk.h
└── targets/
    ├── x86_64-w64-mingw32/
    │   ├── lib/
    │   │   └── libsdk.dll.a
    │   ├── runtime/
    │   │   └── sdk.dll
    │   └── bindings.json
    └── x86_64-unknown-linux-gnu/
        ├── lib/
        │   └── libsdk.so
        ├── runtime/
        │   └── libsdk.so.1
        └── bindings.json
```

The common SDK headers reside under `include/`. If the SDK requires target-specific configuration headers, a target directory may have an additional `include/` directory, provided it produces the agreed public CP3 interface. Exact target triples distinguish operating system, architecture and toolchain environments.

### Proposed native.json

```json
{
  "schema": "cp3-native-binding/2",
  "id": "sdk",
  "version": "1.2.0",
  "abi": "c",
  "headers": ["sdk.h"],
  "defines": [],
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    },
    "x86_64-unknown-linux-gnu": {
      "linkLibraries": ["lib/libsdk.so"],
      "runtimeLibraries": ["runtime/libsdk.so.1"]
    }
  }
}
```

The header list is global and relative to the binding's include roots. The ABI family (`c` or the appropriate C++ family) and common definitions apply to the binding. Link and runtime paths are relative to their selected target directory. Actual library filenames come from the supplied SDK.

For an authored, source-bundled SDK binding named `sdk`, the generated manifest also identifies the source project and the targets validated by the author. If both of the authored project's desired binary caches were prepared, an example installed manifest is:

```json
{
  "schema": "cp3-native-binding/2",
  "id": "sdk",
  "version": "1.0.0",
  "abi": "c",
  "headers": ["sdk.h"],
  "source": {
    "path": "native/sdk",
    "buildMode": "external",
    "validatedTargets": ["x86_64-w64-mingw32", "x86_64-unknown-linux-gnu"]
  },
  "targets": {
    "x86_64-w64-mingw32": {
      "linkLibraries": ["lib/libsdk.dll.a"],
      "runtimeLibraries": ["runtime/sdk.dll"]
    },
    "x86_64-unknown-linux-gnu": {
      "linkLibraries": ["lib/libsdk.so"],
      "runtimeLibraries": ["runtime/libsdk.so.1"]
    }
  }
}
```

The installed SDK paths are normalized to the portable binding layout. Source project header and output paths may differ, and the installer preserves the relative include structure needed to resolve those headers while verifying for path collisions. The `source.path` is relative to the package owning the binding. The external command is read from that source project's `native-project.json`; the generated manifest records the source location, public interface and installed artifacts. For a source-bundled variant with no binary cache, the corresponding compiled target library records are absent even if `source.validatedTargets` identifies the author's successfully built targets.

The CP3 entry point, `index.cp3`, is common across targets. Each target's generated `bindings.json` contains the actual native signatures, calling conventions, type representations, layouts, ABI and toolchain metadata required by the compiler. Even identical headers may describe platform-dependent native type representations, so the implementation validates each target independently while keeping a consistent CP3 API.

### Cross-platform validation

When adding an SDK target:

1. Parse the declared headers with the selected target triple, definitions, SDK include roots and any required target configuration headers.
2. Generate the target's CP3-visible functions, classes, enums, types and signatures. Compare this interface with the binding's existing common interface.
3. Reject incompatible public interfaces. Allow the author to choose a common exposed subset when generating the binding.
4. Validate the SDK's library architecture, available symbols, relevant native layout and ABI metadata. Generate the target binding data and compile/link the native bridge with the supported toolchain.
5. Install and update the SDK integrity only after validation succeeds. Preserve other validated compatible targets.

Cross-compiling or parsing a Windows or Linux SDK from a different host requires the target's SDK and toolchain environment. The target-specific runtime integration tests must also execute using the appropriate OS and architecture. [Clang cross-compilation guidance](https://clang.llvm.org/docs/CrossCompilation.html) describes target selection.

The package archive carries validated SDK targets, native source when configured, or both. The compiler selects the requested build target, builds a bundled source variant where required and permitted, and stages its required runtime files, verifying ABI compatibility with the actual toolchain. If a binary-only binding lacks the selected target or a source build cannot produce it, report its owning package, binding and required target. Initial releases use a single multi-target package artifact. A later extension may support separately pinned and verified target-specific assets, without changing the package identity model.

### Platform information on installation

For a successful package installation, CP3 examines that package's complete resolved dependency graph, including its embedded packages and transitive references. A pure CP3 package with no native dependencies can use the ordinary success message. When a package or any of its dependencies owns a required native binding, the success message also lists the supported build targets.

For a package using binary-only native bindings, compute its effective supported targets as the intersection of their validated target sets across the resolved closure. Each entry identifies the operating system, processor architecture and relevant ABI/toolchain environment. Listing each available SDK's targets independently could advertise a combination that cannot build the entire package.

For example:

```text
Installed sdk@1.0.0
Supported platforms:
  Windows x86-64 (MinGW)
  Linux   x86-64 (GNU)
```

Report targets in a stable order with full target identifiers when needed to distinguish ABI variants. A package can be installed on a host outside its compiled target set for cross-platform development. Explain the host mismatch and whether a source build is available. For source-bundled bindings, distinguish included precompiled targets from additional potentially buildable targets. An author-validated target can be identified as such even when it is packaged as source only. Other target support requires actual source compilation and validation; source availability alone cannot guarantee compatibility. The same limits apply to the package's transitive dependencies. If the package includes external-mode source, indicate that a compatible external toolchain and its declared build script are required when no matching binary is present.

```text
Installed sdk@1.0.0
Precompiled targets: Windows x86-64 (MinGW)
Native source available: additional targets build on demand
```

When calculating the entire application's potential targets, intersect hard binary-only constraints across the dependency graph. A source-bundled dependency may compile additional targets within those constraints; listed precompiled targets are an optimization rather than a hard limit. Reject a graph if its required binary-only bindings have no common target. Report newly narrowed platform support when adding dependencies. Advertised support is based on validated SDK metadata and does not imply runtime tests have been executed on every target by the current host.

### Native library conflicts

Suppose Kafka uses `ad.dll` to add two integers while the SDK package uses another `ad.dll` to concatenate two strings. Both SDKs can be stored in their own native binding directories.

For independent dynamic libraries, load the exact absolute path and resolve functions through its library-specific handle (Windows uses `LoadLibraryEx` and `GetProcAddress`; Linux uses `dlopen` and `dlsym`). Cache resolved typed entry points per owning native binding. Preserve native calling conventions, C++ bridges and object lifetime requirements.

Native libraries can themselves import other native libraries by name. Windows may resolve a dependency to an already loaded DLL of the same name. Linux shared objects and statically linked libraries also have dependency and symbol resolution constraints. Renaming a file alone leaves dependent binaries' recorded imports intact. Where a supported toolchain permits safe rebuilding, relinking or a validated import/dependency-name transformation, assign unique staged binary names and consistently update every affected dependency reference. Preserve installed and published artifacts intact.

If CP3 cannot guarantee the intended native binding, fail the build with both package owners, target, conflicting filenames or symbols and their dependency chains. The first implementation must support independent handle-based loads where possible, and diagnose unresolved cases. Arbitrary precompiled native library isolation requires platform-specific verification.

References: [Windows DLL search order](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-search-order), [Windows export lookup](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getprocaddress), [Linux dynamic loading](https://man7.org/linux/man-pages/man3/dlopen.3.html).

## 9. Dependency graph, integrity and recovery

A transitive dependency is one required by another dependency. An application using the SDK package obtains Kafka even if its own source never imports Kafka.

Traverse the graph recursively, tracking resolved instances on the active dependency path and instances already visited. A repeated active instance is a genuine cycle. Reject it during installation or packing, show the complete cycle and keep the previous project resolution intact. A completed instance can be shared by multiple edges.

Different versions represent different instances. This finite relationship is valid:

```text
Kafka 2.0.0 → SDK 1.0.0 → Kafka 1.0.0
```

A genuine cycle is rejected:

```text
Kafka 2.0.0 → SDK 2.0.0 → Kafka 2.0.0
```

Use the resolved identity, including canonical source and version, during this check. Preserve logical identity when traversing embedded packages so full bundling cannot recursively unfold a cyclic graph. Validate on installation, restore, pack and build.

### Immutable versions

Once a release's source, package name, version and integrity are recorded, downloads for that version must match the recorded artifact. A modified release asset produces an integrity failure with the expected and actual hash. The publisher must restore the original bytes or release a different version. Neither an install nor an update silently replaces the old integrity with a new hash for the same release.

On first resolution, the artifact hash is recorded in the lock and published dependency pins. Detecting a historical replacement on a completely new installation requires trusted previously published integrity information. A future CP3 registry should enforce immutable version publication and expose its authoritative integrity records.

### Installation and recovery

- Resolve and validate the new dependency graph and stage missing files, checking names, sources, versions and integrity before committing project changes.
- Update manifest, lock and required snapshots as a recoverable operation. A failed or interrupted installation leaves the previous resolution usable.
- A locked install validates the declared requirements and graph; it verifies tracked native and embedded snapshots and restores absent references. A modified or missing committed snapshot requires the original verified content or an explicit author refresh.
- An explicit update can select eligible versions and update the corresponding dependency edges. Changes of source or import alias require an explicit dependency change.
- Removing a dependency removes the edge and allows cleanup of unreachable installed versions. Retain references used by other dependents and keep embedded content attached to its owner.
- Validate archives and canonical source identity before installing. Reject path traversal, unsafe archive links and conflicting paths. Surface which dependency chain requested a failed package.

Provide a dependency-tree view exposing the same graph, including shared versions, embedded dependencies and external references. An application can use a verified artifact cache across projects while retaining its independent lock and import resolution.

## 10. Implementation and migration

The current CLI uses a flat `.cp3/lock.json`, GitHub release assets, and a package archive format that also carries the author manifest. Its native metadata describes a single target. See the [current lockfile](src/cli/src/pkg/remote/lockfile.cpp), [packer](src/cli/src/commands/pkg/pack.cpp), [GitHub installer](src/cli/src/pkg/remote/github_install.cpp), [version matcher](src/cli/src/pkg/manifest/semver.cpp) and [native bundling](src/cli/src/pkg/remote/native_pack.cpp).

Keep a reader for supported legacy manifests, lockfiles and archives. Migrate the hidden flat lock to the root graph format, reconstructing package edges from declarations and artifacts if legacy information is insufficient. Move old installations and single-target native bindings to the new owner-specific layout after validation. Legacy packages retain their supported import semantics. New archives use the single generated `cp3pak.json` format. Unsupported schema revisions must produce a clear compatibility diagnostic.

Update the package CLI, compiler module resolver, type and symbol identities, incremental build, native SDK installer and LSP consistently. Project templates and package-management documentation should teach the new tracking and restore/update workflow. The first remote provider remains GitHub releases; a registry provider can be added using the same resolution and naming model. Building dependencies directly from Git source checkouts would require its own explicitly supported source and build descriptor.

### Verification scenarios

| Scenario | Required result |
| --- | --- |
| Clean clone of author project | Native SDKs and embedded snapshots are present; references restore from the root lock. |
| Twenty dependents use one identical release | A single referenced artifact is shared. |
| Requests for different versions | Both versions coexist and each import follows its locked edge. |
| Two repositories publish `sdk` | Both references coexist; each owner resolves its declared source. |
| Two direct imports with the same name | Clear alias-conflict diagnostic; an explicit alias permits both. |
| Local or private embedded Logger | Consumer needs neither the original local path nor the bundled repository's credentials. |
| Embedded package has a public dependency | Its reference resolves recursively and is shared where compatible. |
| Full bundling | The dependency graph is self-contained and each embedded import resolves correctly. |
| Private reference without access | Installation fails with the dependency chain and the previous graph remains usable. |
| Locked range and explicit update | Restore preserves the selected version; update selects an eligible version. |
| Published release bytes change | Reject the integrity mismatch and retain the previous lock. |
| Finite cross-version relationship and genuine cycle | Finite chain succeeds; cycle is rejected during resolution. |
| Interrupted installation | Recover a consistent prior or completed project resolution. |
| Multi-target SDK | One CP3 interface builds and runs with the appropriate target library. |
| Initialize and build a conventional C or C++ native project | Source, registration and lock origin are created; the normal build compiles and installs a native binding that can be imported through the current native mechanism. |
| Edit a native project and build again | Source or configuration changes invalidate the affected cache; only current validated targets are advertised or packed. |
| Native source project uses another native binding | The source build follows its declared native dependency, matching target and ABI; missing variants or cycles are diagnosed. |
| Install an authored native binary-only package | Consumer obtains validated compiled SDKs and bindings; unsupported target requests fail. |
| Install a source-bundled native package | Consumer reuses a matching precompiled variant when available and otherwise builds a compatible target from the bundled source. |
| Native source watching enabled or disabled | Disabled is the default; enabled rebuilds or imports validated SDKs incrementally and restarts the dev process once per successful change. |
| External native build backend | Run the declared script only when required, wait for completion, and import validated target outputs. Missing, invalid or stale outputs are diagnosed, and prior validated SDKs survive failures. |
| Configured native source and output paths | The external command receives its target-specific staging path; declared headers, link libraries and runtime files map into portable installed paths. Conflicting or missing paths are rejected. |
| Unchanged native source and normal run | Reuse the validated cached SDK without invoking its external script or recompiling it. A changed input triggers a new native build before the CP3 build or execution. |
| Install native-backed or pure CP3 packages | Report the native-backed package's effective supported OS/architecture/ABI targets, including transitive dependencies. Pure CP3 packages retain the ordinary success message. |
| Binary-only native target sets differ between dependencies | Advertise only their intersection, explain any host mismatch, and reject a graph with no common target. Source-bundled dependencies can attempt additional builds within those constraints. |
| Target SDK exposes incompatible API | Adding it fails without replacing the existing binding. |
| Conflicting native library names | Correct independent loads in supported cases, clear build failure for unresolved conflicts. |
| Legacy lock, archive and SDK | Supported packages migrate or load with documented compatibility behavior. |

The architecture establishes package ownership, scoped resolution, reproducibility and multi-target SDK distribution. Native linker/loader integration, migration details and the supported platform matrix require implementation and verification against the actual compiler and real SDKs before release.

---

# CP3 standard JSON design

**Status** — Agreed scope for a future implementation. Examples show proposed syntax. Details marked open still need a decision.

## Keep CP3 statically typed

When the shape is known, keep using `JSON.parse<T>(text)`. It checks the whole input against `T` before returning. When the shape is unknown, omitting the type argument gives one fixed type, `JSON.Value`. Parsing still checks the entire JSON syntax. Only the application-specific shape check moves to the point of extraction.

```ts
import JSON from "std/json";

const data = JSON.parse('{"users":[{"age":22}]}');
const field = data.users[0].age;             // JSON.Value
const same = data["users"][0]["age"];        // JSON.Value
const age = field.as<i32>();                 // i32
const next = age + 1;                        // valid
const invalid: i32 = field;                  // compile-time error
const invalidSum = field + 1;                // compile-time error
```

A JSON value represents an object, array, string, number, boolean or null. It cannot hold arbitrary CP3 values, call arbitrary methods or implicitly convert to a concrete type. No language-wide `any` or change to ordinary member checking is required.

Dot access on `JSON.Value` is shorthand for a literal key. Brackets also handle computed keys, array indexes and keys like `"first.name"`. Brackets always refer to data, including keys named `"as"` or `"tryAs"`. Only declared methods can be called.

- `as<T>()` checks the selected value using the same rules as typed parsing. A mismatch throws a catchable error. The string `"22"` does not satisfy `i32`.
- `tryAs<T>()` performs the same check and returns an optional result on mismatch. It can also check a whole subtree against an interface.
- A misspelled key on a JSON value can escape compile-time detection. On a typed interface the compiler still catches it. Prefer typed parsing for known contracts.

**Open** — Decide how missing keys, invalid indexes and traversal through a scalar behave. An absent key must remain distinguishable from JSON null. If lookup throws before `tryAs` runs, that method alone cannot make a chain safe. Also settle how optional extraction represents a successful nullable result.

## Stream records through the existing parser

Keep `write(chunk)`, `end()`, typed callbacks and existing path selection. Allow an omitted type argument to deliver `JSON.Value`. Offer optional callback metadata for the matched value's path, byte range and source location. Use zero-based byte offsets with an exclusive end, measured from the start of the input across all chunks.

```ts
const parser = JSON.parser("$.users.*", (user, info) => {
    console.log(info.start, info.end, user.name.as<string>());
});
parser.write(chunk);
parser.end();
```

For `{"users":[{"name":"A"},{"name":"B"}]}`, `$` means the root, `.users` selects the array and `.*` delivers each immediate child. The callback runs twice. The application can store offsets for later reads.

Support NDJSON and JSONL as names for the same line-delimited format through `JSON.parser`. Each nonblank line contains one complete JSON value. Handle split records, CRLF and a final record without a newline. Ordinary JSON may span lines, so line framing must be explicit. No separate line parser is needed.

**Open** — Choose the parser option syntax and how callers receive malformed-line errors and opt into continuing at the next line.

## Open a large file without building a tree

Keep the entry point small. `const file = await JSON.open(path)` opens a read-only memory mapping. Opening must not require parsing the document or building an index. Mapping provides access to file bytes. Finding an arbitrary array element may still require scanning earlier bytes.

The minimum capability is reading a bounded byte range and releasing the mapping. Reuse existing file and Buffer conventions where possible. An application can feed ranges into the parser, retain selected offsets and read just those ranges again. A text viewer can display malformed input without parsing it first.

**Open** — Finalize the handle surface, ownership of returned buffers after close and whether the mapping primitive belongs in `std/fs` underneath `JSON.open`. No document, node or editor API is agreed here.

## Report validation failures

Keep the existing boolean `JSON.verify<T>(text)`. Add `JSON.validate(text)` for JSON syntax and `JSON.validate<T>(text)` for syntax plus shape. Return a structured result for invalid input so tools can display the first failure.

```ts
const result = JSON.validate<User>(text);
if (!result.valid) {
    const error = result.error;
    console.log(error.message, error.path);
    console.log(error.offset, error.line, error.column);
}
```

Report a zero-based byte offset and one-based line and column. Include the path when known. For example, a type mismatch at `$.users[1].age` points to the age of the second user. Syntax errors may occur before a path is known.

## Look up a path supplied at runtime

Support JSON Pointer lookup for a single value. With a fixed path, write `data.users[1].age`. When the user supplies a path as text, use `data.at("/users/1/age")`. Both select the same `JSON.Value`.

Split the pointer at slashes and walk one segment at a time. On an object, `1` is the key `"1"`. On an array it is index 1. The empty pointer selects the root. Within a segment, `~1` represents a slash and `~0` represents a tilde. Unlike the streaming selector, a pointer has no wildcard.

## Scope boundary

The library supplies checked access, parsing, diagnostics and bounded access to source bytes. Applications choose their own indexing, paging, search, editing and recovery workflows. This proposal adds no JSON constructors, mutation suite, query language, schema inference or viewer-specific commands.
