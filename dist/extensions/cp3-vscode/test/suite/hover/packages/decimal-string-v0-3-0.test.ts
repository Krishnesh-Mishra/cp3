import { hoverCases } from "../../harness";

hoverCases("v0.3.0 Decimal String hover", [
    {
        name: "shows the original native width on an inferred value",
        source: [
            'import { nextId } from "wide";',
            "const id = nextId();",
            "const label: string = i__CURSOR__d;",
        ].join("\n"),
        modules: [
            [".cp3/packages/wide/package.json", '{"name":"wide","typeSystem":"native","main":"src/index.cp3"}'],
            [".cp3/packages/wide/src/index.cp3", "export function nextId(): i128 { return 9007199254740993; }\n"],
        ],
        contains: ["DecimalString (i128)", "preserves every digit", "parseInt(value, 10)", "loss of precision"],
    },
]);
