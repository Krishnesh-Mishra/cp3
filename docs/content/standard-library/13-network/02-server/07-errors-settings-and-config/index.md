---
title: "Errors, settings, and config"
---
## Definition

Three cross-cutting concerns live here, grouped because they all configure the app *as a whole* rather than one route:

1. **Errors** — when a handler throws, who answers, and with what. (Page 1.)
2. **Configuration at construction** — `createServer({...})`: threads, TLS, CORS, static files, body limits, trust proxy, views, `onError` — installed before your first route. (Page 2.)
3. **Settings at runtime** — `app.set(...)` and friends: trust-proxy rules, routing switches, view engines, locals bags. (Page 3.)

## Contents of this sub-section

1. [Errors and onError](./01-errors-and-onerror.md) — throw → catcher-or-500, the single slot, `httpError` values
2. [Create-server configuration](./02-create-server-configuration.md) — every `createServer({...})` key, install order, and the honestly-inert reserved keys
3. [Settings, trust proxy, and views](./03-settings-trust-proxy-and-views.md) — `app.set/get`, engines, locals, render, and the proxy-chain walk

Next after this sub-section: [WebSockets on the server](../08-websockets-on-the-server.md).
