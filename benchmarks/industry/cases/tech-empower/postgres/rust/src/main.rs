// TechEmpower FrameworkBenchmarks â€” Postgres â€” Rust (std only, zero external crates)
//
// Routes (all GET, bind 127.0.0.1):
//   GET /db                   -> 200 application/json {"id":<id>,"randomNumber":<n>}
//   GET /queries?queries=N    -> 200 application/json array of N world objects
//   GET /fortunes             -> 200 text/html; charset=utf-8 fortunes table
//   GET /updates?queries=N    -> 200 application/json array of N updated world objects
//
// Pooling: PostgreSQL connections are pooled (Arc<Mutex<...>> + Condvar,
// max worker count, created lazily; one checkout per DB-backed HTTP request, returned
// after use, discarded on error, blocking when exhausted).
//
// Env:
//   PORT=8080 (default 8080; argv[1], when present and valid, takes precedence over PORT)
//   CP3_PG_HOST=127.0.0.1 (default)
//   CP3_PG_PORT=5432 (default)
//   CP3_PG_DB=helloworld (default)
//   CP3_PG_USER=postgres (default)
//   CP3_PG_PASSWORD=postgres (default)
//
// Build:
//   cargo build --release
//
// Run:
//   ./target/release/tech-empower-rust [PORT]
//   e.g. PORT=8080 ./target/release/tech-empower-rust
//        ./target/release/tech-empower-rust 8080
//
// Deviation:
//   No postgres crate is used. A minimal Postgres wire-protocol client is
//   implemented directly over std TcpStream (StartupMessage, cleartext
//   PasswordMessage, Simple Query). Only trust (AuthenticationOk) and
//   cleartext-password authentication are supported; other auth methods
//   (e.g. MD5, SASL/SCRAM) return an error. Connections are pooled (max worker count);
//   a connection is discarded (closed with Terminate 'X') only on error.
//   SQL is static except for internally generated integer ids/values.

use std::env;
use std::error::Error;
use std::io::{BufRead, BufReader, Read, Write};
use std::net::{Shutdown, TcpListener, TcpStream};
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Condvar, Mutex};
use std::thread;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

type BoxError = Box<dyn Error + Send + Sync>;
type Result<T> = std::result::Result<T, BoxError>;

// ---------- Random (xorshift64*) ----------

static SEED_COUNTER: AtomicU64 = AtomicU64::new(0);

struct Rng {
    state: u64,
}

impl Rng {
    fn new() -> Self {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|d| d.as_nanos() as u64)
            .unwrap_or(0);
        let pid = std::process::id() as u64;
        let counter = SEED_COUNTER.fetch_add(1, Ordering::Relaxed);
        let mut seed = nanos
            ^ pid.wrapping_mul(0x9e37_79b9_7f4a_7c15)
            ^ counter.wrapping_mul(0xbf58_476d_1ce4_e5b9)
            ^ (nanos >> 32).wrapping_mul(0x94d0_49bb_1331_11eb);
        if seed == 0 {
            seed = 0x9e37_79b9_7f4a_7c15;
        }
        Self { state: seed }
    }

    fn next_u64(&mut self) -> u64 {
        let mut x = self.state;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        self.state = x;
        x.wrapping_mul(0x2545_f491_4f6c_dd1d)
    }

    fn range_1_10000(&mut self) -> i64 {
        1 + (self.next_u64() % 10_000) as i64
    }
}

// ---------- Postgres wire protocol (minimal, std only) ----------

fn connection_limit() -> usize {
    std::env::var("CP3_WORKERS").ok()
        .and_then(|value| value.parse().ok())
        .filter(|&n| n > 0)
        .unwrap_or_else(|| std::thread::available_parallelism().map_or(1, |n| n.get()))
}

fn env_or(key: &str, default: &str) -> String {
    env::var(key).unwrap_or_else(|_| default.to_string())
}

fn read_message(stream: &mut TcpStream) -> Result<(u8, Vec<u8>)> {
    let mut header = [0u8; 5];
    stream.read_exact(&mut header)?;
    let typ = header[0];
    let len = i32::from_be_bytes([header[1], header[2], header[3], header[4]]);
    if len < 4 {
        return Err(format!("postgres: invalid message length {}", len).into());
    }
    let payload_len = (len - 4) as usize;
    if payload_len > 100_000_000 {
        return Err(format!("postgres: message too large {}", payload_len).into());
    }
    let mut payload = vec![0u8; payload_len];
    if payload_len > 0 {
        stream.read_exact(&mut payload)?;
    }
    Ok((typ, payload))
}

