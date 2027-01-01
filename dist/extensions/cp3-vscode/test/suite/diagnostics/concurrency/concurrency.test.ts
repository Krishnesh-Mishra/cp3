import { diagnosticCases } from "../../harness";

const scheduler = 'import { parallel } from "std/concurrency";\n';

diagnosticCases("Concurrency diagnostics", [
    {
        name: "suggest the exact scheduler import",
        source: "const [value] = await parallel.run(() => 10);\n",
        expect: [{ code: "CP3920", contains: 'import { parallel } from "std/concurrency"', line: 1 }],
    },
    {
        name: "require the job to be joined on every path",
        source: scheduler + "const task = parallel.run(() => 10);\n",
        expect: [{ code: "CP3923", contains: "every path", line: 2 }],
    },
    {
        name: "explain why captured data cannot be modified",
        source: scheduler + "let a = 10;\nconst task = parallel.run(() => a + 2);\na = 2;\nawait task;\n",
        expect: [{ code: "CP3924", contains: "cannot modify", line: 4 }],
    },
    {
        name: "require protocol types to be imported",
        source: 'import { Worker } from "std/concurrency";\n' +
            'interface Query { request: f64; response: f64; }\n' +
            'const w = new Worker((thread: Thread<Query>) => {\n' +
            '  thread.onRequest((r) => { r.return(r.data); });\n});\n',
        expect: [{ code: "CP3920", contains: 'import { Thread } from "std/concurrency"', line: 3 }],
    },
    {
        name: "explain potential duplicate responses while editing a worker",
        source: 'import { Worker, Thread } from "std/concurrency";\n' +
            'interface Query { request: f64; response: f64; }\n' +
            'const w = new Worker((thread: Thread<Query>) => {\n' +
            '  thread.onRequest((r) => { r.return(1); r.return(2); });\n});\n',
        expect: [{ code: "CP3944", contains: "!r.settled", line: 4 }],
    },
    {
        name: "accept the typed tuple after awaiting all the jobs",
        source: scheduler + 'const [value, label] = await parallel.run(() => 10, () => "ready");\n' +
            'print(value, label);\n',
        expectNoDiagnostics: true,
        expect: [],
    },
]);
