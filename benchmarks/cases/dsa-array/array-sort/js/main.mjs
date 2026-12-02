import { isMainThread, parentPort, Worker, workerData } from "node:worker_threads";

function makeValues() {
    const words = "India is a Great Country".split(" ");
    let a = 0, b = 1;
    const sentences = [];
    for (let i = 0; i < 12_000; ++i) {
        for (let j = words.length - 1; j > 0; --j) {
            [a, b] = [b, (a + b) % 60];
            const k = a % (j + 1);
            [words[j], words[k]] = [words[k], words[j]];
        }
        sentences.push(words.join(" "));
    }
    const text = sentences.join(" ").toLowerCase();
    const values = new Int32Array(240_000);
    let offset = 0;
    for (const character of text) {
        if (character !== " ") values[offset++] = character.charCodeAt(0) - 96;
    }
    return values;
}

if (!isMainThread) {
    workerData.sort();
    parentPort.postMessage(workerData, [workerData.buffer]);
} else {
    const values = makeValues();
    if (process.argv[2] === "parallel") {
        const left = values.slice(0, values.length / 2);
        const right = values.subarray(values.length / 2);
        const worker = new Worker(new URL(import.meta.url),
                                  { workerData: left, transferList: [left.buffer] });
        const completion = new Promise((resolve, reject) => {
            worker.once("message", resolve);
            worker.once("error", reject);
        });
        const rightSorted = right.slice().sort();
        const leftSorted = await completion;
        let i = 0, j = 0;
        for (let k = 0; k < values.length; ++k) {
            if (j === rightSorted.length || (i < leftSorted.length && leftSorted[i] <= rightSorted[j])) {
                values[k] = leftSorted[i++];
            } else {
                values[k] = rightSorted[j++];
            }
        }
    } else {
        values.sort();
    }
    let checksum = 0;
    for (const value of values) checksum = (checksum * 31 + value) % 65_521;
    console.log(values.length);
    console.log(checksum);
}
