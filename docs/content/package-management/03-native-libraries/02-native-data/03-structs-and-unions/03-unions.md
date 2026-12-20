---
title: "Tagged and untagged unions"
---

## A union without a tag

The **active member** of a C union is the member currently holding the value. Consider a function whose documentation guarantees that it initializes the integer member.

```c
union Value { int integer; double decimal; };
union Value get_value(int input);
```

```ts
const value = sdk.get_value(10);
console.log(value.integer); // 10
value.decimal = 1.5;
console.log(value.decimal); // 1.5

const other = sdk.Value({ decimal: 2.5 });
```

Initialize exactly one member when constructing a union. Both names remain available for field access. After writing `decimal`, read that member until another assignment changes the active member. Neither field reports `undefined` to identify which one is active.

## Return a tagged C union

A **tag** is a separate value identifying the active member. In this example C writes the union through the last parameter and returns the tag as an enum.

Use `@cp3 tagged_union` for this pattern. The union can have two or more supported numeric or boolean alternatives, each with a distinct mapped CP3 type. Name the enum cases after the fields, optionally with an underscore-delimited prefix.

```c
union Value { int i32; double f64; };
enum ValueKind { VALUE_I32, VALUE_F64 };

/** @cp3 tagged_union */
enum ValueKind read_value(union Value *out);
```

```ts
const value: i32 | f64 = sdk.read_value();
```

CP3 supplies the output slot, checks the enum returned by C, then reads only the selected field. A tag outside the binding's known cases raises an error. `typeof` reports the exact alternative name, `"i32"` or `"f64"` here, so callers branch on the width with `typeof value === "i32"`.

```ts
if (typeof value === "i32") {
  console.log("Integer", value);
} else {
  console.log("Decimal", value);
}
```

In this form the SDK supplies the information that distinguishes the two alternatives. With an untagged result that information must come from the library's documented behavior.

## Next step

[Arrays of records](./04-record-arrays.md) — Pass several structs together and follow changes to their fields.
