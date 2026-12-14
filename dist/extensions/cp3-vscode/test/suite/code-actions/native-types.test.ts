import { codeActionCases, completionCases, hoverCases } from "../harness";

codeActionCases("Native type quick fixes", [
    {
        name: "suggest the native float at the obsolete annotation",
        source: "const n: __CURSOR__number = 1.0;\n",
        expectTitle: ["Replace 'number' with 'f64'"],
    },
    {
        name: "suggest the native boolean at the obsolete annotation",
        source: "const flag: __CURSOR__boolean = true;\n",
        expectTitle: ["Replace 'boolean' with 'bool'"],
    },
    {
        name: "a diagnostic on another line has no quick fix here",
        source: "const n: number = 1.0;\nconst __CURSOR__other = 1;\n",
        expectNone: true,
    },
]);

completionCases("Native type suggestions", [{
    name: "offer native scalar widths without retired aliases",
    source: "let x: __CURSOR__ = 1;\n",
    expectPresent: ["i32", "usize", "u64", "f64", "bool"],
    expectAbsent: ["number", "boolean"],
}]);

hoverCases("Native binding hovers", [
    { name: "unconstrained integer", source: "const n = 1;\nconst copy = __CURSOR__n;\n", contains: ["i32"] },
    { name: "native array length", source: "const xs: i32[] = [1];\nconst n = xs.length;\nconst copy = __CURSOR__n;\n", contains: ["usize"] },
]);