fn send_message(stream: &mut TcpStream, typ: u8, body: &[u8]) -> Result<()> {
    let len = (body.len() + 4) as i32;
    let mut header = [0u8; 5];
    header[0] = typ;
    header[1..].copy_from_slice(&len.to_be_bytes());
    stream.write_all(&header)?;
    if !body.is_empty() {
        stream.write_all(body)?;
    }
    stream.flush()?;
    Ok(())
}

/// Parse an ErrorResponse payload and return the 'M' (message) field.
fn parse_error_message(payload: &[u8]) -> String {
    let mut i = 0usize;
    let mut message: Option<String> = None;
    while i < payload.len() {
        let code = payload[i];
        i += 1;
        if code == 0 {
            break;
        }
        let start = i;
        while i < payload.len() && payload[i] != 0 {
            i += 1;
        }
        let field = String::from_utf8_lossy(&payload[start..i]).into_owned();
        if code == b'M' {
            message = Some(field);
        }
        i += 1; // skip NUL terminator (also handles end-of-payload)
    }
    match message {
        Some(m) if !m.is_empty() => format!("postgres error: {}", m),
        _ => "postgres error".to_string(),
    }
}

struct PgClient {
    stream: TcpStream,
    closed: bool,
}

impl PgClient {
    fn connect() -> Result<Self> {
        let host = env_or("CP3_PG_HOST", "127.0.0.1");
        let port: u16 = env_or("CP3_PG_PORT", "5432")
            .parse()
            .unwrap_or(5432);
        let db = env_or("CP3_PG_DB", "helloworld");
        let user = env_or("CP3_PG_USER", "postgres");
        let password = env_or("CP3_PG_PASSWORD", "postgres");

        let mut stream = TcpStream::connect((host.as_str(), port))?;
        let _ = stream.set_nodelay(true);
        let _ = stream.set_read_timeout(Some(Duration::from_secs(30)));

        // StartupMessage: length, protocol 196608, "user\0<user>\0database\0<db>\0\0"
        let mut body: Vec<u8> = Vec::new();
        body.extend_from_slice(&196608i32.to_be_bytes());
        body.extend_from_slice(b"user");
        body.push(0);
        body.extend_from_slice(user.as_bytes());
        body.push(0);
        body.extend_from_slice(b"database");
        body.push(0);
        body.extend_from_slice(db.as_bytes());
        body.push(0);
        body.push(0);
        let total_len = (body.len() + 4) as i32;
        stream.write_all(&total_len.to_be_bytes())?;
        stream.write_all(&body)?;
        stream.flush()?;

        // Authentication / startup phase: done at 'Z', skip 'S'/'K'.
        loop {
            let (typ, payload) = read_message(&mut stream)?;
            match typ {
                b'R' => {
                    if payload.len() < 4 {
                        return Err("postgres: short Authentication message".into());
                    }
                    let code = i32::from_be_bytes([payload[0], payload[1], payload[2], payload[3]]);
                    match code {
                        0 => {
                            // AuthenticationOk
                        }
                        3 => {
                            // CleartextPassword -> PasswordMessage 'p' password\0
                            let mut pw = password.as_bytes().to_vec();
                            pw.push(0);
                            send_message(&mut stream, b'p', &pw)?;
                        }
                        _ => {
                            return Err(format!(
                                "postgres: unsupported authentication method {}",
                                code
                            )
                            .into());
                        }
                    }
                }
                b'E' => {
                    return Err(parse_error_message(&payload).into());
                }
                b'Z' => break,
                _ => {
                    // 'S' ParameterStatus, 'K' BackendKeyData, 'N' NoticeResponse, others: skip
                }
            }
        }

        Ok(Self {
            stream,
            closed: false,
        })
    }

    fn query(&mut self, sql: &str) -> Result<Vec<Vec<Option<String>>>> {
        self.send_queries(&[sql])?;
        self.read_result()
    }

    // Preserve a distinct simple-query message and response boundary per SQL.
    fn send_queries(&mut self, statements: &[&str]) -> Result<()> {
        let mut buf = Vec::new();
        for sql in statements {
            buf.push(b'Q');
            buf.extend_from_slice(&((sql.len() + 5) as u32).to_be_bytes());
            buf.extend_from_slice(sql.as_bytes());
            buf.push(0);
        }
        self.stream.write_all(&buf)?;
        Ok(())
    }

