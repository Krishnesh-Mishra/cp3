// Generates public/llms.txt: an llmstxt.org-style index of every Markdown
// page in docs/content/, for AI coding agents. Runs at `npm run build` and
// at `npm run dev` startup, like generate-benchmarks.mjs. Only writes when
// the content changed, so unrelated edits do not dirty the tree.
//
// The rules header below mirrors the one served by `cp3 docs` from inside
// the compiler (src/cli/src/commands/docs/docs.cpp, buildLlmsTxt). Keep the
// two in sync. Per-page links point at the raw Markdown sources on GitHub
// (branch follows the release branch the docs workflow builds from), so an
// agent fetches clean Markdown instead of styled HTML. For the docs of the
// exact installed compiler version, offline, agents should prefer the
// localhost copy served by `cp3 docs`.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const siteDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const contentDir = path.resolve(siteDir, '..', 'content');
const outFile = path.join(siteDir, 'public', 'llms.txt');
const RAW_BASE = 'https://raw.githubusercontent.com/Krishnesh-Mishra/cp3/master/docs/content';
const SITE_BASE = 'https://krishnesh-mishra.github.io/cp3';

const GROUP_ORDER = [
  'Getting started',
  'For AI agents',
  'Coming from JavaScript / TypeScript',
  'Language guide',
  'Standard library',
  'API reference',
  'Package management',
  'CLI and compiler',
  'Internal engineering',
  'Release notes',
  'Benchmarks',
];

const GROUP_LABELS = {
  '': 'Getting started',
  'for-js-developers': 'Coming from JavaScript / TypeScript',
  language: 'Language guide',
  'standard-library': 'Standard library',
  'api-reference': 'API reference',
  'package-management': 'Package management',
  'cli-and-compiler': 'CLI and compiler',
  'internal-engineering': 'Internal engineering',
  releases: 'Release notes',
  benchmarks: 'Benchmarks',
};

function groupLabel(rel) {
  const top = rel.includes('/') ? rel.split('/')[0] : '';
  const label = GROUP_LABELS[top] ?? top.replace(/-/g, ' ').replace(/^./, (c) => c.toUpperCase());
  // The For AI Agents page gets its own section ahead of the migration guide.
  return rel === 'ai-agents.md' ? 'For AI agents' : label;
}

function pageTitle(text, rel) {
  const match = text.match(/^---\r?\n([\s\S]*?)\r?\n---/);
  if (match) {
    const titleLine = match[1].split(/\r?\n/).find((l) => /^title:/.test(l));
    if (titleLine) {
      const raw = titleLine.slice('title:'.length).trim().replace(/^["']|["']$/g, '');
      if (raw) return raw;
    }
  }
  return rel.replace(/\.md$/, '').split('/').pop().replace(/^\d+-/, '').replace(/-/g, ' ');
}

function listMarkdown(dir) {
  const out = [];
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) out.push(...listMarkdown(full));
    else if (entry.isFile() && entry.name.endsWith('.md')) out.push(full);
  }
  return out.sort();
}

const HEADER = `# CP3

> CP3 compiles TypeScript-shaped \`.cp3\` source ahead of time to a native executable through C++. There is no JavaScript runtime and no npm: \`std/*\` is the standard library. This website index always describes the latest release; for the docs of an installed compiler version, offline, run \`cp3 docs\` and point the agent at the \`/llms.txt\` address it prints.

Read this file first, then fetch only the linked pages your task needs. Do not guess CP3 from TypeScript knowledge: it looks like TypeScript but differs in the rules below. Verify every change with \`cp3 check <file>\` before \`cp3 run\` or \`cp3 build\`.

Rules that trip agents up:

- Types: no \`any\`, no \`unknown\`, and \`void\` is not a valid return annotation (write \`: undefined\`).
- Numbers: native widths everywhere - integer literals start at \`i32\` and widen (\`i64\`, \`u64\`, \`i128\`, \`u128\`), fractions are \`f64\`, lengths are \`usize\`. No implicit numeric conversions; parse text with \`parseTo<T>(value)\`. Integer overflow traps.
- Conditions must be \`boolean\` (\`if (x > 0)\`, never \`if (x)\`). An out-of-range array index throws at runtime.
- Plain objects/classes have a fixed shape: no dynamic keys, no \`for...in\`, no \`delete\` - use \`Map<K, V>\` from \`std/collections\` for runtime-keyed data.
- Imports are \`std/...\` modules or relative local modules only; npm and Node packages do not import into CP3.
- Workflow: \`cp3 init\` scaffolds a project, \`cp3 check\` type-checks without building, \`cp3 run\` builds and runs, \`cp3 build\` produces the executable under \`.cp3/out/\`.
- Fix the first diagnostic first; \`CPxxxx\` codes are stable, so search these docs by code or topic instead of guessing a fix.

Human documentation: ${SITE_BASE}/
`;

export function generateLlms() {
  const groups = new Map();
  for (const file of listMarkdown(contentDir)) {
    const rel = path.relative(contentDir, file).split(path.sep).join('/');
    const label = groupLabel(rel);
    if (!groups.has(label)) groups.set(label, []);
    groups.get(label).push({ rel, title: pageTitle(fs.readFileSync(file, 'utf8'), rel) });
  }
  const ordered = [...groups.keys()].sort((a, b) => {
    const ia = GROUP_ORDER.indexOf(a);
    const ib = GROUP_ORDER.indexOf(b);
    if (ia !== -1 || ib !== -1) return (ia === -1 ? 99 : ia) - (ib === -1 ? 99 : ib);
    return a.localeCompare(b);
  });

  let content = HEADER;
  for (const label of ordered) {
    content += `\n## ${label}\n\n`;
    for (const page of groups.get(label)) {
      content += `- [${page.title}](${RAW_BASE}/${page.rel})\n`;
    }
  }

  const existing = fs.existsSync(outFile) ? fs.readFileSync(outFile, 'utf8') : null;
  if (existing === content) return { pages: 0, written: false };
  const pages = [...groups.values()].reduce((n, list) => n + list.length, 0);
  fs.mkdirSync(path.dirname(outFile), { recursive: true });
  const tmp = `${outFile}.tmp-${process.pid}`;
  fs.writeFileSync(tmp, content, 'utf8');
  fs.renameSync(tmp, outFile);
  return { pages, written: true };
}

const isMain = process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url);
if (isMain) {
  const stats = generateLlms();
  console.log(`[llms] generated: ${stats.pages} pages -> public/llms.txt (written: ${stats.written})`);
}
