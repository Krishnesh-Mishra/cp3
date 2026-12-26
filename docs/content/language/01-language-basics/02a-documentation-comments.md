---
title: "Documentation comments"
---

A **documentation comment** describes a declaration to callers. The CP3 language server reads it from the source file and supplies it to editors for hover text, completion details and signature help.

## Attach a comment to a declaration

Place a `/** … */` block directly above a function, variable or member. A blank line between the comment and the declaration breaks the association.

```ts
/**
 * Returns the number of bytes in a sequence of fixed-size samples.
 *
 * @param count Number of samples in the sequence.
 * @param width Bytes occupied by one sample.
 * @returns Total size in bytes.
 * @example
 * sampleBytes(12, 4)
 */
export function sampleBytes(count: usize, width: usize): usize {
  return count * width;
}
```

The declaration supplies both parameter types. The comment explains what the two numbers measure. At a call such as `sampleBytes(12, 4)`, the editor can display the description of `width` while the cursor is in the second argument.

For a short description, use consecutive `///` lines. Put each marker at the start of a line, after any indentation.

```ts
/// Number of bytes occupied by one sample.
/// Includes the timestamp.
const sampleWidth: usize = 16;
```

## Document a call

| Tag | Content |
| --- | --- |
| `@param name` | Use the declared parameter name. State units, valid ranges and how an omitted value is handled. |
| `@returns` | Describe what the caller receives, including any condition that yields an empty result. |
| `@throws` | Explain which input or external failure causes the operation to throw. |
| `@typeParam T` | Describe the role of a type parameter. |
| `@example` | Put a call or a short sequence of statements on the following lines. The language server preserves indentation. |
| `@see` | Point readers to related declarations. Use `{@link sampleBytes}` within prose to refer to a symbol. |
| `@deprecated` | Explain the consequence for callers. The editor marks uses and completion items and displays the message on hover. |

The checker reads types from CP3 declarations. Editing a tag changes the documentation shown to a caller. Changing a parameter type requires an edit to the declaration itself.

## Check an exported function

Open a project that imports the function. Hover over the imported name, then call the function and move between the arguments. If the description is missing, check the comment marker, the gap before the declaration and the parameter names. For editor setup, see [Editor integration](/cli-and-compiler/01-cli-commands/08-editor-lsp-and-dap).
