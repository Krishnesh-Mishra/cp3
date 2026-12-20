---
title: "Data and resources"
---

## Reading a pointer declaration

A **pointer** tells a C function where to find data. For example, a library may offer three ways of reading information about a document.

```c
int page_count(const char *path);
size_t read_page(unsigned char *data, size_t capacity);
void close_document(struct Document *document);
```

Each declaration contains a `*`. The calls use three different CP3 values.

1. `page_count` reads a file name. Pass a `string`, such as `"report.pdf"`.
2. `read_page` fills a region of memory. Pass a `Buffer` with space for the page. The binding also supplies the capacity.
3. `close_document` releases an open document. Pass the handle that the library returned when opening it.

In `const char *`, `const` means that the function reads the characters through this pointer. It says nothing about how long the library may keep the address. Check that part of the contract in the SDK manual.

## Choosing a representation

1. [Text and bytes](./01-text-and-bytes/index.md) — Strings, tables of strings, writable buffers and retained storage.
2. [Arrays and pointers](./02-arrays-and-pointers/index.md) — Numbers passed by address, output parameters and bounded views.
3. [Structs and unions](./03-structs-and-unions/index.md) — Named fields, embedded arrays and alternatives that share storage.
4. [Resource handles](./04-handles/index.md) — Connections, output handles, device addresses and open files.

## When storage can be reused

A function that finishes with an input during the call allows you to reuse the storage on return. If the library saves an address for later use, the storage must stay valid until that work has finished. The same distinction applies to data travelling in the other direction. A string copied into CP3 can outlive a document. A borrowed view of a page held by the document may expire as soon as you close it.
