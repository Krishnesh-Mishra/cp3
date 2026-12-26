import { createHash } from 'node:crypto';
import { copyFileSync, mkdirSync, readFileSync, readdirSync, unlinkSync, writeFileSync } from 'node:fs';
import { gzipSync } from 'node:zlib';

const base = process.env.CP3_BASE_PATH ?? '/cp3';
const assets = new Set();
const layouts = new Map();

function store(text) {
  const key = createHash('sha256').update(text).digest('hex').slice(0, 24);
  if (!assets.has(key)) {
    writeFileSync('out/pages/' + key + '.bin', gzipSync(text));
    assets.add(key);
  }
  return key;
}

// Keep the article readable and linkable without JS. Hydration restores the
// original markup, including syntax highlighting and interactive controls.
function article(main) {
  return main.replace(/<svg\b[\s\S]*?<\/svg>/g, '')
    .replace(/<\/?(?:div|span|button|figure|figcaption)\b[^>]*>/g, '')
    .replace(/<[^>]+>/g, tag => tag.replace(/ (?:class|style|tabindex|aria-[\w-]+|data-[\w-]+)="[^"]*"/g, ''));
}

// The page segment and full route usually contain the same React records.
// Encode long matches as [offset, length] in UTF-16 units, keeping everything
// else verbatim. Verify reconstruction before discarding the original files.
function references(source, text) {
  const parts = [];
  let start = 0;
  for (let i = 0; i + 48 <= text.length;) {
    const offset = source.indexOf(text.slice(i, i + 48));
    if (offset === -1) {
      i += 32;
      continue;
    }
    let length = 48;
    while (i + length < text.length && text[i + length] === source[offset + length]) length++;
    if (i > start) parts.push(text.slice(start, i));
    parts.push([offset, length]);
    start = i += length;
  }
  parts.push(text.slice(start));
  return parts;
}

function packRoute(dir, names) {
  const file = 'out/' + dir + 'index.html';
  const html = readFileSync(file, 'utf8');
  const main = html.match(/<main [\s\S]*?<\/main>/)?.[0];
  const start = html.indexOf(main);
  const end = html.indexOf('<script>(self.__next_f');
  if (!main || start < 0 || end < start) throw Error('Unexpected Next markup in ' + file);
  const shell = html.slice(0, start) + '<!--article-->' + html.slice(start + main.length, end);
  const segments = {};
  for (const name of names) {
    const key = name.slice(dir.length).replaceAll('/', '.');
    segments[key] = readFileSync('out/' + name, 'utf8');
  }
  const full = segments['index.txt'];
  const flight = [...html.matchAll(/self\.__next_f\.push\((\[1,.*?\])\)<\/script>/g)]
    .map(match => JSON.parse(match[1])[1]).join('');
  if (!full || full !== flight || full !== segments['__next._full.txt']) {
    throw Error('Unexpected Next route data in ' + file);
  }
  delete segments['index.txt'];
  delete segments['__next._full.txt'];

  // Identical snapshots can share an asset, including their versioned links.
  // Substitute before computing offsets, and expand after decoding references.
  const version = dir.split('/')[0];
  const token = '@DOC_VERSION@';
  function template(text) {
    if (text.includes(token)) throw Error(file);
    if (version !== 'latest' && !/^v\d/.test(version)) return text;
    return text.replaceAll(base + '/' + version + '/', base + '/' + token + '/')
      .replaceAll('"' + version + '"', '"' + token + '"')
      .replaceAll('"' + version + '/', '"' + token + '/')
      .replaceAll('>' + version + '<', '>' + token + '<')
      .replaceAll('Documentation version ' + version, 'Documentation version ' + token);
  }
  const index = template(full);
  const parts = {};
  for (const [key, value] of Object.entries(segments)) {
    const text = template(value);
    parts[key] = references(index, text);
    const result = parts[key].map(p => typeof p === 'string' ? p : index.slice(p[0], p[0] + p[1])).join('');
    if (result !== text) throw Error('Invalid segment in ' + file);
  }
  // Share the header, scripts and sidebar across a whole section. Only the
  // current selection, table of contents and metadata vary on most pages.
  const section = dir.split('/').slice(0, 2).join('/');
  if (!layouts.has(section)) layouts.set(section, shell);
  const layout = layouts.get(section);
  const keys = [
    store(layout),
    store(JSON.stringify(references(layout, shell))),
    store(JSON.stringify({ main: template(main), index, parts })),
  ];
  const head = html.slice(0, html.indexOf('</head>')).replace(/<script [^>]*><\/script>/g, '')
    .replace(/<link rel="preload"[^>]*>/g, '');
  const loader = '<script defer src="' + base + '/reader.js" data-page="' + keys.join(',') + '"></script>';
  writeFileSync(file, head + loader + '</head><body><div class="prose mx-auto p-6">' + article(main) + '</div></body></html>');
  for (const name of names) unlinkSync('out/' + name);
  return keys;
}

export function pack() {
  mkdirSync('out/pages', { recursive: true });
  copyFileSync('scripts/reader.js', 'out/reader.js');
  const pages = {};
  const routes = new Map();
  for (const file of readdirSync('out', { recursive: true })) {
    const name = file.replaceAll('\\', '/');
    if (/^api\/(search|archive-search\/[^/]+)$/.test(name)) {
      const index = JSON.parse(readFileSync('out/' + name, 'utf8'));
      if (index.type !== 'advanced') throw Error(name);
      const data = { language: index.language, documents: Object.values(index.docs.docs) };
      writeFileSync('out/' + name + '.bin', gzipSync(JSON.stringify(data)));
      unlinkSync('out/' + name);
      continue;
    }
    const match = /^((?:latest|next|v\d+\.\d+\.\d+|releases)\/.+\/)(?:index|__next\..+)\.txt$/.exec(name);
    if (!match) continue;
    if (!routes.has(match[1])) routes.set(match[1], []);
    routes.get(match[1]).push(name);
  }
  for (const [dir, names] of routes) pages[dir] = packRoute(dir, names);
  if (!pages['latest/docs/introduction/']) throw Error('Missing Next export segments');
  writeFileSync('out/pages/map.json', JSON.stringify(pages));
  // The homepage and error pages keep their own Next runtime.
  for (const page of ['index.html', '404.html', '404/index.html', '_not-found/index.html']) {
    const file = 'out/' + page;
    const html = readFileSync(file, 'utf8');
    writeFileSync(file, html.replace('<head>', '<head><script src="' + base + '/reader.js"></script>'));
  }
  console.log('[docs]', routes.size, 'pages packed into', assets.size, 'shared assets');
}
