import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import path from 'node:path';
import { remark } from 'remark';
import gfm from 'remark-gfm';
import rehype from 'remark-rehype';
import { toHtml } from 'hast-util-to-html';
import { createHighlighter } from 'shiki';
import { SKIP, visit } from 'unist-util-visit';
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

// Tokenize once per distinct fence, even when several releases share it.
// Keep default tokens as text so each exported page only repeats colored spans.
const themes = { light: 'github-light', dark: 'github-dark' };
const highlighter = await createHighlighter({
  themes: Object.values(themes),
  langs: ['typescript', 'shellscript', 'json', 'markdown', 'c', 'cpp', 'powershell', 'python'],
});
const languages = new Set(highlighter.getLoadedLanguages());
const defaultLight = highlighter.getTheme(themes.light).fg.toUpperCase();
const defaultDark = highlighter.getTheme(themes.dark).fg.toUpperCase();
const fences = new Map();

function codeBlock(pre) {
  const code = pre.children[0];
  const lang = code.properties.className?.[0]?.replace(/^language-/, '');
  const source = text(code);
  const key = lang + '\n' + source;
  if (fences.has(key)) return fences.get(key);

  if (languages.has(lang)) {
    const { tokens } = highlighter.codeToTokens(source, { lang, themes });
    const children = [];
    for (const [i, line] of tokens.entries()) {
      if (i) children.push({ type: 'text', value: '\n' });
      for (const { content, htmlStyle } of line) {
        const item = { type: 'text', value: content };
        const light = htmlStyle.color;
        const dark = htmlStyle['--shiki-dark'];
        if (!content.trim() || (light === defaultLight && dark === defaultDark)) {
          children.push(item);
        } else {
          children.push({
            type: 'element', tagName: 'span',
            properties: { style: `--l:${light};--d:${dark}` }, children: [item],
          });
        }
      }
    }
    code.children = children;
    if (text(code) !== source) throw new Error('Highlighting changed the source of a ' + lang + ' block');
  }

  pre.properties.tabIndex = 0;
  const figure = {
    type: 'element', tagName: 'figure', properties: { className: ['archive-code', 'not-prose'], dir: 'ltr' },
    children: [pre],
  };
  fences.set(key, figure);
  return figure;
}

function render(body, file, paths, revision) {
  const tree = markdown.runSync(markdown.parse(body));
  const ids = new Slugger();
  visit(tree, 'element', (node, index, parent) => {
    if (node.tagName === 'pre' && node.children[0]?.tagName === 'code') {
      parent.children[index] = codeBlock(node);
      return SKIP;
    }
    if (/^h[1-6]$/.test(node.tagName)) node.properties.id = ids.slug(text(node));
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
  visit(tree, { type: 'element', tagName: 'table' }, (node, index, parent) => {
    parent.children[index] = {
      type: 'element', tagName: 'div', properties: { className: ['docs-table'], tabIndex: 0 },
      children: [node],
    };
    return SKIP;
  });
  return toHtml(tree);
}

const catalog = {};
const articles = {};
const cache = new Map();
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
    const html = render(body, file, paths, revision);
    if (!cache.has(html)) cache.set(html, cache.size);
    content[key] = cache.get(html);
  }
  if (!titles['/introduction']) {
    titles['/introduction'] = titles[slug(intro)];
    content['/introduction'] = content[slug(intro)];
  }
  if (!titles['/introduction']) throw new Error('No introduction for ' + version);
  catalog[version] = { revision, titles };
  articles[version] = content;
}
highlighter.dispose();
writeFileSync(output + '/catalog.json', JSON.stringify(catalog));
writeFileSync(output + '/articles.json', JSON.stringify({ articles, bodies: [...cache.keys()] }));
console.log('[docs]', versions.length, 'releases,', cache.size, 'distinct articles');
