// Run from docs/site after npm run build. Inspect actual exported links so
// a development server can't mask a missing page on GitHub Pages.
import assert from 'node:assert/strict';
import { gunzipSync } from 'node:zlib';
import { readdirSync, readFileSync } from 'node:fs';
import { docUrl, parseRoute } from '../lib/routes.mjs';
import { introduction } from './introduction.mjs';

const base = (process.env.CP3_BASE_PATH ?? '/cp3') + '/';
const read = file => readFileSync(file, 'utf8');
const files = new Set(readdirSync('out', { recursive: true }).map(f => f.replaceAll('\\', '/')));
const catalog = JSON.parse(read('lib/generated/catalog.json'));
const preview = JSON.parse(read('lib/generated/preview.json'));
const sitemap = read('out/sitemap.xml');
for (const version of ['latest', 'next']) assert(sitemap.includes('/' + version + '/docs/introduction/'));
const manifest = JSON.parse(read('out/pages/map.json'));
const unpack = key => gunzipSync(readFileSync('out/pages/' + key + '.bin')).toString();
const current = Object.keys(catalog)[0];
const latest = Object.keys(catalog[current].titles);

assert.equal(read('../content/introduction.md').replaceAll('\r\n', '\n'), introduction(read('../../README.md')));
assert.equal(docUrl('/releases/00-overview'), '/releases/00-overview');
assert.equal(docUrl('/language/04-numbers/index.md#range'), '/latest/docs/language/04-numbers#range');
assert.equal(docUrl('/benchmarks/overview'), '/latest/benchmarks/overview');
assert.equal(docUrl('/api-reference/00-overview', 'v1.12.3'), '/v1.12.3/api-reference/00-overview');

for (const version of ['next', 'latest', ...Object.keys(catalog)]) {
  const paths = version === 'next' ? preview : version === 'latest' ? latest : Object.keys(catalog[version].titles);
  assert(paths.includes('/introduction'), version);
  const search = version === 'next' ? 'search' : 'archive-search/' + version;
  const { documents } = JSON.parse(gunzipSync(readFileSync('out/api/' + search + '.bin')).toString());
  assert(documents.some(doc => doc.url === docUrl('/introduction', version)), version);
  for (const path of paths) {
    const url = docUrl(path, version);
    assert.deepEqual(parseRoute(url + '/'), { version, path });
    assert(files.has(url.slice(1) + '/index.html'), url);
    const dir = url.slice(1) + '/';
    const keys = manifest[dir];
    assert(keys && keys.length === 3, dir);
    for (const key of keys) assert(files.has('pages/' + key + '.bin'), dir);
    assert(read('out/' + dir + 'index.html').includes('data-page="' + keys.join(',') + '"'), dir);
    if (version === 'latest') {
      const article = route => {
        const dir = route.slice(1) + '/';
        return JSON.parse(unpack(manifest[dir][2])).main.replaceAll('@DOC_VERSION@', dir.split('/')[0]);
      };
      const pinned = article(docUrl(path, current));
      assert(pinned, path);
      assert.equal(article(url)?.replaceAll('/latest/', '/' + current + '/'), pinned, path);
    }
    if (version === 'latest' || (version === 'next' && !latest.includes(path))) {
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
console.log('Checked', count, 'local links across', Object.keys(catalog).length, 'releases, Latest and Next.');
