---
title: How reuse decides
---
Incremental builds are efficient because they perform the minimum required recompilation. This lesson describes the rules used to determine reuse or rebuilding, so that an unexpected rebuild, or an unexpected absence of rebuilding, is explicable. In summary: **every cached artifact is keyed by all inputs that could change its bytes; if any input changes, that artifact, and only that artifact, is rebuilt.**

## Cache key components

For a compiled module object, the key combines:

1. **Generated content** — the C++ text for that unit. Edit a comment-ish body in CP3 and the generated C++ changes accordingly; identical generated text means identical inputs.
2. **Profile key** — the profile name plus every optimisation switch and level (`-O` level, LTO on/off, native ISA on/off, unrolling, math-errno handling, PGO profile identity by path+size+timestamp, PGO-generation template). Flip `--no-lto` and old objects retire instead of being silently reused under new settings.
3. **Compiler identity** — the Clang program path, its exact parsed version, its target flags, the language standard (`c++23`), and the bundled sysroot version when present. Change toolchain, change objects.
4. **Interface fingerprint** — for per-module units, a hash of the shared program header plus the runtime tree fingerprint. A body-only edit keeps dependent units; an interface edit (signature, shape) retires them. The whole runtime include tree is fingerprinted as one unit, deliberately: touch a runtime header, and affected objects rebuild.
5. **Native-backend flags** — include roots and defines from imported native bindings are fingerprinted into steps such as the precompiled header, so a binding change cannot reuse objects built for a different configuration.

In addition, the **semantics epoch** applies: a number incremented whenever a release changes what the front end accepts or how it checks (currently `13`). Fragments cached under an older epoch are never reused. After an upgrade that changes checking rules, the first build recompiles from source rather than risking stale semantics. The first build after a major upgrade is therefore slower by design.

## No-change builds

With no source edits, an incremental `run` performs **no native compilation and no link**: manifest entries match, objects are reused, the link stamp matches, and the existing executable launches. `cp3c warm` forces this work to occur eagerly (every unit, the PCH, runtime units, and the executable) so that a long session does not incur it during editing.

## Release builds

A release build is always a clean rebuild: `.cp3/build/` and `.cp3/cache/` are cleared first, and all inputs compile with optimization flags. No reuse occurs and no stale objects are retained. That trade-off defines shipping builds (see [Build profiles and PGO](../11-build-profiles-and-pgo.md)).

## Troubleshooting reuse anomalies

This procedure is rarely required, and it is brief:

1. Run `cp3c clean` and rebuild. This is the normal reset procedure.
2. Run `cp3c clean --all` if *installed packages or bindings* are also suspect.
3. Record `cp3c toolchain current` and the profile with any defect report; a cache anomaly without those values cannot be diagnosed reliably.

Common pitfalls:

- **Comparing timings across profiles.** Incremental and release measurements concern different programs (different `-O` levels, LTO, and caching). Fix the profile first.
- **Editing files under `.cp3/` to correct staleness.** All contents there are regenerated or key-checked. Run `clean`; do not edit.
- **Expecting a release build to be incremental.** It clears by design. Release builds are slower on every invocation by contract; use `run` for the editing loop and `build` for the artifact.

## Fragments, stamps, and the link step

Incremental reuse operates at two granularities. Per-unit fragments (generated C++ pieces) are pinned in a fragment cache keyed by compiler identity, profile, and the semantics epoch — this is where the epoch lives, so a semantics-changing upgrade cannot replay fragments the new checker would reject. Per-object manifest entries then decide Clang invocations, and a final link stamp decides whether linking reruns at all. A change can therefore stop at any of three gates: reuse the fragment, reuse the object, or reuse the linked executable. `dev`'s watcher, which schedules rebuilds on content hashes rather than timestamps, builds on the same principles.

## Related pages

- [The `.cp3/` folder](./02-the-dot-cp3-folder.md)
- [Build profiles and PGO](../11-build-profiles-and-pgo.md)
- [Compiling and linking](../02-compilation-pipeline/05-compiling-and-linking.md)
- [Generated C++ inspection](../10-generated-cpp-inspection.md)
