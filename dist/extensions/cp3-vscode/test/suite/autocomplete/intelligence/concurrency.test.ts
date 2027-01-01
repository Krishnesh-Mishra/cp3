import { completionCases } from "../../harness";

const importSchedulers = 'import { parallel, syncParallel } from "std/concurrency";\n';
const pool = 'import { WorkerPool, PoolThread } from "std/concurrency";\n' +
    'interface Job { task: f64; result: f64; event: string; broadcast: f64; }\n' +
    'const pool = new WorkerPool((slot: PoolThread<Job>) => { slot.onTask((value) => value); });\n';

completionCases("Concurrency completion", [
    {
        name: "the eager scheduler has both idle checks",
        source: importSchedulers + "parallel.__CURSOR__",
        expectPresent: ["run", "for", "map", "reduce", "whenIdle", "isIdle"],
        expectAbsent: ["onIdle", "warm"],
    },
    {
        name: "the blocking scheduler only exposes computations",
        source: importSchedulers + "syncParallel.__CURSOR__",
        expectPresent: ["run", "for", "map", "reduce"],
        expectAbsent: ["whenIdle", "isIdle", "onIdle"],
    },
    {
        name: "pools expose jobs and capacity controls",
        source: pool + "pool.__CURSOR__",
        expectPresent: ["initialize", "run", "warm", "resize", "info", "broadcast", "close", "terminate"],
        expectAbsent: ["request", "postMessage", "trim"],
    },
    {
        name: "pool counters are under info",
        source: pool + "pool.info.__CURSOR__",
        expectPresent: ["size", "active", "idle", "pending", "restarts", "state"],
        expectAbsent: ["resize", "warm"],
    },
    {
        name: "a worker handle separates messages from request replies",
        source: 'import { Worker, Thread } from "std/concurrency";\n' +
            'interface Mail { request: f64; response: f64; messageIn: string; messageOut: string; }\n' +
            'const w = new Worker((thread: Thread<Mail>) => {\n' +
            '  thread.onRequest((r) => { r.return(r.data); });\n});\n' +
            'w.__CURSOR__',
        expectPresent: ["on", "postMessage", "request", "ready", "close", "terminate"],
        expectAbsent: ["onTask", "onRequest", "run", "broadcast"],
    },
    {
        name: "a worker thread registers one request handler and a close handler",
        source: 'import { Worker, Thread } from "std/concurrency";\n' +
            'interface Mail { request: f64; response: f64; messageIn: string; messageOut: string; }\n' +
            'const w = new Worker((thread: Thread<Mail>) => { thread.__CURSOR__ });\n',
        expectPresent: ["on", "postMessage", "onRequest", "onClose"],
        expectAbsent: ["onTask", "emit", "broadcast", "request"],
    },
    {
        name: "a protocol callback can inspect and answer its own request",
        source: 'import { Worker, Thread } from "std/concurrency";\n' +
            'interface Query { request: f64; response: f64; }\n' +
            'const worker = new Worker((thread: Thread<Query>) => {\n' +
            '  thread.onRequest((r) => { r.__CURSOR__ });\n});\n',
        expectPresent: ["data", "return", "reject", "settled"],
        expectAbsent: ["run", "close"],
    },
    {
        name: "a pool entry receives tasks and can emit progress",
        source: 'import { PoolThread } from "std/concurrency";\n' +
            'interface Job { task: f64; result: f64; event: string; broadcast: f64; }\n' +
            'export default (slot: PoolThread<Job>) => { slot.__CURSOR__ };',
        expectPresent: ["onTask", "onClose", "on", "emit", "id"],
        expectAbsent: ["onRequest", "postMessage", "request"],
    },
    {
        name: "a retained response has a settlement check",
        source: 'import { WorkerRequest } from "std/concurrency";\n' +
            'interface Query { request: f64; response: f64; }\n' +
            'function answer(item: WorkerRequest<Query>) { item.__CURSOR__ }',
        expectPresent: ["data", "settled", "return", "reject"],
        expectAbsent: ["onRequest", "postMessage"],
    },
    {
        name: "unrelated records named parallel retain their own members",
        source: 'const parallel = { quantity: 1 };\nparallel.__CURSOR__',
        expectPresent: ["quantity"],
        expectAbsent: ["run", "map", "whenIdle"],
    },
]);
