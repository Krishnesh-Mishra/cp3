// k6 load script for the tech-empower/plain case.
//
// Purpose: replaces the Python-thread load generator in runner.py for
// *throughput* measurement. Python's http.client threads are
// GIL/connection-churn bound and unreliable for throughput numbers;
// k6 (Go) drives a constant number of virtual users with keep-alive
// connections instead. Correctness verification of the routes
// remains in runner.py (this script's checks are cheap sanity checks
// only, and runner.py keeps the sequential /json latency measurement
// in Python, so row p50/p95 semantics are unchanged).
//
// Env inputs (all optional):
//   BASE_URL  Base URL of the server under test (default http://127.0.0.1:8080)
//   ROUTE     plaintext | json (default "plaintext")
//   VUS       Constant virtual users / concurrency (default 20)
//   DURATION  Load duration, k6 duration string (default "10s")
//
// Example:
//   k6 run --quiet \
//     --env BASE_URL=http://127.0.0.1:8080 \
//     --env ROUTE=plaintext --env VUS=20 --env DURATION=10s \
//     --summary-export summary.json load/k6.js
//
// runner.py invokes it exactly that way (ROUTE=plaintext, VUS from
// --concurrency, DURATION from --seconds) when k6 is available and
// parses `metrics.http_reqs` / `metrics.http_req_failed` out of the
// summary-export JSON for the row's rps / requests / load errors.

import http from "k6/http";
import { check } from "k6";

const BASE_URL = (__ENV.BASE_URL || "http://127.0.0.1:8080").replace(/\/+$/, "");
const ROUTE = (__ENV.ROUTE || "plaintext").toLowerCase();

export const options = {
    scenarios: {
        main: {
            executor: "constant-vus",
            vus: __ENV.VUS ? parseInt(__ENV.VUS, 10) : 20,
            duration: __ENV.DURATION || "10s",
            exec: "runRoute",
        },
    },
    thresholds: {
        http_req_failed: ["rate==0"],
    },
};

function pathFor(route) {
    switch (route) {
        case "json":
            return "/json";
        case "plaintext":
        default:
            return "/plaintext";
    }
}

export function runRoute() {
    const url = BASE_URL + pathFor(ROUTE);
    const res = http.get(url);
    const checks = {
        "status 200": (r) => r.status === 200,
    };
    if (ROUTE === "plaintext") {
        checks["body is Hello, World!"] = (r) => r.body === "Hello, World!";
    } else if (ROUTE === "json") {
        // Tolerant of spacing variants (`"message": "..."` vs
        // `"message":"..."`): only the message text is asserted.
        checks["body is hello message"] = (r) =>
            typeof r.body === "string" && r.body.includes("Hello, World!");
    }
    check(res, checks);
}
