---
title: "Opening and closing resources"
---

## One owner for a connection

Suppose the connection in the previous example also supports queries. The SDK reports success with zero and requires the caller to close a successful connection.

```c
struct Db;
struct Db *db_open(const char *url);
int db_exec(struct Db *connection, const char *query);
void db_close(struct Db *connection);
```

```ts
const conn = sdk.db_open("app.db");
if (conn.isNull()) throw new Error("Could not open app.db");
try {
  const status = sdk.db_exec(conn, "SELECT 1");
  if (status !== 0) throw new Error("Query failed");
} finally {
  sdk.db_close(conn);
}
```

The `finally` block closes the connection after the query, including when the query fails. A second variable holding `conn` refers to the same connection. Stop using all aliases once the connection closes.

## Calling a function as a method

A function from the same binding whose first argument accepts the handle may also appear as a method. If the binding supplies the short names `open`, `exec` and `close`, the same calls can be written as follows.

```ts
const conn = sdk.open("app.db");
if (!conn.isNull()) {
  try {
    const status = conn.exec("SELECT 1");
    console.log(status);
  } finally {
    conn.close();
  }
}
```

`conn.close()` calls the library function with `conn` as its first argument. Check the available methods in the editor. The library may call its operation `finish`, `destroy` or something else. The owner uses whichever function the library specifies. A borrowed handle may have no release responsibility at all.

## An opaque void pointer

```c
void *session_open(int id);
int session_run(void *session, int multiplier);
void session_close(void *session);
```

```ts
const session = sdk.session_open(7);
if (!session.isNull()) {
  try {
    console.log(sdk.session_run(session, 6));
  } finally {
    sdk.session_close(session);
  }
}
```

The argument to `session_run` is the handle from `session_open`. A string containing a session name cannot serve as the handle. Because `void *` carries no resource name, different libraries may expose the same pointer type for unrelated resources. Keep track of which library created each one.

## A list of handles

For a declaration such as `int widths(Image *const *images, size_t count)`, pass an array of compatible handles. Keep each image alive for the call and close each owned image according to its own lifetime.

```ts
const images = [first, second];
const total = sdk.widths(images, images.length);
```

An SDK can also declare a writable table such as `void replace(Thing *items[])`. If C replaces a handle, the corresponding entry changes in the original CP3 array. Check whether the SDK releases the previous handle. When the caller owns it, save a reference before making the call so that you can follow the documented release procedure.

## Next step

[Status and output handles](./02-status-and-outputs.md) — Read a result record or return the handle directly.
