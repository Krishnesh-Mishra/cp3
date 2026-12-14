# postgres-registration

An HTTP registration service backed by PostgreSQL. It installs the
[`postgres-cp3`](https://github.com/Krishnesh-Mishra/postgres-cp3) package
(v0.2.0 async API) with the normal package flow, creates a `users` table on
startup, and writes a row for every `POST /register`.

## Prerequisites

- A running PostgreSQL server (17.x is what the package is tested against).
- The database and user named by the environment variables below. The default
  values point at a local `postgres` database owned by `postgres`.

## Install and run

```sh
cp3 install https://github.com/Krishnesh-Mishra/postgres-cp3
cp3 run src/index.cp3
```

The example is written against the v0.2.0 async API: `connect`/`connectTo`,
`queryParams` and `execute` are awaited, parameters are packed with
`textParam`/`pack2`, and result inspection (`resultOk`, `resultError`,
`rowCount`, `value`, `clear`) is synchronous.

> **Requires a rebuilt package:** this example needs a `postgres-cp3` release
> pak rebuilt with the current cp3c. The v0.2.0 pak currently published on
> GitHub is `formatVersion` 1, which cp3 0.3.1 rejects ("unsupported .cp3pak
> formatVersion 1 (rebuild the package with a newer cp3c)"). Re-run
> `cp3 install https://github.com/Krishnesh-Mishra/postgres-cp3` once upstream
> ships a pak rebuilt with the current cp3c. Until then, `cp3 install` may
> fail with that error and the example cannot be run against the published
> pak.

`cp3 install` records the package in `.cp3/lock.json` and installs its platform
native bundle beside the project. No vendored copy or manual native setup is
needed.

Configuration is read from the environment:

| Variable | Default | Meaning |
| --- | --- | --- |
| `CP3_PG_CONNINFO` | *(empty)* | Full libpq connection string; when set, it wins over the `CP3_PG_*` fields |
| `CP3_PG_HOST` | `localhost` | PostgreSQL host |
| `CP3_PG_PORT` | `5432` | PostgreSQL port |
| `CP3_PG_DB` | `postgres` | Database name |
| `CP3_PG_USER` | `postgres` | Database user |
| `CP3_PG_PASSWORD` | `postgres` | Database password |
| `PORT` | `3000` | HTTP listen port |

For example:

```sh
CP3_PG_DB=app CP3_PG_USER=app CP3_PG_PASSWORD=secret PORT=8080 cp3 run src/index.cp3
```

Or with a full connection string:

```sh
CP3_PG_CONNINFO="host=localhost port=5432 dbname=app user=app password=secret" cp3 run src/index.cp3
```

The service creates this table if it does not exist:

```sql
CREATE TABLE IF NOT EXISTS users (
  id BIGSERIAL PRIMARY KEY,
  name TEXT NOT NULL,
  email TEXT NOT NULL UNIQUE,
  created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
```

## Try it

```sh
curl -i -X POST http://localhost:3000/register \
  -H "Content-Type: application/json" \
  -d '{"name":"Ada Lovelace","email":"ada@example.com"}'
```

```json
{"id":1,"name":"Ada Lovelace","email":"ada@example.com"}
```

Registering the same email again returns `409` with PostgreSQL's duplicate-key
message. Read a registration back by id:

```sh
curl http://localhost:3000/users/1
```

```json
{"id":1,"name":"Ada Lovelace","email":"ada@example.com"}
```

`GET /healthz` returns `{"status":"ok"}`. A missing field on `POST /register`
returns `400`, an unknown user id returns `404`, and other database errors
return `500`.

The server runs with one worker thread because a PostgreSQL connection belongs
to one thread at a time.