    fn read_result(&mut self) -> Result<Vec<Vec<Option<String>>>> {
        let mut rows: Vec<Vec<Option<String>>> = Vec::new();
        let mut pending_error: Option<String> = None;

        loop {
            let (typ, payload) = read_message(&mut self.stream)?;
            match typ {
                b'D' => {
                    if payload.len() < 2 {
                        return Err("postgres: short DataRow".into());
                    }
                    let num_fields = i16::from_be_bytes([payload[0], payload[1]]);
                    if num_fields < 0 {
                        return Err("postgres: negative field count".into());
                    }
                    let mut offset = 2usize;
                    let mut row: Vec<Option<String>> = Vec::with_capacity(num_fields as usize);
                    for _ in 0..num_fields {
                        if offset + 4 > payload.len() {
                            return Err("postgres: truncated DataRow".into());
                        }
                        let flen = i32::from_be_bytes([
                            payload[offset],
                            payload[offset + 1],
                            payload[offset + 2],
                            payload[offset + 3],
                        ]);
                        offset += 4;
                        if flen < 0 {
                            row.push(None);
                        } else {
                            let flen = flen as usize;
                            if offset + flen > payload.len() {
                                return Err("postgres: truncated DataRow field".into());
                            }
                            let value =
                                String::from_utf8_lossy(&payload[offset..offset + flen])
                                    .into_owned();
                            offset += flen;
                            row.push(Some(value));
                        }
                    }
                    rows.push(row);
                }
                b'E' => {
                    if pending_error.is_none() {
                        pending_error = Some(parse_error_message(&payload));
                    }
                    // Continue reading until 'Z' (ReadyForQuery), then report error.
                }
                b'Z' => {
                    break;
                }
                _ => {
                    // 'T' RowDescription, 'C' CommandComplete, 'N' NoticeResponse,
                    // 'S' ParameterStatus, 'I' EmptyQueryResponse, others: skip
                }
            }
        }

        if let Some(msg) = pending_error {
            return Err(msg.into());
        }
        Ok(rows)
    }

    fn close(&mut self) {
        if !self.closed {
            self.closed = true;
            let _ = send_message(&mut self.stream, b'X', &[]);
            let _ = self.stream.shutdown(Shutdown::Both);
        }
    }
}

impl Drop for PgClient {
    fn drop(&mut self) {
        self.close();
    }
}

// ---------- PostgreSQL connection pool (max worker count, lazy, blocking) ----------

struct PgPoolState {
    idle: Vec<PgClient>,
    created: usize,
}

struct PgPool {
    state: Mutex<PgPoolState>,
    available: Condvar,
}

impl PgPool {
    fn new() -> Self {
        Self {
            state: Mutex::new(PgPoolState {
                idle: Vec::new(),
                created: 0,
            }),
            available: Condvar::new(),
        }
    }

    fn checkout(&self) -> Result<PgClient> {
        {
            let mut state = self.state.lock().unwrap();
            loop {
                if let Some(client) = state.idle.pop() {
                    // A pooled client whose socket died while idle fails on
                    // first use and is discarded by the caller (see with_pg).
                    return Ok(client);
                }
                if state.created < connection_limit() {
                    state.created += 1;
                    break;
                }
                state = self.available.wait(state).unwrap();
            }
        }
        match PgClient::connect() {
            Ok(client) => Ok(client),
            Err(e) => {
                let mut state = self.state.lock().unwrap();
                state.created -= 1;
                drop(state);
                self.available.notify_one();
                Err(e)
            }
        }
    }

    fn checkin(&self, client: PgClient) {
        {
            let mut state = self.state.lock().unwrap();
            state.idle.push(client);
        }
        self.available.notify_one();
    }

    fn discard(&self, mut client: PgClient) {
        client.close();
        {
            let mut state = self.state.lock().unwrap();
            state.created -= 1;
        }
        self.available.notify_one();
    }
}

/// Run `f` on one pooled connection: check it back in on success, discard
/// it (and propagate the error) on failure.
fn with_pg<T>(pool: &PgPool, f: impl FnOnce(&mut PgClient) -> Result<T>) -> Result<T> {
    let mut client = pool.checkout()?;
    match f(&mut client) {
        Ok(v) => {
            pool.checkin(client);
            Ok(v)
        }
        Err(e) => {
            pool.discard(client);
            Err(e)
        }
    }
}

// ---------- Helpers ----------

fn parse_queries(query: Option<&str>) -> usize {
    let query = match query {
        Some(q) => q,
        None => return 1,
    };
    for pair in query.split('&') {
        if pair.is_empty() {
            continue;
        }
        let mut it = pair.splitn(2, '=');
        let key = it.next().unwrap_or("");
        if key == "queries" {
            let value = it.next().unwrap_or("");
            return match value.parse::<i64>() {
                Ok(v) if v < 1 => 1,
                Ok(v) if v > 500 => 500,
                Ok(v) => v as usize,
                Err(_) => 1,
            };
        }
    }
    1
}

