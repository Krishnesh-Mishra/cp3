import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { remark } from 'remark';
import gfm from 'remark-gfm';
import rehype from 'remark-rehype';
import { rehypeCode } from 'fumadocs-core/mdx-plugins/rehype-code';
import { visit } from 'unist-util-visit';
import Slugger from 'github-slugger';
import { docUrl } from '../lib/routes.mjs';

const git = (args, input) => execFileSync('git', args, {
  cwd: '../..', input, maxBuffer: 128 * 1024 * 1024,
});

// The 0.4 releases have version bumps but no tags in the original repository.
const refs = {
  'v0.4.0': 'a353ed9ca846d3c4810584c6e1318c53f423d447',
  'v0.4.1': '24d9bb371bfe1e805bcf274350ee281cace09041',
};
for (const tag of git(['tag', '--merged', 'HEAD']).toString().split('\n')) {
  if (/^v\d+\.\d+\.\d+$/.test(tag)) refs[tag] = tag;
}
const versions = Object.keys(refs).sort((a,b) => b.localeCompare(a, 'en', { numeric: true }));
if (!versions.includes('v0.1.0')) throw new Error('Fetch the full release history and tags before building docs');

const markdown = remark().use(gfm).use(rehype);
const highlight = remark().use(rehypeCode, { cache: new Map() });
const slug = file => '/' + file.replace(/\.mdx?$/, '').replace(/(^|\/)index$/, '');
const text = node => node.value ?? node.children?.map(text).join('') ?? '';
const repo = 'https://github.com/Krishnesh-Mishra/cp3/blob/';
const output = 'lib/generated';
mkdirSync(output, { recursive: true });

// Read the tagged blobs together. Never check out a release or execute historical MDX.
function snapshot(ref) {
  const files = git(['ls-tree', '-r', '--name-only', ref, 'docs/content', 'docs/site/components/benchmark-data.json'])
    .toString().split('\n').filter(f => /(?:\.mdx?|benchmark-data\.json)$/.test(f) && !f.includes('/releases/'));
  const data = git(['cat-file', '--batch'], files.map(f => ref + ':' + f + '\n').join(''));
  let offset = 0;
  const pages = new Map();
  let metrics = {};
  for (const file of files) {
    const end = data.indexOf(10, offset);
    const length = Number(data.toString('utf8', offset, end).split(' ')[2]);
    if (!Number.isInteger(length)) throw new Error('Missing blob ' + file);
    const body = data.toString('utf8', end + 1, end + 1 + length).replaceAll('\r\n','\n');
    offset = end + length + 2;
    if (file.endsWith('.json')) metrics = JSON.parse(body);
    else pages.set(file.slice('docs/content/'.length), body);
  }
  return { pages, metrics };
}

// Keep archived result values as tables, independent of today's chart data.
function label(key) {
  return key.replace(/([a-z])([A-Z])/g, '$1 $2').replace(/^./, c => c.toUpperCase())
    .replaceAll('Rss', 'RSS').replaceAll('Cp3', 'CP3').replace(/ Ms$/, ' (ms)');
}

function table(rows) {
  if (!rows?.length) return '';
  const keys = [...new Set(rows.flatMap(row => Object.keys(row)))];
  return ['|' + keys.map(label).join('|') + '|', '|' + keys.map(() => '---').join('|') + '|',
    ...rows.map(row => '|' + keys.map(k => String(row[k] ?? '').replaceAll('|','\\|')).join('|') + '|')].join('\n');
}

function benchmark(body, metrics) {
  return body.replace(/^import .* from ['"]@\/components\/.*$/gm, '')
    .replace(/^<BenchmarkReport scope="([^"]+)"\s*\/>/gm, (_, scope) => {
      const stats = metrics.reports?.[scope] ?? metrics.groups?.[scope] ?? metrics.categories?.[scope] ?? metrics.totals;
      if (!stats) return '';
      const scalar = Object.entries(stats).filter(([, value]) => !Array.isArray(value));
      const sections = [table(scalar.map(([key, value]) => ({ metric: label(key), value })))];
      for (const [key, rows] of Object.entries(stats)) {
        if (!Array.isArray(rows) || !rows.length) continue;
        const values = rows.map((row, i) => {
          if (typeof row !== 'object') return { rank: i + 1, count: row };
          const { url, ...fields } = row;
          if (url && fields.name) fields.name = '[' + fields.name + '](' + url + ')';
          return fields;
        });
        sections.push('### ' + label(key) + '\n\n' + table(values));
      }
      return sections.join('\n\n');
    })
    .replace(/^<(?:CaseResults|Industry(?:Detail)?Results) data=\{(\[.*\])\}.*\/>/gm,
      (_, rows) => table(JSON.parse(rows)))
    .replace(/^<IndustryMetricResults title=\{(".*?")\} metrics=\{(\[.*?\])\} rows=\{(\[.*\])\}.*\/>/gm,
      (_, title, metrics, rows) => '### ' + JSON.parse(title) + '\n\n' + table(JSON.parse(rows).map(row =>
        Object.fromEntries([['language',row.language], ...JSON.parse(metrics).map(m => [m.label,row.values[m.key]])]))));
}

