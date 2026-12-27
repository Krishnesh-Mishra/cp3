// TechEmpower FrameworkBenchmarks — Postgres — Rust (std only, zero external crates)
//
// Routes (all GET, bind 127.0.0.1):
//   GET /cached-queries?queries=N -> 200 application/json array of N world objects;
//                             each randomNumber is read from Redis (key
//                             "world:<id>") when cached, falling back to
//                             PostgreSQL on a miss (and then populating the
//                             cache); Redis errors are misses. Anything else -> 404.
//
// Pooling: PostgreSQL connections are pooled (Arc<Mutex<...>> + Condvar,
// max worker count, created lazily; one checkout per DB-backed HTTP request, returned
// after use, discarded on error, blocking when exhausted). Redis reuses up to the worker count.
//
// Env:
//   PORT=8080 (default 8080; argv[1], when present and valid, takes precedence over PORT)
//   CP3_PG_HOST=127.0.0.1 (default)
//   CP3_PG_PORT=5432 (default)
//   CP3_PG_DB=helloworld (default)
//   CP3_PG_USER=postgres (default)
//   CP3_PG_PASSWORD=postgres (default)
//   CP3_REDIS_HOST=127.0.0.1 (default)
//   CP3_REDIS_PORT=6379 (default)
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
//   Redis is reached with a minimal inline-command RESP client (GET/SET).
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
        let mut body = sql.as_bytes().to_vec();
        body.push(0);
        send_message(&mut self.stream, b'Q', &body)?;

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
                    // first use and is discarded by the caller.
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

// ---------- Minimal Redis client (inline commands, exclusive checkout) -------
//
// Just enough RESP over TcpStream for /cached-queries:
//   GET world:<id>     -> "$<len>\r\n<data>\r\n" or "$-1\r\n" (nil)
//   SET world:<id> <n> -> "+OK\r\n" (simple string)
// All failures set `broken` and behave as a cache miss (never propagate).

struct RedisClient {
    stream: TcpStream,
    buffer: Vec<u8>,
    broken: bool,
}

impl RedisClient {
    fn connect() -> Option<Self> {
        let host = env_or("CP3_REDIS_HOST", "127.0.0.1");
        let port: u16 = env_or("CP3_REDIS_PORT", "6379")
            .parse()
            .unwrap_or(6379);
        let stream = TcpStream::connect((host.as_str(), port)).ok()?;
        let _ = stream.set_nodelay(true);
        let _ = stream.set_read_timeout(Some(Duration::from_secs(5)));
        let _ = stream.set_write_timeout(Some(Duration::from_secs(5)));
        Some(Self {
            stream,
            buffer: Vec::new(),
            broken: false,
        })
    }

    fn fill(&mut self) -> bool {
        let mut buf = [0u8; 4096];
        match self.stream.read(&mut buf) {
            Ok(0) => false,
            Ok(n) => {
                self.buffer.extend_from_slice(&buf[..n]);
                true
            }
            Err(_) => false,
        }
    }

    fn read_line(&mut self) -> Option<Vec<u8>> {
        loop {
            if let Some(pos) = self.buffer.windows(2).position(|w| w == b"\r\n") {
                let line: Vec<u8> = self.buffer.drain(..pos).collect();
                self.buffer.drain(..2);
                return Some(line);
            }
            if !self.fill() {
                self.broken = true;
                return None;
            }
        }
    }

    fn read_exact_resp(&mut self, n: usize) -> Option<Vec<u8>> {
        while self.buffer.len() < n {
            if !self.fill() {
                self.broken = true;
                return None;
            }
        }
        Some(self.buffer.drain(..n).collect())
    }

