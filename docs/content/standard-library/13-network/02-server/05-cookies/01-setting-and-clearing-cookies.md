---
title: "Setting and clearing cookies"
---
## Definition

`res.cookie(name, value, options)` instructs the browser to store `name` with the given `value`. It adds a `Set-Cookie` header to the response and returns `res` for chaining. The **options** specify the conditions of storage: retention period, applicable path and domain, script access, and whether the cookie is restricted to encrypted connections.

```ts
res.cookie("theme", "dark", { maxAge: 7 * 24 * 3600, path: "/" });
res.cookie("sid", "42", { httpOnly: true, secure: true, sameSite: "lax" });
res.text("done"); // preparation chains; the text call actually sends
```

## Every option, one by one

All keys are optional, and the options object must be an object literal at the call site (the compiler reads the keys statically). Unknown keys are ignored.

### `maxAge` — remember for this many seconds

- **Spelling:** a number of **seconds** (CP3's landed meaning — note that some web frameworks spell this option in milliseconds; CP3 does not. `maxAge: 60` is one minute here).
- Written to the wire as `Max-Age=<whole seconds>` (fractional values truncate to whole seconds).
- No `maxAge` and no `expires` means a *session* cookie: the browser forgets it when the browser session ends.

### `expires` — remember until this moment

- **Spelling:** a number means **epoch milliseconds** (converted to the HTTP date text, e.g. `Wed, 21 Oct 2015 07:28:00 GMT`). A string is passed through verbatim as the date text (you are responsible for its format).
- When both `maxAge` and `expires` are set, both notes are written; browsers prefer `Max-Age` when both are present. Prefer one clock per cookie.

### `path` — where the cookie is shown

- The browser attaches the cookie only to requests whose address starts with this path. `"/"` (the common choice) means everywhere on the site. A narrower path (like `"/admin"`) scopes the cookie to that area.
- **Clearing trap (preview of `clearCookie` below):** browsers key cookies by (name, path, domain). To *delete* a cookie you must clear it with the same path/domain it was set with, or the old cookie quietly survives.

### `domain` — which hosts see the cookie

- Restricts (and can broaden to subdomains) the hosts the browser will show the cookie to. Omit it for the exact host that set the cookie — the safe default for most apps. Set it only for deliberate cross-subdomain sharing.

### `secure` — encrypted doors only

- `Secure` note: the browser attaches this cookie **only over https**. Set it on anything sensitive served over TLS. (Over plain http the browser simply never sends it back — a silent failure mode if you set it during local http testing.)

### `httpOnly` — page scripts may not read it

- `HttpOnly` note: the cookie is sent with requests but is invisible to page JavaScript (`document.cookie` cannot see it). This is the standard hardening for session cookies: a script-injection flaw cannot simply steal the session id by reading cookies. Set it on session cookies habitually.

### `sameSite` — cross-site sending rules

- **Spelling:** a **string literal** — `"strict"`, `"lax"`, or `"none"` (a variable here is a compile error; the values are checked statically). Written as `SameSite=Strict|Lax|None`.
- In plain words: `"strict"` = never send on cross-site requests (even when following a link *to* you); `"lax"` = no cross-site posting, but top-level navigation GETs carry it (the friendly default for session cookies); `"none"` = always send, including cross-site (browsers require `Secure` alongside `"none"` for this to work — set both or the browser drops it).

### `signed` — wax-seal the value

- `signed: true` stamps the value with a signature your server can verify later (page 2, full story). Requires a secret configured (`app.set("secret", ...)` or `cookieParser(secret)`); without one, the call **throws** synchronously.
- Signed values are transmitted as `s:<value>.<signature>` inside the cookie value.

## The value itself: encoding and name rules

- **Values are percent-encoded** on write (the `encodeURIComponent` alphabet): spaces and punctuation become `%XX` so the note survives header transport intact.
- **Names are validated:** empty names, or names containing spaces, control characters, `;`, `,`, or `=`, throw immediately (`invalid cookie name`). A bad name is a programming error, so CP3 fails loudly at the call instead of emitting a corrupt header.

## `res.clearCookie(name, options?)` — tear up the cookie

```ts
res.clearCookie("theme");
res.clearCookie("session", { path: "/" }); // match the path/domain used at set time
```

Writes the cookie with an empty value, `Expires` in the distant past (the Unix epoch) and `Max-Age=0` — the standard "forget this now" note. `Path=/` is defaulted when you pass none. Remember the keying rule above: clearing with a different `path`/`domain` than the original set leaves the original cookie alive in the browser.

```ts
// chainable, terminal still belongs to your send:
res.clearCookie("theme").text("theme cleared");
```

## What lands on the wire

```ts
res.cookie("sid", "42", { maxAge: 60, path: "/", httpOnly: true, sameSite: "lax" });
```

becomes (order fixed by the builder):

```text
Set-Cookie: sid=42; Max-Age=60; Path=/; HttpOnly; SameSite=Lax
```

(`Expires` slots in after the value when set, before `Max-Age`; `Domain` follows `Max-Age`; `Secure` precedes `HttpOnly`.) Multiple `res.cookie` calls produce multiple `Set-Cookie` notes — never comma-mashed — which is why fetch-side reading uses `headers.getSetCookie()` (fetch section) and server-side `req.cookies` parses them all back into one Map.

## Common pitfalls

1. **`maxAge` in milliseconds (framework habit).** CP3: seconds. A "day" is `86400`, not `86400000`.
2. **`signed: true` with no secret configured.** Synchronous throw. Configure the secret (next page) first.
3. **Clearing with the wrong path.** Cookie survives. Mirror the set-time `path`/`domain`.
4. **`secure: true` while testing on plain http.** Browser never sends it back; looks like your cookie code is broken. It is the flag, working.
5. **`sameSite` from a variable.** String literals only.
6. **Expecting `res.cookie` to send anything.** It prepares; your terminal call sends.

## Next step

[Reading and signing cookies](./02-reading-and-signing-cookies.md) — `req.cookies`, `cookieParser`, secrets, and the wax seal.
