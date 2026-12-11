'use client';

import { useState } from 'react';
import benchData from './benchmark-data.json';

// One identical multi-core HTTP service (benchmarks/custom/network/
// health-server-multi) shown in four languages, with the latest recorded
// terminal output. Snippets are trimmed excerpts of the case entries.

const SNIPPETS: Record<string, { label: string; file: string; lines: string[] }> = {
  cp3: {
    label: 'CP3',
    file: 'cp3/src/index.cp3',
    lines: [
      'import { createServer } from "std/network";',
      'import console from "std/console";',
      'import os from "std/os";',
      '',
      'let port: u16 = 8080;',
      'const LOOPS: usize = os.cpus();',
      'const threads: u8 = parseTo<u8>(LOOPS > 64 ? 64 : LOOPS);',
      'const app = createServer({ threads: threads });',
      '',
      'app.get("/healthz", (req, res) => {',
      '  res.text("ok");',
      '});',
      '',
      'app.get("/", (req, res) => {',
      '  res.text("health-server ok");',
      '});',
      '',
      'app.use((req, res, next) => {',
      '  res.status(404).text("not found");',
      '});',
      '',
      'app.listen(port, () => {',
      '  console.log(`listening on 127.0.0.1:${port} (${threads} loops)`);',
      '});',
    ],
  },
  go: {
    label: 'Go',
    file: 'go/main.go',
    lines: [
      'package main',
      '',
      'import (',
      '\t"fmt"',
      '\t"net/http"',
      '\t"os"',
      '\t"runtime"',
      '\t"strconv"',
      '',
      '\t"github.com/gin-gonic/gin"',
      ')',
      '',
      'func main() {',
      '\tport := 8080',
      '\tif len(os.Args) > 1 {',
      '\t\tif parsed, err := strconv.Atoi(os.Args[1]); err == nil {',
      '\t\t\tport = parsed',
      '\t\t}',
      '\t}',
      '\truntime.GOMAXPROCS(runtime.NumCPU())',
      '',
      '\tgin.SetMode(gin.ReleaseMode)',
      '\trouter := gin.New()',
      '\trouter.GET("/healthz", func(c *gin.Context) {',
      '\t\tc.Data(http.StatusOK, "text/plain", []byte("ok"))',
      '\t})',
      '\trouter.GET("/", func(c *gin.Context) {',
      '\t\tc.Data(http.StatusOK, "text/plain", []byte("health-server ok"))',
      '\t})',
      '\trouter.NoRoute(func(c *gin.Context) {',
      '\t\tc.Data(http.StatusNotFound, "text/plain", []byte("not found"))',
      '\t})',
      '',
      '\taddress := fmt.Sprintf("127.0.0.1:%d", port)',
      '\trouter.Run(address)',
      '}',
    ],
  },
  js: {
    label: 'JavaScript',
    file: 'js/express/server.mjs',
    lines: [
      'import cluster from "node:cluster";',
      'import os from "node:os";',
      'import express from "express";',
      '',
      'const port = Number(process.argv[2] ?? 8080);',
      '',
      'if (cluster.isPrimary) {',
      '  const workers = Math.max(1, os.cpus().length);',
      '  for (let i = 0; i < workers; i++) cluster.fork();',
      '} else {',
      '  const app = express();',
      '',
      '  app.get("/healthz", (req, res) => {',
      '    res.type("text/plain").send("ok");',
      '  });',
      '',
      '  app.get("/", (req, res) => {',
      '    res.type("text/plain").send("health-server ok");',
      '  });',
      '',
      '  app.use((req, res) => {',
      '    res.status(404).type("text/plain").send("not found");',
      '  });',
      '',
      '  app.listen(port, "127.0.0.1");',
      '}',
    ],
  },
  rust: {
    label: 'Rust',
    file: 'rust/main.rs',
    lines: [
      'use axum::{',
      '    http::StatusCode,',
      '    response::IntoResponse,',
      '    routing::get,',
      '    Router,',
      '};',
      '',
      'async fn healthz() -> &\'static str {',
      '    "ok"',
      '}',
      '',
      'async fn root() -> &\'static str {',
      '    "health-server ok"',
      '}',
      '',
      'async fn not_found() -> impl IntoResponse {',
      '    (StatusCode::NOT_FOUND, "not found")',
      '}',
      '',
      '#[tokio::main]',
      'async fn main() {',
      '    let port: u16 = std::env::args()',
      '        .nth(1)',
      '        .and_then(|value| value.parse().ok())',
      '        .unwrap_or(8080);',
      '',
      '    let app = Router::new()',
      '        .route("/healthz", get(healthz))',
      '        .route("/", get(root))',
      '        .fallback(not_found);',
      '',
      '    let address = format!("127.0.0.1:{port}");',
      '    let listener = tokio::net::TcpListener::bind(&address)',
      '        .await',
      '        .expect("bind failed");',
      '    axum::serve(listener, app).await.expect("server failed");',
      '}',
    ],
  },
};

interface FeaturedRow {
  lang: string;
  reqPerSec: number;
  rss: number | null;
}

const featured = (benchData as { featured?: { rows?: FeaturedRow[] } }).featured;

export function HomeCodeWindow() {
  const [active, setActive] = useState('cp3');
  const snippet = SNIPPETS[active];
  return (
    <div className="w-full min-w-0 overflow-hidden rounded-2xl border border-fd-border bg-fd-card shadow-[0_24px_60px_-24px_rgba(0,0,0,0.45)]">
      <div className="flex flex-wrap items-center gap-2 border-b border-fd-border px-4 py-2.5">
        <span className="flex gap-2">
          <span className="size-2.5 rounded-full bg-red-400" />
          <span className="size-2.5 rounded-full bg-yellow-400" />
          <span className="size-2.5 rounded-full bg-green-400" />
        </span>
        <span className="ml-1 font-mono text-xs text-fd-muted-foreground">{snippet.file}</span>
        <span className="ml-auto flex gap-1" role="tablist" aria-label="Language">
          {Object.entries(SNIPPETS).map(([id, s]) => (
            <button
              key={id}
              type="button"
              role="tab"
              aria-selected={active === id}
              onClick={() => setActive(id)}
              className={
                active === id
                  ? 'rounded-md bg-fd-accent px-2.5 py-1 text-xs font-semibold text-fd-accent-foreground transition-colors duration-150'
                  : 'rounded-md px-2.5 py-1 text-xs font-medium text-fd-muted-foreground transition-colors duration-150 hover:text-fd-foreground'
              }
            >
              {s.label}
            </button>
          ))}
        </span>
      </div>
      <pre className="overflow-x-auto px-5 py-4 font-mono text-[12.5px] leading-6 text-fd-foreground [tab-size:4]">
        {snippet.lines.map((line, i) => (
          <div key={i}>{line || ' '}</div>
        ))}
      </pre>
      {featured?.rows?.length ? (
        <div className="border-t border-fd-border bg-fd-accent/30 px-5 py-4">
          <div className="mb-2 font-mono text-xs text-fd-muted-foreground">
            $ health-server-multi — latest recorded run (requests/second · RAM)
          </div>
          <pre className="overflow-x-auto font-mono text-xs leading-5 text-fd-foreground">
            {featured.rows
              .map(
                (r) =>
                  `${r.lang.padEnd(11)} ${r.reqPerSec.toLocaleString('en-US').padStart(7)} req/s   ${
                    r.rss == null ? '—' : `${r.rss} MiB`
                  }`,
              )
              .join('\n')}
          </pre>
        </div>
      ) : null}
    </div>
  );
}
