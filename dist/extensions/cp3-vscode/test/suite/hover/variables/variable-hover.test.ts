// Hover / variable types
import * as assert from "node:assert/strict";
import * as vscode from "vscode";
import { completionLabel, fixtureWithCursor, hoverCases, openWorkspaceCase, waitFor } from "../../harness";

hoverCases("Hover: variable types", [
    {
        name: "a const string hover reports the string type",
        source: "const s = \"x\";\nconst read = __CURSOR__s;\n",
        contains: ["string"],
    },
    {
        name: "a variable hover shows its documentation and deprecation",
        source: "/** Previous limit.\n * @deprecated Use retryLimit. */\nconst oldLimit: i32 = 4;\nconst limit = __CURSOR__oldLimit;\n",
        contains: ["oldLimit: i32", "Previous limit.", "Deprecated", "Use retryLimit."],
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

suite("Completion: documented variable", () => {
    test("VS Code receives the server's documentation and deprecated tag", async () => {
        const { content, line, character } = fixtureWithCursor(
            "/** @deprecated Use retryLimit. */\nconst oldLimit: i32 = 4;\nconst limit = __CURSOR__oldLimit;\n",
        );
        const document = await openWorkspaceCase("deprecated-variable.cp3", content);
        const position = new vscode.Position(line, character);
        const matches = await waitFor(async () => {
            const result = await vscode.commands.executeCommand<vscode.CompletionList>(
                "vscode.executeCompletionItemProvider", document.uri, position,
            );
            return (result?.items ?? []).filter(item => completionLabel(item) === "oldLimit");
        }, items => items.some(item => item.tags?.includes(vscode.CompletionItemTag.Deprecated)), 20_000);
        const item = matches.find(candidate => candidate.tags?.includes(vscode.CompletionItemTag.Deprecated));
        assert.ok(item);
        const docs = typeof item.documentation === "string" ? item.documentation : item.documentation?.value;
        assert.match(docs ?? "", /Use retryLimit\./);
        const hints = await waitFor(
            () => Promise.resolve(vscode.languages.getDiagnostics(document.uri)),
            entries => entries.some(entry => entry.tags?.includes(vscode.DiagnosticTag.Deprecated)),
            20_000,
        );
        const hint = hints.find(entry => entry.tags?.includes(vscode.DiagnosticTag.Deprecated));
        assert.equal(hint?.severity, vscode.DiagnosticSeverity.Hint);
        assert.equal(document.getText(hint?.range), "oldLimit");
    });
});

