// worker-transfer (js worker) -- echo handler, one per worker thread.
import { parentPort } from "node:worker_threads";

parentPort.on("message", (msg) => {
  parentPort.postMessage(msg);
});
