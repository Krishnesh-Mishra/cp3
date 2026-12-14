// test/runTest.mjs - launches a fresh, isolated VS Code with the extension
// under development and the in-host mocha runner (test/run.cjs). A throwaway
// user-data-dir, extensions-dir and workspace folder keep the run hermetic:
// the test pins `cp3.compilerPath` (Global target) to the repository's
// release binary, and that setting vanishes with the temporary profile.
//
//   node test/runTest.mjs

import { existsSync, readdirSync, mkdtempSync, mkdirSync, writeFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import * as path from "node:path";
import { fileURLToPath } from "node:url";
import { runTests } from "@vscode/test-electron";

const here = path.dirname(fileURLToPath(import.meta.url));
const extensionDevelopmentPath = path.resolve(here, "..");
const extensionTestsPath = path.join(extensionDevelopmentPath, "test", "run.cjs");

// Reuse a single downloaded Windows release offline. When multiple releases
// are installed leave version selection to test-electron or CP3_TEST_VSCODE.
function cachedHost() {
    const cache = path.join(extensionDevelopmentPath, ".vscode-test");
    if (process.platform !== "win32" || !existsSync(cache)) return undefined;
    const prefix = `vscode-win32-${process.arch}-archive-`;
    const hosts = readdirSync(cache)
        .filter(name => name.startsWith(prefix) && /^\d+\.\d+\.\d+$/.test(name.slice(prefix.length)))
        .map(name => path.join(cache, name, "Code.exe"))
        .filter(file => existsSync(file));
    return hosts.length === 1 ? hosts[0] : undefined;
}

const userDataDir = mkdtempSync(path.join(tmpdir(), "cp3-vscode-test-userdata-"));
const extensionsDir = mkdtempSync(path.join(tmpdir(), "cp3-vscode-test-exts-"));
const workspaceDir = mkdtempSync(path.join(tmpdir(), "cp3-vscode-test-workspace-"));

try {
    // Suppress the editor's fallback word list, which otherwise leaks every
    // identifier from earlier documents into negative member tests.
    mkdirSync(path.join(userDataDir, "User"), { recursive: true });
    writeFileSync(path.join(userDataDir, "User", "settings.json"), JSON.stringify({
        "editor.wordBasedSuggestions": "off",
        "workbench.startupEditor": "none",
        "extensions.autoUpdate": false,
        "update.mode": "none",
    }));
    await runTests({
        vscodeExecutablePath: process.env.CP3_TEST_VSCODE || cachedHost(),
        extensionDevelopmentPath,
        extensionTestsPath,
        launchArgs: [
            workspaceDir,
            "--disable-extensions",
            "--disable-workspace-trust",
            "--disable-telemetry",
            "--disable-gpu",
            "--disable-background-timer-throttling",
            "--disable-renderer-backgrounding",
            "--disable-backgrounding-occluded-windows",
            ...(process.env.CP3_TEST_VISIBLE === "1" ? [] : ["--start-minimized"]),
            "--user-data-dir", userDataDir,
            "--extensions-dir", extensionsDir,
        ],
    });
} finally {
    for (const dir of [userDataDir, extensionsDir, workspaceDir]) {
        try {
            rmSync(dir, { recursive: true, force: true });
        } catch {
            // Best effort; the OS reclaims the temp directory.
        }
    }
}
