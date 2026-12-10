---
title: "Cookies"
---
## Definition

HTTP requests are stateless: each request arrives independently of previous requests. A **cookie** is the standard mechanism for retaining state: a small named value that the server sends to the browser, which the browser stores and attaches to subsequent requests to the same site.

The cycle is:

1. The server sends a cookie, for example `session=42`, in a `Set-Cookie` response header.
2. The browser stores the cookie.
3. On later requests, the browser attaches the cookie automatically: `Cookie: session=42`.
4. The server reads the cookie and identifies the session to which the request belongs.

Retained state of this kind is how logins persist across requests. This section covers the complete cycle in CP3: setting cookies (`res.cookie`), clearing them, reading them back (`req.cookies`), and *signing* them so that a tampered cookie is detectable (`req.signedCookies`).

## The cycle in code

```ts
import { createServer } from "std/network";

const app = createServer();

app.get("/login", (req, res) => {
  res.cookie("session", "42", { httpOnly: true, path: "/" });
  res.text("logged in");
});

app.get("/me", (req, res) => {
  const id = req.cookies.get("session") ?? "anonymous";
  res.text("you are " + id);
});
```

- `res.cookie(name, value, options?)` adds a `Set-Cookie` header to the response and returns `res` (chainable).
- The browser stores the cookie and sends `Cookie: session=42` on later requests.
- `req.cookies` is the server-side Map of the cookies that arrived. Missing values follow the `?? "fallback"` pattern from the request section.

## Contents of this sub-section

1. [Setting and clearing cookies](./01-setting-and-clearing-cookies.md) — every `res.cookie` option, and `res.clearCookie`
2. [Reading and signing cookies](./02-reading-and-signing-cookies.md) — `req.cookies`, `cookieParser`, secrets, `signed: true`, `req.signedCookies`

## The governing security constraint

A cookie is written by the server but carried by the client; any client can edit its cookies. Plain reading (`req.cookies`) therefore provides no integrity guarantee. **Signing** (page 2) attaches a signature that only the server can verify: edited cookies fail verification and are absent from `req.signedCookies`. Session identifiers and user identities belong in signed cookies. Even then, the cookie value *identifies* a server-side session; it is not itself the session data or an authorization decision.

Next: [setting and clearing](./01-setting-and-clearing-cookies.md).
