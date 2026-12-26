import { mkdirSync, readdirSync, writeFileSync } from 'node:fs';
import { generateIntroduction } from './introduction.mjs';

generateIntroduction();
mkdirSync('lib/generated', { recursive: true });
const preview = readdirSync('../content', { recursive: true })
  .filter(f => /\.mdx?$/.test(f) && !f.startsWith('releases'))
  .map(f => '/' + f.replaceAll('\\', '/').replace(/\.mdx?$/, '').replace(/\/index$/, ''));
writeFileSync('lib/generated/preview.json', JSON.stringify(preview));
await import('./history.mjs');
