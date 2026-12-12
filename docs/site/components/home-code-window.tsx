import { highlight } from 'fumadocs-core/highlight';
import { Comparison } from './home-comparison';
import { examples as libraryExamples } from './home-examples';
import { Library } from './home-explore';

// Keep the examples focused on one route. The linked benchmark also
// implements the root and fallback handlers and accepts a port argument.
const examples = [
  {
    id: 'cp3', label: 'CP3', lang: 'ts', file: 'server.cp3',
    code: `import { createServer } from "std/network";
import console from "std/console";
import os from "std/os";

const app = createServer({ threads: os.cpus() });

app.get("/healthz", (req, res) => {
  res.text("ok");
});

app.listen(8080, () => {
  console.log("Listening on port 8080");
});`,
  },
  {
    id: 'rust', label: 'Rust', lang: 'rust', file: 'main.rs',
    code: `use axum::{routing::get, Router};
use tokio::net::TcpListener;

#[tokio::main]
async fn main() {
    let app = Router::new()
        .route("/healthz", get(|| async { "ok" }));

    let socket = TcpListener::bind("127.0.0.1:8080")
        .await.unwrap();
    axum::serve(socket, app).await.unwrap();
}`,
  },
  {
    id: 'go', label: 'Go', lang: 'go', file: 'main.go',
    code: `package main
import (
    "runtime"
    "github.com/gin-gonic/gin"
)
func main() {
    runtime.GOMAXPROCS(runtime.NumCPU())
    app := gin.New()
    app.GET("/healthz", func(c *gin.Context) {
        c.String(200, "ok")
    })
    app.Run("127.0.0.1:8080")
}`,
  },
  {
    id: 'js', label: 'Node.js', lang: 'js', file: 'server.mjs',
    code: `import cluster from "node:cluster";
import os from "node:os";
import express from "express";

if (cluster.isPrimary) {
  for (const cpu of os.cpus()) cluster.fork();
} else {
  const app = express();
  app.get("/healthz", (req, res) => {
    res.type("text/plain").send("ok");
  });
  app.listen(8080, "127.0.0.1");
}`,
  },
];

function highlightExample(code: string, lang = 'ts') {
  return highlight(code, {
    lang,
    theme: {
      name: 'cp3-example',
      type: 'light',
      settings: [
        { settings: { foreground: 'var(--ink)', background: 'transparent' } },
        { scope: ['storage', 'keyword'], settings: { foreground: 'var(--accent)', fontStyle: 'bold' } },
        { scope: ['string', 'constant.numeric'], settings: { foreground: 'var(--literal)' } },
        { scope: ['entity.name.function', 'support.function'], settings: { foreground: 'var(--accent)' } },
      ],
    },
  });
}

export async function HomeCodeWindow() {
  const snippets = await Promise.all(examples.map(async ({ lang, ...example }) => ({
    ...example, highlighted: await highlightExample(example.code, lang),
  })));
  return <Comparison snippets={snippets} />;
}

export async function LibraryExamples() {
  const groups = await Promise.all(libraryExamples.map(async ({ group, items }) => ({
    group,
    items: await Promise.all(items.map(async item => ({
      ...item, highlighted: await highlightExample(item.code),
    }))),
  })));
  return <Library groups={groups} />;
}
