import * as vscode from "vscode";

const files = ["package", "build", "scripts", "lock"];
export const SCHEMA_FILE = "cp3-package.schema.json";
export const APPLY_COMMAND = "cp3.applyPackageJsonSchema";

interface JsonSchemaAssoc {
    fileMatch?: string[];
    url?: string;
    schema?: string;
    [key: string]: unknown;
}

// Bind schemas only in CP3 workspaces, leaving root npm manifests alone.
async function workspaceHasCp3Manifest(): Promise<boolean> {
    const matches = await vscode.workspace.findFiles("**/config/package.json", "**/{node_modules,.cp3}/**", 1);
    return matches.some(uri => !uri.path.includes("/.cp3/"));
}

export async function workspaceLooksLikeCp3(): Promise<boolean> {
    return (await workspaceHasCp3Manifest()) ||
        (await vscode.workspace.findFiles("**/*.cp3", "**/node_modules/**", 1)).length > 0;
}

/** True when the value is one of our own earlier associations. */
function isOurs(assoc: JsonSchemaAssoc): boolean {
    const url = assoc.url ?? assoc.schema;
    return typeof url === "string" && files.some(name => url.endsWith("/cp3-" + name + ".schema.json"));
}

/**
 * Records the bundled cp3 schema in the workspace `json.schemas` setting
 * for the project configuration, once per workspace, replacing only our own entry.
 * Returns true when the workspace is a cp3 project.
 */
export async function applyPackageJsonSchema(
    context: vscode.ExtensionContext,
    announce: boolean
): Promise<boolean> {
    const isCp3 = await workspaceHasCp3Manifest();
    const schemas = files.map(name => ({
        fileMatch: ["**/config/" + name + ".json"],
        url: vscode.Uri.joinPath(context.extensionUri, "schemas", "cp3-" + name + ".schema.json").toString()
    }));
    const config = vscode.workspace.getConfiguration("json");
    const current = config.get<JsonSchemaAssoc[]>("schemas", []) ?? [];
    // Drop our own earlier entry; only re-add it for a cp3 project, so an
    // npm workspace keeps exactly the npm schema and a cp3 project never
    // accumulates duplicates.
    const kept = current.filter((assoc) => !isOurs(assoc));
    const next: JsonSchemaAssoc[] = isCp3
        ? [...kept, ...schemas]
        : kept;
    if (JSON.stringify(next) !== JSON.stringify(current)) {
        await config.update("schemas", next, vscode.ConfigurationTarget.Workspace);
    }
    if (announce) {
        void vscode.window.showInformationMessage(
            isCp3
                ? "cp3: applied the four project configuration schemas."
                : "cp3: no CP3 project (config/package.json) found in this workspace; the default JSON schema applies."
        );
    }
    return isCp3;
}

/** The `cp3.applyPackageJsonSchema` command. */
export function registerPackageJsonSchemaCommand(
    context: vscode.ExtensionContext
): void {
    context.subscriptions.push(
        vscode.commands.registerCommand(APPLY_COMMAND, () =>
            applyPackageJsonSchema(context, true)
        )
    );
}
