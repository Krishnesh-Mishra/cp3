import { current } from './versions';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';

type History = { articles: Record<string, Record<string, number>>; bodies: string[] };
let history: History | undefined;

export function article(version: string, path: string) {
  history ??= JSON.parse(readFileSync(join(process.cwd(), 'lib/generated/articles.json'), 'utf8')) as History;
  const html = history.bodies[history.articles[version === 'latest' ? current : version][path]];
  const base = process.env.NEXT_PUBLIC_BASE_PATH ?? '';
  return html.replaceAll('href="/VERSION/', 'href="' + base + '/' + version + '/')
    .replaceAll('href="/releases/', 'href="' + base + '/releases/');
}
