import { hoverCases } from "../../harness";

hoverCases("Imported integer hover", [
    {
        name: "shows the original native width on an inferred value",
        source: [
            'import { nextId } from "wide";',
            "const id = nextId();",
            "const exact: i128 = i__CURSOR__d;",
        ].join("\n"),
        modules: [
            [".cp3/packages/wide/config/package.json", '{"name":"wide","main":"src/index.cp3"}'],
            [".cp3/packages/wide/src/index.cp3", "export function nextId(): i128 { return 9007199254740993; }\n"],
        ],
        contains: ["i128"],
    },
]);
