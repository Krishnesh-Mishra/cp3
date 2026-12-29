import http from "k6/http";
import { check } from "k6";

const route = __ENV.ROUTE;
const many = ["queries", "updates", "cached-queries"].includes(route);
const url = __ENV.BASE_URL + "/" + route + (many ? "?queries=20" : "");
const warmup = Number(__ENV.WARMUP);
const vus = Number(__ENV.VUS);
export const options = {
    scenarios: { load: warmup
        ? { executor: "shared-iterations", iterations: warmup, vus: Math.min(vus, warmup), maxDuration: "60s" }
        : { executor: "constant-vus", vus, duration: __ENV.DURATION } },
    thresholds: { http_req_failed: ["rate==0"], checks: ["rate==1"] },
    maxRedirects: 0,
};

function validNumber(n) {
    return Number.isInteger(n) && n >= 1 && n <= 10000;
}

function world(item) {
    return item && validNumber(item.id) && validNumber(item.randomNumber) &&
        (route !== "cached-queries" || item.randomNumber === 1 + (item.id * 7919 + 37) % 10000);
}

function valid(res) {
    if (res.status !== 200) return false;
    const type = (res.headers["Content-Type"] || "").split(";")[0].trim().toLowerCase();
    if (route === "plaintext") return type === "text/plain" && res.body === "Hello, World!";
    if (route === "fortunes") return type === "text/html" &&
        (res.body.match(/<tr>\s*<td>/gi) || []).length === 13 &&
        res.body.includes("Additional fortune added at request time.");
    if (type !== "application/json") return false;
    try {
        const body = res.json();
        if (route === "json") return body.message === "Hello, World!" && Object.keys(body).length === 1;
        if (route === "db") return !!world(body);
        return many && Array.isArray(body) && body.length === 20 && body.every(world);
    } catch (_) { return false; }
}

export default function () {
    check(http.get(url, { timeout: "5s" }), { "valid response": valid });
}

export function handleSummary(data) {
    return { stdout: JSON.stringify(data.metrics) };
}
