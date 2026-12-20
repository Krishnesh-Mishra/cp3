---
title: "Resource handles"
---

## Definition

A **handle** identifies a resource, such as a database connection. A library may return an address whose contents are private. Such a handle is called **opaque**. You can pass it back to the library without needing to inspect the bytes at that address.

```c
struct Db;
struct Db *db_open(const char *url);
void db_close(struct Db *connection);
```

```ts
const connection = sdk.db_open("app.db");
if (!connection.isNull()) {
  sdk.db_close(connection);
}
```

`struct Db;` introduces the name of the type. Its fields are private to the library in this example. The SDK specifies that a null handle indicates failure and that every successful open requires one close.

## Contents of this section

1. [Opening and closing resources](./01-open-and-close.md) — Choose the right release operation and manage aliases.
2. [Status and output handles](./02-status-and-outputs.md) — Read a result record or return the handle directly.
3. [Open files and streams](./03-open-files.md) — Pass a CP3 file to C and determine which side closes it.
