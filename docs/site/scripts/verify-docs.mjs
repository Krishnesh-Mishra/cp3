// Run from docs/site after npm run build. Inspect actual exported links so
// a development server can't mask a missing page on GitHub Pages.
import assert from 'node:assert/strict';
import { readdirSync, readFileSync } from 'node:fs';
import { docUrl, parseRoute } from '../lib/routes.mjs';
import { introduction } from './introduction.mjs';

const base = (process.env.CP3_BASE_PATH ?? '/cp3') + '/';
const read = file => readFileSync(file, 'utf8');
const files = new Set(readdirSync('out', { recursive: true }).map(f => f.replaceAll('\\', '/')));
const catalog = JSON.parse(read('lib/generated/catalog.json'));
const latest = JSON.parse(read('lib/generated/latest.json'));

assert.equal(read('../content/introduction.md').replaceAll('\r\n', '\n'), introduction(read('../../README.md')));
assert.equal(docUrl('/releases/00-overview'), '/releases/00-overview');
assert.equal(docUrl('/language/04-numbers/index.md#range'), '/latest/docs/language/04-numbers#range');
assert.equal(docUrl('/benchmarks/overview'), '/latest/benchmarks/overview');
assert.equal(docUrl('/api-reference/00-overview', 'v1.12.3'), '/v1.12.3/api-reference/00-overview');

for (const version of ['latest', ...Object.keys(catalog)]) {
  const paths = version === 'latest' ? latest : Object.keys(catalog[version].titles);
  assert(paths.includes('/introduction'), version);
  for (const path of paths) {
    const url = docUrl(path, version);
    assert.deepEqual(parseRoute(url + '/'), { version, path });
    assert(files.has(url.slice(1) + '/index.html'), url);
    if (version === 'latest') {
      assert(read('out' + path + '/index.html').includes('location.replace("' + base + url.slice(1) + '/"'), path);
    }
  }
}

let count = 0;
for (const file of files) {
  if (!file.endsWith('index.html')) continue;
  const html = read('out/' + file);
  for (const [, href] of html.matchAll(/<a [^>]*?href="([^"]+)"/g)) {
    if (!href.startsWith(base)) continue;
    const path = decodeURI(href.split(/[?#]/)[0].slice(base.length)).replace(/\/$/, '');
    if (!path || path === 'llms.txt') continue;
    assert(files.has(path + '/index.html'), file + ' links to ' + href);
    count++;
  }
}
assert(count > latest.length);
console.log('Checked', count, 'local links across', Object.keys(catalog).length, 'releases and latest.');
