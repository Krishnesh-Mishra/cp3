// json-post-route (js entry) -- node:http only, no dependencies.
//
// Run: node main.mjs [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz -> 200 text/plain "ok"
//   POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
//     -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
//     -> 400 text/plain "bad request" (missing / wrong-typed field)
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The JSON body is scanned by hand (no JSON library):
// "name" is a string without escapes, "score" an integer, "ok" true/false.

import http from "node:http";

const port = Number(process.argv[2] ?? 8080);

function skipSpaces(body, i) {
  while (i < body.length && (body[i] === " " || body[i] === "\t" || body[i] === "\r" || body[i] === "\n")) {
    i++;
  }
  return i;
}

function parseString(body, i) {
  if (i >= body.length || body[i] !== '"') return { value: "", i, ok: false };
  i++;
  let value = "";
  while (i < body.length && body[i] !== '"') {
    if (body[i] === "\\") return { value, i, ok: false };
    value += body[i];
    i++;
  }
  if (i >= body.length) return { value, i, ok: false };
  return { value, i: i + 1, ok: true };
}

function parseInt(body, i) {
  let sign = 1;
  if (i < body.length && body[i] === "-") {
    sign = -1;
    i++;
  }
  let value = 0;
  let digits = 0;
  while (i < body.length && body[i] >= "0" && body[i] <= "9") {
    value = value * 10 + (body[i].charCodeAt(0) - 48);
    digits++;
    i++;
  }
  if (digits === 0) return { value: 0, i, ok: false };
  return { value: sign * value, i, ok: true };
}

function parseBool(body, i) {
  if (body.startsWith("true", i)) return { value: true, i: i + 4, ok: true };
  if (body.startsWith("false", i)) return { value: false, i: i + 5, ok: true };
  return { value: false, i, ok: false };
}

function skipValue(body, i) {
  if (i < body.length && body[i] === '"') {
    const parsed = parseString(body, i);
    return { i: parsed.i, ok: parsed.ok };
  }
  if (body.startsWith("true", i)) return { i: i + 4, ok: true };
  if (body.startsWith("false", i)) return { i: i + 5, ok: true };
  if (body.startsWith("null", i)) return { i: i + 4, ok: true };
  let n = 0;
  while (i < body.length && "-0123456789.eE+".includes(body[i])) {
    i++;
    n++;
  }
  return { i, ok: n > 0 };
}

function parseBody(body) {
  const result = { name: "", score: 0, ok: false, valid: false };
  let seenName = false;
  let seenScore = false;
  let seenOk = false;
  let i = skipSpaces(body, 0);
  if (i >= body.length || body[i] !== "{") return result;
  i++;
  i = skipSpaces(body, i);
  if (i < body.length && body[i] === "}") {
    i++;
    i = skipSpaces(body, i);
    if (i !== body.length) return result;
    return result; // {} -- every field is missing, so invalid
  }
  for (;;) {
    i = skipSpaces(body, i);
    const key = parseString(body, i);
    if (!key.ok) return result;
    i = skipSpaces(body, key.i);
    if (i >= body.length || body[i] !== ":") return result;
    i = skipSpaces(body, i + 1);
    if (key.value === "name") {
      const parsed = parseString(body, i);
      if (!parsed.ok) return result;
      result.name = parsed.value;
      seenName = true;
      i = parsed.i;
    } else if (key.value === "score") {
      const parsed = parseInt(body, i);
      if (!parsed.ok) return result;
      result.score = parsed.value;
      seenScore = true;
      i = parsed.i;
    } else if (key.value === "ok") {
      const parsed = parseBool(body, i);
      if (!parsed.ok) return result;
      result.ok = parsed.value;
      seenOk = true;
      i = parsed.i;
    } else {
      const skipped = skipValue(body, i);
      if (!skipped.ok) return result;
      i = skipped.i;
    }
    i = skipSpaces(body, i);
    if (i < body.length && body[i] === ",") {
      i++;
      continue;
    }
    if (i < body.length && body[i] === "}") {
      i++;
      break;
    }
    return result;
  }
  i = skipSpaces(body, i);
  if (i !== body.length) return result;
  result.valid = seenName && seenScore && seenOk;
  return result;
}

function respond(res, status, contentType, body) {
  res.writeHead(status, {
    "Content-Type": contentType,
    "Content-Length": Buffer.byteLength(body),
  });
  res.end(body);
}

const server = http.createServer((req, res) => {
  const chunks = [];
  req.on("data", (chunk) => chunks.push(chunk));
  req.on("end", () => {
    const body = Buffer.concat(chunks).toString("utf8");
    const path = req.url.split("?")[0];
    if (req.method === "GET" && path === "/healthz") {
      respond(res, 200, "text/plain", "ok");
    } else if (req.method === "POST" && path === "/echo") {
      const parsed = parseBody(body);
      if (parsed.valid) {
        const out =
          '{"name":"' + parsed.name + '","score":' + (parsed.score + 1) +
          ',"ok":' + (parsed.ok ? "true" : "false") + "}";
        respond(res, 200, "application/json", out);
      } else {
        respond(res, 400, "text/plain", "bad request");
      }
    } else {
      respond(res, 404, "text/plain", "not found");
    }
  });
});

server.listen(port, "127.0.0.1", () => {
  console.log(`listening on http://127.0.0.1:${port}`);
});
