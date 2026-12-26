import { mkdirSync, readdirSync, writeFileSync } from 'node:fs';
import { generateIntroduction } from './introduction.mjs';

generateIntroduction();
mkdirSync('lib/generated', { recursive: true });
const latest = readdirSync('../content', { recursive: true })
  .filter(f => /\.mdx?$/.test(f) && !f.startsWith('releases'))
  .map(f => '/' + f.replaceAll('\\', '/').replace(/\.mdx?$/, '').replace(/\/index$/, ''));
writeFileSync('lib/generated/latest.json', JSON.stringify(latest));
await import('./history.mjs');
