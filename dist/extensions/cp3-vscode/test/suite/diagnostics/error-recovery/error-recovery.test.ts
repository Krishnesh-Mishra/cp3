// Diagnostics / error recovery while typing
import * as assert from "node:assert/strict";
import * as vscode from "vscode";
import { waitForDiagnostics, cleanupFixtures, diagnosticCases, writeWorkspaceCase } from "../../harness";

diagnosticCases("Diagnostics: error recovery fixtures", [
    {
        name: "a partially typed expression still surfaces an error",
        source: "const value = 1 +\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "an empty call target is an error",
        source: "const r = ();\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "a lone member access chain still surfaces an error",
        source: "import console from \"std/console\";\nconsole.\n",
        expect: [{ severity: "error" }],
    },
    {
        name: "an unterminated generic list surfaces an error",
        source: "class Box<T> {\n  value: T = 0 as T;\n\nconst b = new Box();\n",
        expect: [{ severity: "error" }],
    },
]);

suite("Diagnostics: error recovery while typing", () => {
    suiteTeardown(() => cleanupFixtures());

    // These cases need two passes over the same file: type a broken document,
    // confirm the error, then fix it and expect the diagnostics to clear.
    const fixCases = [
        {
            name: "fixing an unterminated string clears the diagnostic",
            broken: "const broken = \"never closed\n",
            fixed: "const broken = \"now closed\";\n",
        },
        {
            name: "fixing a dangling operator clears the diagnostic",
            broken: "const value = 1 +\n",
            fixed: "const value = 1 + 2;\n",
        },
        {
            name: "fixing a const rebinding clears the diagnostic",
            broken: "const stable = 1;\nstable = 2;\n",
            fixed: "const stable = 1;\nconst after = stable + 1;\n",
        },
        {
            name: "fixing an unknown member clears the diagnostic",
            broken: "const o = { a: 1 };\nconst b = o.b\n",
            fixed: "const o = { a: 1, b: 2 };\nconst b = o.b;\n",
        },
        {
            name: "fixing a type mismatch clears the diagnostic",
            broken: "let x: i32 = 1;\nx = \"bad\";\n",
            fixed: "let x: i32 = 1;\nx = 2;\n",
        },
        {
            name: "fixing a missing import clears the diagnostic",
            broken: "let x = Math.random();\n",
            fixed: "import Math from \"std/math\";\nlet x = Math.random();\n",
        },
        {
            name: "fixing a duplicate declaration clears the diagnostic",
            broken: "const value = 1;\nconst value = 2;\n",
            fixed: "const value = 1;\nconst value2 = 2;\n",
        },
        {
            name: "fixing a bad call argument clears the diagnostic",
            broken: "function add(a: i32, b: i32): i32 {\n  return a + b;\n}\nconst total = add(1);\n",
            fixed: "function add(a: i32, b: i32): i32 {\n  return a + b;\n}\nconst total = add(1, 2);\n",
        },
    ];

    for (const fixCase of fixCases) {
        test(fixCase.name, async () => {
            const uri = writeWorkspaceCase(`recovery-${Math.random().toString(36).slice(2, 10)}.cp3`, fixCase.broken, "diagnostics");
            const document = await vscode.workspace.openTextDocument(uri);
            const broken = await waitForDiagnostics(document.uri);
            assert.ok(broken.some(d => d.severity === vscode.DiagnosticSeverity.Error),
                "expected an error on the broken source");
            const edit = new vscode.WorkspaceEdit();
            edit.replace(uri, new vscode.Range(document.positionAt(0), document.positionAt(document.getText().length)), fixCase.fixed);
            assert.ok(await vscode.workspace.applyEdit(edit));
            const fixed = await waitForDiagnostics(document.uri);
            assert.ok(
                fixed.every((d) => d.severity !== vscode.DiagnosticSeverity.Error),
                `expected no errors after the fix; got: ${fixed.map((d) => `${d.range.start.line + 1}:${d.range.start.character + 1} ${String(d.code ?? "")} ${d.message}`).join(" | ")}`,
            );
        });
    }
});

