import * as vscode from "vscode";

type ServerState = "Starting" | "Ready" | "Offline";
type Action = vscode.QuickPickItem & { command?: string };
const actions: Action[] = [
    { label: "Current file", kind: vscode.QuickPickItemKind.Separator },
    { label: "$(play) Run", command: "cp3.run" },
    { label: "$(terminal) Run in Terminal", description: "Interactive input", command: "cp3.runInTerminal" },
    { label: "$(debug-alt) Debug", command: "cp3.debug" },
    { label: "$(check) Check", command: "cp3.check" },
    { label: "$(tools) Build", command: "cp3.build" },
    { label: "Inspect and edit", kind: vscode.QuickPickItemKind.Separator },
    { label: "$(issues) File Problems", command: "cp3.showDiagnostics" },
    { label: "$(lightbulb) Quick Fix", command: "editor.action.quickFix" },
    { label: "$(symbol-class) Go to Symbol", command: "workbench.action.gotoSymbol" },
    { label: "$(references) Find References", command: "editor.action.referenceSearch.trigger" },
    { label: "$(edit) Rename Symbol", command: "editor.action.rename" },
    { label: "$(list-ordered) Organize Imports", command: "cp3.organizeImports" },
    { label: "$(list-flat) Format Document", command: "editor.action.formatDocument" },
    { label: "Language server", kind: vscode.QuickPickItemKind.Separator },
    { label: "$(output) Show Server Output", command: "cp3.showServerOutput" },
    { label: "$(refresh) Restart Language Server", command: "cp3.restartServer" },
];

async function showDiagnostics(): Promise<void> {
    const editor = vscode.window.activeTextEditor;
    if (editor?.document.languageId !== "cp3") return;
    const { document } = editor;
    const version = document.version;
    const entries = vscode.languages.getDiagnostics(document.uri)
        .sort((a, b) => a.severity - b.severity || a.range.start.compareTo(b.range.start))
        .map(d => {
            const code = typeof d.code === "object" ? d.code.value : d.code;
            const icon = ["error", "warning", "info", "lightbulb"][d.severity];
            const { line, character } = d.range.start;
            const [message, ...notes] = d.message.split(/\r?\n/);
            return {
                label: `$(${icon}) ${message}`,
                description: `${code ?? d.source ?? ""}  Ln ${line + 1}, Col ${character + 1}`,
                detail: notes.join(" ").trim() || document.lineAt(line).text.trim(),
                range: d.range,
            };
        });
    if (!entries.length) {
        vscode.window.setStatusBarMessage("CP3 · No reported problems in this file", 3000);
        return;
    }
    const selected = await vscode.window.showQuickPick(entries, {
        title: "CP3 · File Problems", placeHolder: "Search messages, codes or source lines",
        matchOnDescription: true, matchOnDetail: true,
    });
    if (!selected || document.version !== version || editor !== vscode.window.activeTextEditor) return;
    editor.selection = new vscode.Selection(selected.range.start, selected.range.end);
    editor.revealRange(selected.range, vscode.TextEditorRevealType.InCenterIfOutsideViewport);
}

export function registerWorkbench(context: vscode.ExtensionContext): (state: ServerState) => void {
    const status = vscode.window.createStatusBarItem("cp3.status", vscode.StatusBarAlignment.Right, 50);
    status.name = "CP3 Language Server";
    status.command = "cp3.actions";
    let state: ServerState = "Offline";
    const update = () => {
        const doc = vscode.window.activeTextEditor?.document;
        if (doc?.languageId !== "cp3") return status.hide();
        const problems = vscode.languages.getDiagnostics(doc.uri);
        const errors = problems.filter(d => d.severity === vscode.DiagnosticSeverity.Error).length;
        const warnings = problems.filter(d => d.severity === vscode.DiagnosticSeverity.Warning).length;
        const icon = state === "Starting" ? "$(sync~spin)" : state === "Ready" ? "$(check)" : "$(debug-disconnect)";
        status.text = `${icon} CP3` + (errors ? `  $(error) ${errors}` : "") + (warnings ? `  $(warning) ${warnings}` : "");
        status.tooltip = `CP3 language server · ${state}\nThis file · ${errors} errors, ${warnings} warnings\nOpen CP3 Actions`;
        status.show();
    };
    context.subscriptions.push(status, vscode.window.onDidChangeActiveTextEditor(update),
        vscode.languages.onDidChangeDiagnostics(event => {
            const uri = vscode.window.activeTextEditor?.document.uri.toString();
            if (event.uris.some(value => value.toString() === uri)) update();
        }),
        vscode.commands.registerCommand("cp3.showDiagnostics", showDiagnostics),
        vscode.commands.registerCommand("cp3.actions", async () => {
            const picked = await vscode.window.showQuickPick(actions, {
                title: `CP3 · Language server ${state.toLowerCase()}`, placeHolder: "Choose an action",
            });
            if (picked?.command) await vscode.commands.executeCommand(picked.command);
        }));
    update();
    return next => { state = next; update(); };
}
