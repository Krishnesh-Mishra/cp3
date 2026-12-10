---
title: "Reading and signing cookies"
---
## Definition

Reading is the return path: the browser shows its cookies on every request, and your server reads them from `req.cookies`. **Signing** adds the wax seal from the index page: the server stamps each cookie with a signature only it can produce, so an edited cookie is detectable on return. This page teaches the plain read, the `cookieParser` helper, and the signing cycle end to end.

## `req.cookies` — the cookies, as a Map

```ts
app.get("/echo", (req, res) => {
  res.text(req.cookies.get("session") ?? "missing");
});
```

- Filled by the server from the `Cookie` header on every request, no setup needed. Empty Map when the visitor sent no cookies.
- Reads use the Map habits from the request section (`?? "fallback"` for absent names).
- These are the **raw** values as presented. A signed cookie reads here in its stamped form (`s:...`), percent-encoded as sent. Do not make trust decisions from `req.cookies` alone for anything security-shaped — that is what signing is for.

## `cookieParser(secret?)` — registering the seal key

```ts
import { createServer, cookieParser } from "std/network";

const app = createServer();
app.use(cookieParser("s3cret"));   // registers the signing secret, then passes on
```

- `cookieParser()` with no argument is a pass-through (present for symmetry; the server already parsed `req.cookies`).
- `cookieParser("s3cret")` registers your secret for signature verification and for `signed: true` writes. One optional argument; more is a compile error.
- The secret store is **process-global**: `app.set("secret", ...)` and `cookieParser(secret)` write the same single registry, and the last registration wins for the whole process. Two apps with different secrets in one process share whatever was registered last — a real limitation to know before running two tenants in one binary. (Per-app isolation is not in the landed surface.)
- Alternative spelling for the same registry: `app.set("secret", "s3cret")` (chainable). Pick one registration site per app and keep it boring.

## Signing on write, verifying on read

```ts
app.use(cookieParser("s3cret"));

app.get("/login", (req, res) => {
  res.cookie("session", "42", { signed: true, httpOnly: true, sameSite: "lax" });
  res.text("logged in");
});

app.get("/me", (req, res) => {
  const id = req.signedCookies.get("session") ?? "anonymous";
  res.text("you are " + id);
});
```

Step by step:

1. **Write:** `signed: true` replaces the value with `s:<value>.<signature>`, where the signature is base64 (padding stripped) of HMAC-SHA-1(secret, value) — the Node `cookie-signature` wire format, so cookies are interchangeable with Node's signer if you ever exchange them. The whole stamped value is then percent-encoded into the `Set-Cookie` note as usual.
2. **Read:** `req.signedCookies` is *computed on read*: every cookie whose value verifies against a registered secret appears here with its **original unsigned value**. Verification uses a constant-time comparison (no early-exit tell).
3. **Tamper-evidence:** change one character of the cookie and verification fails; the cookie is **omitted** from `signedCookies` (it still shows up raw in `req.cookies`, which is how you can detect "presented but failed").

`req.signedCookies` with no secret configured is simply empty — reads fail safe to your fallback.

### The three reads, compared

| Read | Trust level | Contents |
| --- | --- | --- |
| `req.cookies` | none (visitor-controlled) | everything presented, raw |
| `req.signedCookies` | verified | only cookies passing signature check, unsigned values |

Use `req.cookies` for preferences (theme, language); use `req.signedCookies` for identity-bearing values. And even verified cookies identify — they do not authorize by themselves; the session record on your server still decides.

## Failure you can see

- `res.cookie(..., { signed: true })` with **no secret registered throws synchronously** (`signed cookie requires a secret`). In a handler, that throw takes the `onError` path. Configure the secret at startup, once, loudly (fail at boot, not at first login).
- Invalid cookie names throw at write time (previous page).
- Verification tries each registered secret in turn (the runtime supports a secret list for rotation at the C++ level; the CP3 `cookieParser(...)` spelling registers a single string — rotate by *replacing* the secret and re-issuing cookies, accepting that old cookies age out, or upgrade the registration code when your deployment needs overlap).

## Why HMAC-SHA-1, of all things

Signing here is byte-compatible with Node's `cookie-parser`/`cookie-signature` ecosystem (HMAC-SHA-1, `s:` prefix, padding-stripped base64). That compatibility is the point — cookies minted by one stack verify in the other — not an endorsement of SHA-1 for new signature designs. The constant-time compare and the secret's secrecy are what carry the security; treat the secret like a password (environment-supplied, never committed, never logged).

## Common pitfalls

1. **Trusting `req.cookies` for identity.** Visitor-editable. Sign identity cookies; read `req.signedCookies`.
2. **`signed: true` before registering a secret.** Synchronous throw. `cookieParser(secret)` (or `app.set("secret", ...)`) first, at startup.
3. **Two apps, two secrets, one process.** Global registry: last registration wins for both. Know it before multi-app deployments.
4. **Logging secrets or signed values at info level.** The cookie is a credential; log its presence, never its content.
5. **Assuming a failed signature deletes the cookie for you.** It only filters your verified view; the browser keeps presenting the (bad) cookie until you `clearCookie` it (previous page).

## Next step

[Body parsing](../06-body-parsing/index.md) — turning the incoming body into a ready-to-use value before your handlers run.