fn parse_row_i64(row: &[Option<String>], idx: usize) -> Result<i64> {
    let cell = row
        .get(idx)
        .and_then(|c| c.as_deref())
        .ok_or("postgres: missing column")?;
    cell.parse::<i64>()
        .map_err(|e| -> BoxError { Box::new(e) })
}

fn world_json(id: i64, random_number: i64) -> String {
    format!("{{\"id\":{},\"randomNumber\":{}}}", id, random_number)
}

fn select_world(client: &mut PgClient, id: i64) -> Result<(i64, i64)> {
    let sql = format!("SELECT id, randomnumber FROM world WHERE id={}", id);
    client.send_queries(&[&sql])?;
    read_world(client)
}

fn read_world(client: &mut PgClient) -> Result<(i64, i64)> {
    let rows = client.read_result()?;
    let row = rows
        .first()
        .ok_or("postgres: world row not found")?;
    let rid = parse_row_i64(row, 0)?;
    let rn = parse_row_i64(row, 1)?;
    Ok((rid, rn))
}

fn send_worlds(client: &mut PgClient, ids: impl Iterator<Item = i64>) -> Result<()> {
    let queries: Vec<_> = ids.map(|id| format!("SELECT id, randomnumber FROM world WHERE id={}", id)).collect();
    client.send_queries(&queries.iter().map(String::as_str).collect::<Vec<_>>())
}

fn html_escape(input: &str) -> String {
    // Order matters: '&' first.
    input
        .replace('&', "&amp;")
        .replace('<', "&lt;")
        .replace('>', "&gt;")
        .replace('"', "&quot;")
        .replace('\'', "&#x27;")
}

// ---------- Routing ----------

fn route(
    path: &str,
    query: Option<&str>,
    rng: &mut Rng,
    pool: &PgPool,
) -> Result<(String, Vec<u8>)> {
    match path {
        "/db" => {
            let id = rng.range_1_10000();
            let (rid, rn) = with_pg(pool, |client| select_world(client, id))?;
            Ok((
                "application/json".to_string(),
                world_json(rid, rn).into_bytes(),
            ))
        }
        "/queries" => {
            let n = parse_queries(query);
            let mut ids: Vec<i64> = Vec::with_capacity(n);
            for _ in 0..n {
                ids.push(rng.range_1_10000());
            }
            let parts = with_pg(pool, |client| {
                let mut parts: Vec<String> = Vec::with_capacity(ids.len());
                send_worlds(client, ids.iter().copied())?;
                for _ in &ids {
                    let (rid, rn) = read_world(client)?;
                    parts.push(world_json(rid, rn));
                }
                Ok(parts)
            })?;
            let body = format!("[{}]", parts.join(","));
            Ok(("application/json".to_string(), body.into_bytes()))
        }
        "/fortunes" => {
            let rows = with_pg(pool, |client| {
                client.query("SELECT id, message FROM fortune")
            })?;

            let mut fortunes: Vec<(i64, String)> = Vec::with_capacity(rows.len() + 1);
            for row in &rows {
                let id = parse_row_i64(row, 0)?;
                let msg = row
                    .get(1)
                    .and_then(|c| c.as_deref())
                    .unwrap_or("")
                    .to_string();
                fortunes.push((id, msg));
            }
            fortunes.push((0, "Additional fortune added at request time.".to_string()));
            fortunes.sort_by(|a, b| a.1.cmp(&b.1));

            let mut body = String::new();
            body.push_str(
                "<!DOCTYPE html><html><head><title>Fortunes</title></head><body><table><tr><th>id</th><th>message</th></tr>",
            );
            for (id, msg) in &fortunes {
                body.push_str(&format!(
                    "<tr><td>{}</td><td>{}</td></tr>",
                    id,
                    html_escape(msg)
                ));
            }
            body.push_str("</table></body></html>");
            Ok((
                "text/html; charset=utf-8".to_string(),
                body.into_bytes(),
            ))
        }
        "/updates" => {
            let n = parse_queries(query);
            let mut jobs: Vec<(i64, i64)> = Vec::with_capacity(n); // (id, new_number)
            for _ in 0..n {
                jobs.push((rng.range_1_10000(), rng.range_1_10000()));
            }
            let parts = with_pg(pool, |client| {
                let mut parts: Vec<String> = Vec::with_capacity(jobs.len());
                send_worlds(client, jobs.iter().map(|job| job.0))?;
                let mut writes = Vec::with_capacity(jobs.len());
                for &(_, new_number) in &jobs {
                    let (rid, _old) = read_world(client)?;
                    let sql = format!(
                        "UPDATE world SET randomnumber={} WHERE id={}",
                        new_number, rid
                    );
                    writes.push(sql);
                    parts.push(world_json(rid, new_number));
                }
                client.send_queries(&writes.iter().map(String::as_str).collect::<Vec<_>>())?;
                for _ in writes { client.read_result()?; }
                Ok(parts)
            })?;
            let body = format!("[{}]", parts.join(","));
            Ok(("application/json".to_string(), body.into_bytes()))
        }
        _ => Err("not found".into()),
    }
}

