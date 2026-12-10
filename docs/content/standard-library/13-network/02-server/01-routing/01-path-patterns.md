---
title: "Path patterns"
---
## Definition

A **path pattern** is a route with blanks. The visitor's address is a filled form; the route matches when every literal piece lines up and each blank gets one chunk of the form.

Think of the address `/users/42/posts/7` as four boxes separated by slashes: `users`, `42`, `posts`, `7`. A pattern is also boxes. Matching walks box by box:

- A **literal** box (`users`) matches only the same word.
- A **parameter** box (`:id`) matches any one box and remembers it under the name `id`.
- A **wildcard** box (`*` or `*name`) swallows the rest of the form, slashes and all.

That is the entire idea. The rest of this page is the six route wordings CP3 supports, each with its exact matching rule.

## Form 1: literals

```ts
app.get("/health", handler);        // matches GET /health only
app.get("/files/report.txt", handler);
```

Literal boxes compare **exactly** on plain routes: same bodies, same case, and the trailing slash counts. `/Health` is not `/health`; `/health/` is not `/health` (the extended engine on the next page can be told to forgive both — plain routes do not forgive by default).

## Form 2: named parameters `:name`

```ts
app.get("/users/:id", (req, res) => {
  res.text("user " + req.params.get("id"));
});
app.get("/users/:uid/posts/:pid", (req, res) => {
  res.text(req.params.get("uid") + "/" + req.params.get("pid"));
});
```

- `:name` matches **exactly one segment** (one box — never a slash, never empty).
- The captured text lands in `req.params` under `name`, as a `Map<string, string>`. Missing names read as `""`.
- Several parameters per pattern are fine; captures are recorded in pattern order.
- Each matched route produces a **fresh** params Map, so a chain passing through several routes never sees stale captures from an earlier route.

## Form 3: optional parameters `:name?`

```ts
app.get("/opt/:id?", (req, res) => {
  res.text("opt:" + (req.params.get("id") === "" ? "absent" : req.params.get("id")));
});
// GET /opt     -> matches, id absent
// GET /opt/7   -> matches, id = "7"
```

The trailing `?` makes the segment optional: the pattern matches with the segment present *or* absent (the preceding slash goes with it). When absent, the name is simply not captured — `req.params.get("id")` is `""`, which is how you detect it.

## Form 4: wildcards `*` and `*name`

```ts
app.get("/files/*splat", (req, res) => {
  res.text("files:" + req.params.get("splat"));
});
// GET /files/a/b.txt  -> splat = "a/b.txt"

app.get("*", handler);   // matches every path (the catch-all sign)
app.get("/*", handler);  // same catch-all spelling
```

- A **trailing** `*` or `*name` swallows the remainder of the path, slashes included. `*splat` stores that remainder under `splat`; a bare `*` stores it under the name `"*"` (a second wildcard overwrites the first).
- A trailing wildcard needs its slash to be there: `/files/*` matches `/files/a/b` but **not** bare `/files`.
- A **mid-pattern** `*` swallows exactly one segment.
- A `*` inside a larger box (like `/file-*`) is *not* a wildcard — it compares literally.
- The whole-pattern spellings `"*"` and `"/*"` match any path, any verb aside (verb rules still apply per route).

## Form 5: regex-constrained parameters `:name(regex)`

```ts
app.get("/num/:id(\\d+)", (req, res) => {
  res.text("num:" + req.params.get("id"));
});
// GET /num/42 -> matches, id = "42"
// GET /num/ab -> no match: falls through (typically to 404)
```

The `(...)` part is a small regular expression that the segment must match **completely** (anchored at both ends — `/num/42x` does not match `:id(\d+)`). Supported subset, in plain words:

- literal characters and `.` (any single character);
- character classes `[...]` with ranges (`a-z`), negation (`[^...]`), and the shortcuts `\d` (digits), `\w` (word characters), `\s` (space) plus their negations `\D`, `\W`, `\S`;
- groups `(...)` and non-capturing `(?:...)`, alternation with `|`;
- quantifiers `*`, `+`, `?`, and `{n}`, `{n,}`, `{n,m}` (greedy, with backtracking; a lazy `?` suffix is accepted and behaves the same for matching).

Invalid or oversized patterns simply never match (the matcher fails safe, not loud). Patterns longer than 512 characters and segments longer than 4096 are refused by the matcher’s budget guard.

## Form 6: the verb-only catch-all `app.any` / `app.all`

```ts
app.any("/ping", handler);  // every verb, this path pattern
app.all("/ping", handler);  // identical twin spelling
```

`any`/`all` register the route for all verbs (the wildcard method row). Reach for it for health probes, echo endpoints, and logging routes. Note the twin: `all` exists because web-framework spellings vary; in CP3 they are the same registration.

## What matching never does

Three honest limits of the plain engine:

1. **No percent-decoding surprises to rely on:** plain-route captures carry the segment as received. (The extended engine on page 2 percent-decodes captures once — a real difference to know about when you switch engines.)
2. **No compound segments in the plain engine:** `/file-:name` is a literal box in the classic matcher, not a fill-in. Compound segments belong to the extended regex engine (page 2); if you need them, register through a regex path or the three-argument options form.
3. **Params are per-route.** When the walk moves to the next route, `req.params` is replaced by that route's captures. Read params inside the handler that matched, not "later."

## How the walk uses your patterns

For each request, the dispatcher walks routes in registration order. For each route: verb must match (or be the any-verb row), then the pattern must match the path. On a match it fills a fresh params Map, records the matched pattern text as `req.route`, runs any `app.param(...)` callbacks for the captured names (page 3 of this sub-section), then runs the handler. If the handler answers, the walk stops. If it calls `next()` — or simply finishes without answering — the walk continues from the next route. Patterns are matched against the **path only**; the query string (`?q=1`) was already split off before dispatch (the [request pages](../02-request/index.md) show where it went: `req.query`).

## The backtracking matcher

Optional parameters make matching a small search problem: `/opt/:id?/edit` against `/opt/edit` requires *not* consuming `edit` as `id`, then matching the literal. CP3's matcher backtracks: it tries consuming first, and if the rest fails, retries with the optional segment absent. Wildcards and regex segments participate in the same search. Bounded work guards keep pathological patterns from eating the loop. You never program this search — but knowing it exists explains why optional-then-literal patterns work intuitively.

## Common pitfalls

1. **Two parameters in one box** (`/:a-:b`) on a plain route — literal compare, never matches what you expect. Use the extended engine or two boxes.
2. **Expecting `/files/*` to match `/files`.** The slash is required; pin a second route for the bare path if you need it.
3. **Reading `req.params` for a name the winning route never captured.** `""` is the answer; check the winning pattern.
4. **Forgetting that the verb is part of the match.** Right path, wrong verb, no match → 404.
5. **Greedy catch-all pinned early.** `"*"` matches everything; pin it last, as the fallback.

## Next step

[Route options, regex paths, and settings](./02-route-options-regex-and-settings.md) — forgiving case and trailing slashes, regex paths, and the two engines.
