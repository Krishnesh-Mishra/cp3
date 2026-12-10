---
title: "Replacer and spacing options"
---
`replacer` is an ECMAScript replacer callback `(key, value) => replacement` (returning `undefined` omits a property) or a `string[]` allowlist of property names; `space` (number or string) controls pretty-print indentation. For back-compat, `stringify(value, indentNumber)` is still accepted as the second argument. A reviver callback is not exposed.
