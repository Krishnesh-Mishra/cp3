import { readFileSync } from 'node:fs';
import { createSearchAPI, type AdvancedIndex } from 'fumadocs-core/search/server';
import { archives, current, versions } from '@/lib/versions';
import { docUrl } from '@/lib/routes.mjs';

export const revalidate = false;

export function generateStaticParams() {
  return ['latest', ...versions].map(version => ({ version }));
}

type SearchHistory = {
  articles: Record<string, Record<string, number>>;
  search: AdvancedIndex['structuredData'][];
};

export async function GET(_request: Request, { params }: { params: Promise<{ version: string }> }) {
  const { version } = await params;
  const { articles, search } = JSON.parse(readFileSync('lib/generated/search.json', 'utf8')) as SearchHistory;
  const pages = articles[version === 'latest' ? current : version];
  const indexes: AdvancedIndex[] = [];
  for (const [path, index] of Object.entries(pages)) {
    if (path.startsWith('/benchmarks/')) continue;
    const url = docUrl(path, version);
    indexes.push({
      id: url, url, title: archives[version].titles[path], structuredData: search[index],
      tag: path.startsWith('/api-reference/') ? 'api-reference' : 'docs',
    });
  }
  return createSearchAPI('advanced', { language: 'english', indexes }).staticGET();
}
