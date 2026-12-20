---
title: Read and write native text
---

A library may accept UTF-8 bytes or wide characters. Both read-only forms accept a CP3 string.

```c
const char *label(int id);
const wchar_t *wide_echo(const wchar_t *input);
```

```ts
const title = sdk.label(1);
const greeting = sdk.wide_echo("हिंदी 🌱");
```

A returned string is an independent value. A later call may overwrite the SDK's temporary storage without changing the value you saved. A null text result becomes an empty string. If the library distinguishes “missing” from empty text, prefer an API that also returns a status.

## Choose a string or a buffer

A C string ends at the first zero code unit. Use a byte buffer and a count for data containing zeros. A writable destination also needs a capacity. Check whether the SDK includes a terminating zero in that capacity.

For `wchar_t`, the character width follows the target platform. A single displayed character can take multiple code units. When the SDK gives a length in wide characters, follow its definition of a character.

A text argument is valid during the call. A library that stores the pointer must copy the text or offer a separate ownership contract. Copying a returned string does not free a C allocation. For caller-owned text use a wrapper that releases it after copying.