function render(body, file, paths, revision) {
  const tree = markdown.runSync(markdown.parse(body));
  const ids = new Slugger();
  const headings = [];
  const contents = [];
  let heading;
  visit(tree, 'element', node => {
    if (/^h[1-6]$/.test(node.tagName)) {
      heading = node.properties.id = ids.slug(text(node));
      headings.push({ id: heading, content: text(node) });
    } else if (['p', 'pre', 'tr'].includes(node.tagName)) {
      const content = text(node).trim();
      if (content) contents.push({ heading, content });
    }
    const attr = node.tagName === 'a' ? 'href' : 'src';
    const url = node.properties[attr];
    if (!url || /^(?:https?:|mailto:|#)/i.test(url)) return;
    const [target, hash] = url.split('#');
    const resolved = target.startsWith('/') ? target.slice(1) : path.posix.join(path.posix.dirname(file),target);
    const local = slug(resolved).replace(/\/$/, '') || '/introduction';
    const route = paths.has(local) ? local : paths.has(local + '/00-overview') ? local + '/00-overview' : null;
    node.properties[attr] = (route || local.startsWith('/releases/')
      ? docUrl(route ?? local, 'VERSION') : repo + revision + '/' + path.posix.join('docs/content', resolved)) + (hash ? '#' + hash : '');
  });
  return { tree, structuredData: { headings, contents } };
}

// Chapter indexes precede their lessons, even when Git lists index.md last.
function openingPages(pages) {
  const language = pages.filter(page => page.path.startsWith('/language/'));
  const ordered = language.length ? language : pages.filter(page => !page.path.startsWith('/api-reference/'));
  return ordered.sort((a, b) => a.path.localeCompare(b.path, 'en', { numeric: true }))
    .slice(0, 15)
    .map(page => ({ ...page, summary: page.summary.slice(0, 240) }));
}

function previewPages() {
  const folder = '../content/language';
  return openingPages(readdirSync(folder, { recursive: true }).filter(file => /\.mdx?$/.test(file)).map(file => {
    const raw = readFileSync(path.join(folder, file), 'utf8').replaceAll('\r\n', '\n');
    const title = raw.match(/^title: (.+)$/m)?.[1].trim().replace(/^['"]|['"]$/g, '') ?? file;
    const body = raw.replace(/^---\n[\s\S]*?\n---\n/, '');
    const tree = markdown.parse(body);
    const summary = text(tree.children.find(node => node.type === 'paragraph') ?? {});
    return { path: slug('language/' + file.replaceAll('\\', '/')), title, summary };
  }));
}

const catalog = {};
const articles = {};
const cache = new Map();
const bodies = [];
const search = [];
const suggestions = { next: previewPages() };
for (const version of versions) {
  const revision = git(['rev-parse', refs[version] + '^{commit}']).toString().trim();
  const { pages, metrics } = snapshot(revision);
  const paths = new Set([...pages.keys()].map(slug));
  paths.add('/introduction');
  const titles = {};
  const content = {};
  const intro = pages.has('introduction.md') ? 'introduction.md' : pages.has('index.md') ? 'index.md' : '00-welcome/00-welcome.md';
  for (const [file, raw] of pages) {
    const key = file === 'index.md' ? '/introduction' : slug(file);
    const front = /^---\s*\n([\s\S]*?)\n---[ \t]*\n/.exec(raw);
    const title = front?.[1].match(/^title:[ \t]*(.+)$/m)?.[1].trim().replace(/^['"]|['"]$/g, '');
    titles[key] = String(title ?? key.split('/').pop());
    let body = raw.slice(front?.[0].length ?? 0);
    const heading = body.trimStart().split('\n')[0];
    if (heading === '# ' + titles[key]) body = body.trimStart().slice(heading.length);
    if (file.endsWith('.mdx')) body = benchmark(body, metrics);
    const { tree, structuredData } = render(body, file, paths, revision);
    // Share identical articles across tags. Source positions vary with frontmatter.
    const keyData = JSON.stringify(tree, (key, value) => key === 'position' ? undefined : value);
    if (!cache.has(keyData)) {
      cache.set(keyData, cache.size);
      bodies.push(JSON.stringify(await highlight.run(tree), (key, value) => key === 'position' ? undefined : value));
      search.push(structuredData);
    }
    content[key] = cache.get(keyData);
  }
  if (!titles['/introduction']) {
    titles['/introduction'] = titles[slug(intro)];
    content['/introduction'] = content[slug(intro)];
  }
  if (!titles['/introduction']) throw new Error('No introduction for ' + version);
  catalog[version] = { revision, titles };
  articles[version] = content;
  suggestions[version] = openingPages(Object.entries(titles)
    .filter(([key]) => !key.startsWith('/benchmarks/'))
    .map(([key, title]) => ({
      path: key, title, summary: search[content[key]].contents[0]?.content ?? '',
    })));
}
writeFileSync(output + '/catalog.json', JSON.stringify(catalog));
writeFileSync(output + '/articles.json', JSON.stringify({ articles, bodies }));
writeFileSync(output + '/search.json', JSON.stringify({ articles, search }));
writeFileSync(output + '/search-start.json', JSON.stringify(suggestions));
console.log('[docs]', versions.length, 'releases,', cache.size, 'distinct articles');
