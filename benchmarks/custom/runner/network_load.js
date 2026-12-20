import http from "k6/http";
import ws from "k6/ws";
import { Counter, Trend } from "k6/metrics";

const base = __ENV.BENCH_URL;
const mode = __ENV.BENCH_MODE;
const duration = Number(__ENV.BENCH_MS);
const vus = Number(__ENV.BENCH_VUS);
const warmup = Number(__ENV.BENCH_WARMUP);
const method = __ENV.BENCH_METHOD;
const path = __ENV.BENCH_PATH;
const body = __ENV.BENCH_BODY || null;
const params = {
    redirects: 0,
    timeout: "10s",
    headers: body ? { "Content-Type": "application/json" } : {},
};

const ok = new Counter("bench_ok");
const errors = new Counter("bench_errors");
const latency = new Trend("bench_latency", true);

export const options = {
    discardResponseBodies: true,
    summaryTrendStats: ["med", "p(95)", "p(99)", "p(99.9)"],
    scenarios: {
        load: mode === "http"
            ? { executor: "constant-vus", vus, duration: duration + "ms", gracefulStop: "10s" }
            : { executor: "per-vu-iterations", vus, iterations: 1,
                maxDuration: (duration + 60000) + "ms" },
    },
};

function request() {
    const response = http.request(method, base + path, body, params);
    if (response.status === 200) {
        ok.add(1);
        latency.add(response.timings.duration);
    } else {
        errors.add(1);
    }
}

function echo() {
    let opened = false;
    let finished = false;
    const response = ws.connect(base.replace("http:", "ws:") + "/ws", {}, (socket) => {
        let sequence = 0;
        let payload;
        let sentAt;
        function send() {
            payload = "msg" + sequence++;
            sentAt = Date.now();
            socket.send(payload);
        }
        socket.on("open", () => {
            opened = true;
            socket.setTimeout(() => {
                finished = true;
                socket.close();
            }, duration);
            send();
        });
        socket.on("message", (message) => {
            if (message !== payload) {
                errors.add(1);
                finished = true;
                socket.close();
                return;
            }
            ok.add(1);
            latency.add(Date.now() - sentAt);
            send();
        });
        socket.on("close", () => {
            if (opened && !finished) {
                errors.add(1);
                finished = true;
            }
        });
    });
    if (!response || response.status !== 101 || !opened || !finished) {
        errors.add(1);
    }
}

export default function () {
    if (mode === "ws") {
        echo();
    } else if (mode === "soak") {
        for (let i = 0; i < warmup; i++) http.get(base + "/healthz", params);
        const deadline = Date.now() + duration;
        while (Date.now() < deadline) request();
    } else {
        request();
    }
}

// Keep the runner independent of k6's built-in summary export format.
export function handleSummary({ metrics, state }) {
    const timings = metrics.bench_latency?.values || {};
    return { [__ENV.BENCH_SUMMARY]: JSON.stringify({
        requests: metrics.bench_ok?.values.count || 0,
        errors: metrics.bench_errors?.values.count || 0,
        p50: timings.med ?? null,
        p95: timings["p(95)"] ?? null,
        p99: timings["p(99)"] ?? null,
        p999: timings["p(99.9)"] ?? null,
        elapsed_ms: state.testRunDurationMs,
    }) };
}
