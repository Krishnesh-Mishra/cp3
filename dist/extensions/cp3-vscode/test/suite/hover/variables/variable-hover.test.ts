// Hover / variable types
import { hoverCases } from "../../harness";

hoverCases("Hover: variable types", [
    {
        name: "a const string hover reports the string type",
        source: "const s = \"x\";\nconst read = __CURSOR__s;\n",
        contains: ["string"],
    },
    {
        name: "a floating expression hover reports the f64 type",
        source: "const n = 1.0 + 2.0;\nconst read = __CURSOR__n;\n",
        contains: ["f64"],
    },
    {
        name: "a const bool hover reports the bool type",
        source: "const b = true;\nconst read = __CURSOR__b;\n",
        contains: ["bool"],
    },
    {
        name: "an inferred array hover reports the element type",
        source: "const xs = [1.0, 2.0, 3.0];\nconst read = __CURSOR__xs;\n",
        contains: ["f64[]"],
    },
    {
        name: "an explicitly typed const shows the declared type",
        source: "const value: string = \"hi\";\nconst read = __CURSOR__value;\n",
        contains: ["string"],
    },
    {
        name: "a typed parameter hover reports its annotated type",
        source: "function f(value: string): string {\n  return __CURSOR__value;\n}\n",
        contains: ["string"],
    },
    {
        name: "an i32 parameter hover reports i32",
        source: "function f(amount: i32): i32 {\n  return __CURSOR__amount;\n}\n",
        contains: ["i32"],
    },
    {
        name: "a bool parameter hover reports bool",
        source: "function f(active: bool): undefined {\n  const copy = __CURSOR__active;\n}\n",
        contains: ["bool"],
    },
    {
        name: "a hover of the result of a string method reports the string type",
        source: "const text = \"hello\";\nconst up = text.toUpperCase();\nconst read = __CURSOR__up;\n",
        contains: ["string"],
    },
    {
        name: "a hover of a variable used in a member call reports its type",
        source: "const text = \"hello\";\nconst up = __CURSOR__text.toUpperCase();\n",
        contains: ["string"],
    },
]);

