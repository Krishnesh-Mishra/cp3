// Diagnostics / type mismatches
import { diagnosticCases } from "../../harness";

diagnosticCases("Diagnostics: type mismatches", [
    {
        name: "assigning a string to an i32 variable is an error",
        source: "let x: i32 = 1;\nx = \"bad\";\n",
        expect: [{ severity: "error", line: 2 }],
    },
    {
        name: "typed assignment to an i32 const fails with a string literal",
        source: "const x: i32 = \"s\";\n",
        expect: [{ severity: "error", line: 1 }],
    },
    {
        name: "const annotation mismatch reports type mismatch",
        source: "let x: i32 = 1;\nx = \"bad\";\n",
        expect: [{ severity: "error", contains: "type mismatch" }],
    },
    {
        name: "string literal assigned to bool const is an error",
        source: "const flag: bool = \"yes\";\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "i32 literal assigned to string const is an error",
        source: "const s: string = 42;\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "function returning an i32 cannot return a string",
        source: "function f(): i32 {\n  return \"nope\";\n}\n",
        expect: [{ severity: "error", line: 2 }],
    },
    {
        name: "function returning a string cannot return a i32",
        source: "function f(): string {\n  return 42;\n}\n",
        expect: [{ severity: "error", line: 2 }],
    },
    {
        name: "bool return type cannot return a i32",
        source: "function f(): bool {\n  return 1;\n}\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "undefined function cannot return a value",
        source: "function f(): undefined {\n  return 42;\n}\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "parameter of the wrong type is rejected at the call site",
        source: "function add(a: i32, b: i32): i32 {\n  return a + b;\n}\nconst total = add(\"one\", \"two\");\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "i32 argument passed where string is expected is rejected",
        source: "function greet(name: string): undefined {}\ngreet(42);\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "string argument passed where i32 is expected is rejected",
        source: "function bump(n: i32): undefined {}\nbump(\"one\");\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "incompatible object-property assignment is an error",
        source: "const Obj = { name: \"Rahul\", age: 25 };\nObj.name = \"Asha\";\nObj.age = \"twenty-five\";\n",
        expect: [{ severity: "error", line: 3 }],
    },
    {
        name: "rebinding a const is an error",
        source: "const stable = \"keep\";\nstable = \"changed\";\n",
        expect: [{ severity: "error", line: 2 }],
    },
    {
        name: "rebinding a const in a block is an error",
        source: "const frozen = 10;\nif (true) {\n  frozen = 20;\n}\n",
        expect: [{ severity: "error", line: 3 }],
    },
    {
        name: "interface member with a wrong value type is rejected",
        source: "interface Sized {\n  length: i32;\n}\nconst s: Sized = { length: \"ten\" };\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "generic field assigned the wrong type is an error",
        source: "class Box<T> {\n  value: T = 0 as T;\n}\nconst b = new Box<i32>();\nb.value = \"str\";\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "bool where i32 expected in a return is an error",
        source: "function read(): i32 {\n  return true;\n}\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "assigning an i32 to a string binary operand is an error",
        source: "const a = \"left \" + 5;\nconst b = a + true;\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "null literal assigned to a typed bool is an error",
        source: "const ok: bool = null;\n",
        expect: [{ severity: "error" }],
    },
]);

