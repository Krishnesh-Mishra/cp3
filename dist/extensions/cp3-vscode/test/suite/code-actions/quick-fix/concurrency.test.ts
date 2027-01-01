import { codeActionCases } from "../../harness";

codeActionCases("Concurrency quick fixes", [
    {
        name: "add the explicit import in the current file",
        source: 'const [result] = await __CURSOR__parallel.run(() => 42);\n',
        expectTitle: ['import { parallel } from "std/concurrency"'],
    },
    {
        name: "await a standalone job",
        source: 'import { parallel } from "std/concurrency";\n__CURSOR__parallel.run(() => 42);\n',
        expectTitle: ["Await this task"],
    },
    {
        name: "check idle status at a callback write",
        source: 'import { parallel } from "std/concurrency";\n' +
            'const values = [1, 2, 3];\n' +
            'setTimeout(() => { __CURSOR__values.push(4); }, 0);\n' +
            'await parallel.run(() => values[0]);\n',
        expectTitle: ["Guard with if (parallel.isIdle(values))"],
    },
    {
        name: "check a potentially settled response immediately before sending it",
        source: 'import { Worker, Thread } from "std/concurrency";\n' +
            'interface Query { request: f64; response: f64; }\n' +
            'const w = new Worker((thread: Thread<Query>) => {\n' +
            '  thread.onRequest((r) => {\n' +
            '    if (r.data < 1) r.return(1);\n' +
            '    __CURSOR__r.return(2);\n  });\n});\n',
        expectTitle: ["Guard with if (!r.settled)"],
    },
]);
