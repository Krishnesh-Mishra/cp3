import { highlight } from 'fumadocs-core/highlight';
import { Comparison } from './home-comparison';
import { examples as libraryExamples } from './home-examples';
import { Library } from './home-explore';

// One HTTP loop per example. The benchmark varies the CP3 worker count.
const examples = [
  {
    id: 'cp3', label: 'CP3', lang: 'ts', file: 'server.cp3',
    code: `import { createServer } from "std/network";
import console from "std/console";

const app = createServer();

app.get("/plaintext", (req, res) => {
  res.text("Hello, World!");
});

app.listen(8080, () => {
  console.log("Listening on port 8080");
});`,
  },
  {
    id: 'rust', label: 'Rust', lang: 'rust', file: 'main.rs',
    code: `use axum::{routing::get, Router};
use tokio::net::TcpListener;

#[tokio::main(flavor = "current_thread")]
async fn main() {
    let app = Router::new()
        .route("/plaintext", get(|| async { "Hello, World!" }));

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
    runtime.GOMAXPROCS(1)
    app := gin.New()
    app.GET("/plaintext", func(c *gin.Context) {
        c.String(200, "Hello, World!")
    })
    app.Run("127.0.0.1:8080")
}`,
  },
  {
    id: 'js', label: 'Node.js', lang: 'js', file: 'server.mjs',
    code: `import express from "express";

const app = express();
app.get("/plaintext", (req, res) => {
  res.type("text/plain").send("Hello, World!");
});
app.listen(8080, "127.0.0.1");`,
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
