---
title: Find declarations in included headers
---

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
