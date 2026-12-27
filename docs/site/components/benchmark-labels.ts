// results.md language tokens are lowercase ids; display names are proper nouns
const LANG_LABELS: Record<string, string> = {
  cp3: 'CP3',
  cpp: 'C++',
  rust: 'Rust',
  go: 'Go',
  js: 'JS',
  'js-fastify': 'Fastify',
  java: 'Java',
  python: 'Python',
  goose: 'Goose',
  dotnet: '.NET',
  'cpp-drogon': 'C++ · Drogon',
  'rust-axum': 'Rust · Axum',
  'go-gin': 'Go · Gin',
  'js-express': 'JS · Express',
  rapidjson: 'RapidJSON',
  memtier: 'memtier',
  node: 'Node.js',
};

export const langLabel = (lang: string): string =>
  LANG_LABELS[lang] ?? (lang ? lang.charAt(0).toUpperCase() + lang.slice(1) : lang);
