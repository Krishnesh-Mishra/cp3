---
title: "Strings and wide characters"
---

## Passing text

A C string ends with a zero code unit. A function that accepts `const char *` can read the characters up to that terminator. A function that accepts `const wchar_t *` reads **wide characters**, whose width depends on the target.

```c
int find_label(const char *text);
const char *label(int id);
const wchar_t *wide_echo(const wchar_t *input);
```

```ts
const id = sdk.find_label("north");
const title = sdk.label(id);
const greeting = sdk.wide_echo("हिंदी 🌱");
console.log(greeting); // हिंदी 🌱
```

Pass the CP3 string directly. The SDK in this example reads UTF-8 in `find_label`. Check the required encoding for each library. A function that expects a particular legacy encoding may need an adapter. With wide text, one displayed character may occupy more than one wide code unit.

## Receiving a string

The result of `label` is an independent CP3 string. If a later call overwrites the SDK's temporary array, `title` still has the original text. A null string result becomes an empty string. If the SDK distinguishes an absent value from an empty one, use its status code or an adapter that preserves the distinction.

Check who owns the original characters. A returned copy leaves the source allocation with its original owner. If the caller must free that allocation, use an adapter that copies the text and calls the SDK's release function.

## Writing text

A writable `char *` accompanied by a capacity can receive a [buffer](./03-buffers.md). Check whether the capacity includes the terminating zero and whether the reported length includes it. A string passed as an input remains available for the call. A library that saves the pointer needs its own copy or a documented lifetime arrangement.

## Next step

[Tables of strings](./02-string-tables.md) — Supply several names or read a list the library owns.
