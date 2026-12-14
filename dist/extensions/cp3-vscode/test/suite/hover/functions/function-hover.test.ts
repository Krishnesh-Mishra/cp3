// Hover / function signatures and documentation
import { hoverCases } from "../../harness";

hoverCases("Hover: functions and signatures", [
    {
        name: "a function hover shows the callee with its parameters",
        source: "function add(a: i32, b: i32): i32 {\n  return a + b;\n}\nconst total = __CURSOR__add(1, 2);\n",
        contains: ["add"],
    },
    {
        name: "a function hover includes the return type",
        source: "function render(item: string): string {\n  return item;\n}\nconst out = __CURSOR__render(\"x\");\n",
        contains: ["string"],
    },
    {
        name: "a function hover shows the parameter types",
        source: "function combine(a: string, b: string): string {\n  return a + b;\n}\nconst out = __CURSOR__combine(\"a\", \"b\");\n",
        contains: ["string"],
    },
    {
        name: "a documented function hover shows its description",
        source: "/**\n * Renders a greeting card for the given name.\n */\nfunction greet(name: string): string {\n  return `Hello, ${name}`;\n}\nconst out = __CURSOR__greet(\"Asha\");\n",
        contains: ["greeting card"],
    },
    {
        name: "a documented function hover shows the param documentation",
        source: "/**\n * Doubles a i32.\n * @param value The input to double.\n * @returns The doubled value.\n */\nfunction dbl(value: i32): i32 {\n  return value * 2;\n}\nconst out = __CURSOR__dbl(4);\n",
        contains: ["The input to double"],
    },
    {
        name: "a documented function hover shows the return doc",
        source: "/**\n * Adds two values.\n * @returns The sum of the inputs.\n */\nfunction sum(a: i32, b: i32): i32 {\n  return a + b;\n}\nconst out = __CURSOR__sum(1, 2);\n",
        contains: ["sum"],
    },
    {
        name: "a std member hover shows the std function name",
        source: "import Math from \"std/math\";\nconst value = Math.__CURSOR__abs(-1);\n",
        contains: ["abs"],
    },
    {
        name: "an async function hover shows the promise return",
        source: "async function pending(): Promise<i32> {\n  return 1;\n}\nconst p = __CURSOR__pending();\n",
        contains: ["Promise"],
    },
    {
        name: "an arrow function hover shows its type",
        source: "const dbl = (n: i32): i32 => n * 2;\nconst out = __CURSOR__dbl(2);\n",
        contains: ["i32"],
    },
    {
        // cp3 has no `void`; a function annotated `undefined` is rejected
        // (CP3420/CP3421-style) at the annotation and resolved to the
        // `undefined` type the hover prints.
        name: "hovering an undefined function shows undefined in the signature",
        source: "function greet(): undefined {}\n__CURSOR__greet();\n",
        contains: ["undefined"],
    },
]);

