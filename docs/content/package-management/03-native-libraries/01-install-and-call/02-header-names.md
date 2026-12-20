---
title: "Names and included headers"
---

## Public names

Begin with the name in the public declaration. For a group of C functions with a common prefix, the binding can also offer shorter names. For example, `sdk.fixture_sum(2, 3)` and `sdk.sum(2, 3)` can refer to the same `fixture_sum` function. Check `.cp3/native/<name>/index.cp3` for the available spellings. In the editor, completion lists the members of the import and hover can show the original declaration alongside the CP3 type.

## Following an include

A single SDK header often collects several smaller headers. Read the `#include` lines to find the module path. For example, suppose the main header contains these lines.

```c
#include "network.h"
#include "extra/packet-info.h"
#include <string.h>
```

If `network.h` includes `tcp.h`, you can reach a function declared there through the corresponding header path.

```ts
import native "header_tree" as sdk;

const sent = sdk.header.network.header.tcp.fixture_tree_send(1);
const packet = sdk.header.extra.packet_info.fixture_tree_packet(1);
const size = sdk.header.string.strlen("text");
```

Each `.header` selects the includes of the previous file. The file extension is omitted. The spelling `packet-info.h` becomes `packet_info`. Directory names become separate path components.

## Finding the right spelling

Use completion after `sdk.header.` to explore the available paths. When two names would collide, the installer can add a numeric suffix. A top-level SDK declaration named `header` retains its name. Check completion or the generated `index.cp3` for the include namespace in that case.

A public function can still be called through its usual SDK name. A declaration available only through an included dependency stays within that header's namespace. Include paths depend on the selected target, compiler defines and SDK version. Installing different versions can change which declarations are visible.

For example, `sdk.header.network.header.tcp.fixture_tree_send` follows two includes. Start in the public header, follow `network.h`, then follow its `tcp.h`. By contrast, the directory `extra` in `extra/packet-info.h` is part of a single include. There is only one `.header` in `sdk.header.extra.packet_info`.

## Next step

[Numbers and return types](./03-scalar-types.md) — Select the integer width, signedness and precision.
