# postgres-registration

An HTTP registration service backed by PostgreSQL. It uses
[`postgres-cp3` v0.4.0](https://github.com/Krishnesh-Mishra/postgres-cp3/releases/tag/v0.4.0)
with CP3 0.4.1, creates a `users` table on startup, and writes a row for
every successful `POST /register`.

## Prerequisites

- A running PostgreSQL server (17.x is what the package is tested against).
- The published PostgreSQL package includes native bindings for Windows x64.
  Other targets need a PostgreSQL package built with a matching libpq binding.
- The database and user named by the environment variables below. The default
  values point at a local `postgres` database owned by `postgres`.

## Install and run

```sh
cp3 install https://github.com/Krishnesh-Mishra/postgres-cp3 --auto
cp3 run src/index.cp3
```

The server awaits `createClient` before listening and uses a one-connection
pool. Call `client.queryParams` with values packed by `textParam` and
`pack2`, then release each result with `clear`.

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
