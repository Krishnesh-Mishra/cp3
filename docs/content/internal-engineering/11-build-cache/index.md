---
title: "Build cache and reuse"
description: "How build output is stored under .cp3 and how reuse decides whether cached output can be used"
---

Build output is stored under the project's `.cp3` directory and is reused across builds when the reuse decision permits it. This chapter describes the internal mechanics of that storage: the layout of each entry under `.cp3`, the three reuse layers that decide whether a generated fragment, a compiled object, or a link can be repeated, and the invalidation triggers that retire each layer. The summary of the same mechanisms in [Compiler design](../01-compiler-design.md) states the design; the keys and stamps stated here are the mechanism.

Reuse operates at three granularities, and a change can stop at any of them. A per-unit fragment is reused when its source, its dependency interfaces, the whole-program shapes, and its compiler, profile, and semantics-epoch configuration are unchanged, so the unit is not re-emitted at all. A compiled object is reused when its generated content, profile key, compiler key, and header fingerprint match the manifest entry and the object on disk matches the toolchain family. A link is omitted only when nothing compiled, the executable exists, and its link stamp still matches. A release build bypasses all three layers: `.cp3/build/` and `.cp3/cache/` are removed first and the whole program is rebuilt.

## Reading order

1. [The `.cp3` folder](./02-the-dot-cp3-folder.md) — the entry-by-entry layout, the command that creates each entry, and the command that removes it.
2. [How reuse decides](./03-how-reuse-decides.md) — the fragment key, the object manifest key, the link stamp, the precompiled-header stamp, the semantics epoch, and the release wipe.

## Related pages

- [Compiler design](../01-compiler-design.md) — the summary map, including the profile table and the output shapes the cache serves
- [Compiling and linking](../08-compilation-pipeline/05-compiling-and-linking.md) — step 5, at which the object and link decisions take effect
- [Project settings and cache](/cli-and-compiler/09-project-settings-and-cache/) — the user-facing settings, manifest fields, and environment variables that feed the keys
- [Build profiles and PGO](/cli-and-compiler/11-build-profiles-and-pgo) — the profile flags that form part of the profile key
