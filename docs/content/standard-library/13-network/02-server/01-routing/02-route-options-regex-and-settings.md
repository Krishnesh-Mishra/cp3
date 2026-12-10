---
title: "Route options, regex paths, and settings"
---
## Definition

Plain routes (previous page) match exactly: letter case and trailing slash are significant. Relaxed matching — under which `/Health` and `/health/` address the same route — is available in exactly two places, and the location of each determines this page:

1. **Per-route options** — a middle argument on one route: `app.get(path, { caseSensitive: true, strict: true }, handler)`.
2. **App settings** — two switches for the whole application: `"case sensitive routing"` and `"strict routing"`, set with `app.set(...)`, `app.enable(...)`, `app.disable(...)`.

Both feed the **extended routing engine**, which also handles the additional path kinds: regular expressions and mixed arrays. This page defines the options, the engine selection rule, and the differences from plain routes.

## The two routing options

### `caseSensitive` — whether letter case is significant

- `false` (the extended engine's default): literal boxes compare ignoring body case. `/USERS/42` matches the route `/users/:id`.
- `true`: `/USERS/42` does not match `/users/:id`.
- Captured parameter values always keep their original case either way.

### `strict` — does a trailing slash matter?

- `false` (default): one trailing slash is optional. The route `/health` matches both `/health` and `/health/`. (The root `/` is the exception: it stays itself.)
- `true`: the trailing slash must match the pattern exactly. `/health/` is a different address from `/health`.

## The three extended spellings

### 1. Per-route options (three arguments)

```ts
app.get("/Case", { caseSensitive: true, strict: true }, handler);
app.get("/loose", { strict: false }, handler); // caseSensitive inherits the app setting
```

The middle object is an options literal with only two known keys, `caseSensitive` and `strict`, each a boolean. An omitted key *inherits*: the app setting decides. An explicit `false` overrides an app setting of `true` (per-route wins over app-wide — this is the web-framework rule CP3 follows). Any other key in that object is a compile-time error naming the supported pair.

### 2. Regex paths

```ts
app.get(/\/commits\/(\d+)/, (req, res) => {
  res.text("commit " + req.params.get("0"));
});
```

- The path is a **regular expression literal**. Matching uses *search* semantics (like the familiar `test`): the regex matches if it matches **anywhere** in the path. Anchor it yourself (`/^\/commits\/(\d+)$/`) if you want whole-path matching.
- **Captures:** unnamed groups land under numeric names `"0"`, `"1"`, ... where group 1 is `"0"` (the web-framework convention). Named groups `(?<name>...)` land under their names.
- Regex paths read **no options**: body case comes from the regex's own `i` flag, and `strict` does not apply (there is no literal to be strict about). The `g`/`y` flags are stripped before compiling — a stateful global regex would otherwise walk across requests.
- Captures are **percent-decoded once** (`%41` becomes `A`; a malformed `%` sequence stays literal, and `+` stays `+` — that is query-string decoding, not path decoding).

### 3. Array-literal paths

```ts
app.get(["/a", /\/b\/(\d+)/], handler);
```

Each element (string or regex) is tried in order; the **first match wins**. This form always uses the extended engine, so its string elements honor `caseSensitive`/`strict` (per-route options or app settings). Remember the contrast from page 1: a plain string *variable* holding `string[]` paths registers once per element through the classic engine; only array **literals** take this extended path.

## App settings: the same options, app-wide

```ts
app.set("case sensitive routing", true);
app.enable("strict routing");
app.disable("strict routing");
const strictOn: boolean = app.enabled("strict routing");
```

- `app.set(name, value)` stores a setting (chainable). The two routing keys take booleans; the settings table as a whole accepts scalars — string, number, boolean, null, or a string array. Function-valued settings are not supported.
- `app.enable(name)` / `app.disable(name)` are the boolean shortcuts; `app.enabled(name)` reads back a boolean; `app.disabled(name)` is its negation.
- For route matching, `app.get("case sensitive routing")` (the one-argument settings read — distinct from the route verb `app.get(path, handler)`) reads the stored boolean.

**Timing rule (important):** settings are **snapshotted when a route is registered**, the way web frameworks compile paths at registration. Set the switches *before* pinning extended routes; changing them afterwards does not rewire already-pinned routes. Per-route options, when present, override the snapshot for that route.

## Engine selection

| Your spelling | Engine | Case | Trailing slash |
| --- | --- | --- | --- |
| `app.get("/plain", handler)` (string path, one handler) | classic | exact | significant |
| `app.get("/plain", [h1, h2])` (handler array) | classic | exact | significant |
| `app.get(["/a", "/b"], handler)` (array literal) | extended | app/per-route setting (default forgiving) | optional by default |
| `app.get(/regex/, handler)` | extended | from the regex `i` flag | n/a (search semantics) |
| `app.get(path, {caseSensitive?, strict?}, handler)` | extended | option, else app setting | option, else app setting |
| `app.get(stringArrayVariable, handler)` | classic, once per element | exact | significant |

Plain-route captures are **not** percent-decoded; extended-engine captures are decoded once. If you switch a route from classic to extended (say, by adding options), param values containing `%XX` start decoding — usually what you want, occasionally a surprise. Now you know why.

## The extended string grammar

The extended engine's string patterns extend the classic ones:

- everything from page 1 (literals, `:name`, `:name?`, `*name`, `:name(regex)`), plus
- **compound segments**: `/file-:name.:ext` matches `file-report.txt` with `name = "report"`, `ext = "txt"` (matched character by character).

Compound segments are also the honest reason to reach for the extended engine (via any of the three spellings) when filenames or slugs carry decorations.

## URL-decoded params and the decode fallback

Extended captures decode exactly once, tolerantly: a malformed escape (`%`, `%zz`, `%1`) is left literal instead of failing the request — the web-framework behavior of falling back to the raw value when proper decoding throws. `+` is never turned into a space in paths (that rule belongs to query strings and form bodies). If your segment legitimately contains a literal `%20` you want preserved, the tolerance will still decode it; there is no per-route "do not decode" switch today.

## Common pitfalls

1. **Setting the app switches after pinning routes.** Snapshots were taken at registration. Set first, pin second.
2. **Expecting per-route options on a two-argument plain route to forgive case.** Options only exist in the three-argument form, which selects the extended engine.
3. **Using a regex path without anchors and wondering why `/x/commits/5/y` matched.** Search semantics: anchor with `^...$` yourself.
4. **Reading group 1 as `params.get("1")`.** Group 1 is `"0"` in CP3 (and in the web frameworks it mirrors). Group 2 is `"1"`.
5. **Assuming plain and extended captures decode identically.** They do not (see the table note).

## Next step

[Router, sub-apps, and chains](./03-router-sub-apps-and-chains.md) — grouping routes into mountable bundles.
