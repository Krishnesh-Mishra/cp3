import { existsSync, mkdirSync, readdirSync, renameSync, statSync, writeFileSync } from 'node:fs';
import { pack } from './pack.mjs';
import { join } from 'node:path';
import { landings, parseRoute } from '../lib/routes.mjs';

const base = process.env.CP3_BASE_PATH ?? '/cp3';
function alias(from, to) {
  const directory = join('out', from);
  if (!existsSync(join('out', to, 'index.html'))) throw new Error('Missing target ' + to);
  const href = encodeURI(base + to + '/');
  mkdirSync(directory, { recursive: true });
  writeFileSync(join(directory, 'index.html'), `<!doctype html><meta charset="utf-8"><title>CP3</title>
<link rel="canonical" href="${href}"><script>location.replace("${href}"+location.search+location.hash)</script>
<noscript><meta http-equiv="refresh" content="0;url=${href}"></noscript><a href="${href}">Continue to CP3</a>`);
}

// Plain static redirects keep old bookmarks working without another Next export.
for (const version of ['next', 'latest']) {
  for (const file of readdirSync('out/' + version, { recursive: true })) {
    const name = file.replaceAll('\\', '/');
    if (!name.endsWith('/index.html')) continue;
    const url = '/' + version + '/' + name.slice(0, -11);
    alias(parseRoute(url).path, url);
  }
}
for (const prefix of readdirSync('out').filter(name => /^(latest|next|v\d+\.\d+\.\d+)$/.test(name))) {
  for (const [section, target] of Object.entries(landings)) {
    const from = '/' + prefix + section;
    const to = '/' + prefix + target;
    if (!existsSync(join('out', from, 'index.html')) && existsSync(join('out', to, 'index.html'))) alias(from, to);
  }
}
alias('/releases', '/releases/00-overview');
pack();
let bytes = 0;
for (const file of readdirSync('out', { recursive: true })) {
  const info = statSync(join('out', file));
  // On Windows Next emits nested segment paths, but its router requests
  // dot-separated names (see segment-value-encoding in next/shared).
  if (file.endsWith('.txt')) {
    const flat = file.replace(/__next\..+/, suffix => suffix.replaceAll('\\', '.'));
    if (flat !== file) renameSync(join('out', file), join('out', flat));
  }
  if (info.isFile()) bytes += info.size;
}
console.log('[docs] ' + (bytes / 1e6).toFixed(1) + ' MB exported');
if (bytes >= 1e9) throw new Error('Export exceeds GitHub Pages size limit');