    /// Cached integer for `key`, or None on miss/nil/error.
    fn get(&mut self, key: &str) -> Option<i64> {
        if self.broken {
            return None;
        }
        if self
            .stream
            .write_all(format!("GET {}\r\n", key).as_bytes())
            .is_err()
        {
            self.broken = true;
            return None;
        }
        let _ = self.stream.flush();
        let line = self.read_line()?;
        if line == b"$-1" {
            return None;
        }
        if line.first() != Some(&b'$') {
            self.broken = true;
            return None;
        }
        let len_str = String::from_utf8_lossy(&line[1..]).into_owned();
        let len: usize = match len_str.parse() {
            Ok(v) => v,
            Err(_) => {
                self.broken = true;
                return None;
            }
        };
        let data = self.read_exact_resp(len + 2)?;
        let text = String::from_utf8_lossy(&data[..len]).into_owned();
        match text.parse::<i64>() {
            Ok(v) => Some(v),
            Err(_) => None,
        }
    }

    fn set(&mut self, key: &str, value: i64) {
        if self.broken {
            return;
        }
        if self
            .stream
            .write_all(format!("SET {} {}\r\n", key, value).as_bytes())
            .is_err()
        {
            self.broken = true;
            return;
        }
        let _ = self.stream.flush();
        // Consume the "+OK" reply line; contents/error are non-fatal.
        let _ = self.read_line();
    }

    fn close(&mut self) {
        if !self.broken {
            self.broken = true;
            let _ = self.stream.shutdown(Shutdown::Both);
        }
    }
}

impl Drop for RedisClient {
    fn drop(&mut self) {
        self.close();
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

// ---------- Routing ----------

fn route(
    path: &str,
    query: Option<&str>,
    rng: &mut Rng,
    pool: &PgPool,
) -> Result<(String, Vec<u8>)> {
    match path {
        "/cached-queries" => {
            let n = parse_queries(query);
            let mut ids: Vec<i64> = Vec::with_capacity(n);
            for _ in 0..n {
                ids.push(rng.range_1_10000());
            }
            let mut client = match pool.checkout() {
                Ok(c) => c,
                Err(e) => return Err(e),
            };
            static IDLE: std::sync::Mutex<Vec<RedisClient>> = std::sync::Mutex::new(Vec::new());
            let mut redis = IDLE.lock().unwrap().pop();
            if redis.is_none() {
                redis = RedisClient::connect();
            }
            let mut parts: Vec<String> = Vec::with_capacity(n);
            let mut failure: Option<BoxError> = None;
            for &id in &ids {
                let mut random_number: Option<i64> = None;
                if let Some(r) = redis.as_mut() {
                    random_number = r.get(&format!("world:{}", id));
                    if r.broken {
                        redis = None;
                    }
                }
                if random_number.is_none() {
                    let sql = format!("SELECT randomnumber FROM world WHERE id={}", id);
                    match client.query(&sql) {
                        Ok(rows) => {
                            let row = match rows.first() {
                                Some(r) => r,
                                None => {
                                    failure = Some("postgres: world row not found".into());
                                    break;
                                }
                            };
                            match parse_row_i64(row, 0) {
                                Ok(v) => random_number = Some(v),
                                Err(e) => {
                                    failure = Some(e);
                                    break;
                                }
                            }
                        }
                        Err(e) => {
                            failure = Some(e);
                            break;
                        }
                    }
                    if let Some(rn) = random_number {
                        if let Some(r) = redis.as_mut() {
                            r.set(&format!("world:{}", id), rn);
                            if r.broken {
                                redis = None;
                            }
                        }
                    }
                }
                parts.push(world_json(id, random_number.unwrap()));
            }
            if let Some(client) = redis {
                let mut idle = IDLE.lock().unwrap();
                if idle.len() < connection_limit() {
                    idle.push(client);
                }
            }
            match failure {
                None => {
                    pool.checkin(client);
                    let body = format!("[{}]", parts.join(","));
                    Ok(("application/json".to_string(), body.into_bytes()))
                }
                Some(e) => {
                    pool.discard(client);
                    Err(e)
                }
            }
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
        let result = if method != "GET" || !matches!(path, "/cached-queries") {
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