// ---------- HTTP server ----------

fn listen_port() -> u16 {
    // Suite convention: argv[1] takes precedence over PORT env.
    if let Some(arg) = env::args().nth(1) {
        if let Ok(port) = arg.parse::<u16>() {
            return port;
        }
        // Present but invalid: fall through to PORT env / default.
    }
    env::var("PORT")
        .ok()
        .and_then(|v| v.parse::<u16>().ok())
        .unwrap_or(8080)
}

fn respond(
    stream: &mut TcpStream,
    code: u16,
    reason: &str,
    content_type: &str,
    body: &[u8],
    keep_alive: bool,
) -> std::io::Result<()> {
    let header = format!(
        "HTTP/1.1 {} {}\r\nContent-Length: {}\r\nContent-Type: {}\r\nConnection: {}\r\n\r\n",
        code,
        reason,
        body.len(),
        content_type,
        if keep_alive { "keep-alive" } else { "close" }
    );
    stream.write_all(header.as_bytes())?;
    stream.write_all(body)?;
    stream.flush()
}

fn handle_connection(mut stream: TcpStream, pool: Arc<PgPool>) {
    let _ = stream.set_nodelay(true);
    let _ = stream.set_read_timeout(Some(Duration::from_secs(30)));

    let read_half = match stream.try_clone() {
        Ok(s) => s,
        Err(_) => return,
    };
    let mut reader = BufReader::new(read_half);

    let mut request_line = String::new();
    let mut line = String::new();
    loop {
        request_line.clear();
        match reader.read_line(&mut request_line) {
            Ok(0) | Err(_) => return,
            Ok(_) => {}
        }
        let mut parts = request_line.split_whitespace();
        let (method, target, version) = match (parts.next(), parts.next(), parts.next()) {
            (Some(method), Some(target), Some(version)) => (method, target, version),
            _ => {
                let _ = respond(&mut stream, 400, "Bad Request", "text/plain", &[], false);
                return;
            }
        };
        let mut keep_alive = version == "HTTP/1.1";
        loop {
            line.clear();
            match reader.read_line(&mut line) {
                Ok(0) | Err(_) => return,
                Ok(_) if line == "\r\n" || line == "\n" => break,
                Ok(_) => {}
            }
            if let Some((name, value)) = line.split_once(':') {
                if name.eq_ignore_ascii_case("transfer-encoding")
                    || (name.eq_ignore_ascii_case("content-length") && value.trim() != "0")
                    || (name.eq_ignore_ascii_case("connection") && value.split(',')
                        .any(|token| token.trim().eq_ignore_ascii_case("close")))
                {
                    keep_alive = false;
                }
            }
        }
        let (path, query) = target.split_once('?')
            .map_or((target, None), |(path, query)| (path, Some(query)));
        let result = if method != "GET" || !matches!(path, "/db" | "/queries" | "/fortunes" | "/updates") {
            respond(&mut stream, 404, "Not Found", "text/plain", &[], keep_alive)
        } else {
            let mut rng = Rng::new();
            match route(path, query, &mut rng, &pool) {
                Ok((content_type, body)) => respond(&mut stream, 200, "OK", &content_type, &body, keep_alive),
                Err(e) => {
                    eprintln!("handler error for {}: {}", path, e);
                    respond(&mut stream, 500, "Internal Server Error", "text/plain", &[], keep_alive)
                }
            }
        };
        if result.is_err() || !keep_alive {
            return;
        }
    }
}

fn main() {
    let port = listen_port();
    let listener = match TcpListener::bind(("127.0.0.1", port)) {
        Ok(l) => l,
        Err(e) => {
            eprintln!("failed to bind 127.0.0.1:{}: {}", port, e);
            std::process::exit(1);
        }
    };
    eprintln!("listening on 127.0.0.1:{}", port);

    let pool = Arc::new(PgPool::new());
    for stream in listener.incoming() {
        match stream {
            Ok(s) => {
                let pool = Arc::clone(&pool);
                thread::spawn(move || {
                    handle_connection(s, pool);
                });
            }
            Err(e) => {
                eprintln!("accept error: {}", e);
            }
        }
    }
}
