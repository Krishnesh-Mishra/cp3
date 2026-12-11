import { source } from '@/lib/source';
import { createFromSource, type AdvancedIndex } from 'fumadocs-core/search/server';

export const revalidate = false;

// Search scope and priority:
// - Benchmark pages are excluded entirely. The 133+ generated case pages
//   otherwise dominate results for ordinary terms.
// - Remaining pages are tagged by tier ("docs" first, then "api-reference",
//   then "other") so prioritisation is recorded in the index itself.
function tierForUrl(url: string): string {
  if (url.startsWith('/api-reference/')) return 'api-reference';
  if (url.startsWith('/benchmarks/')) return 'benchmarks';
  if (
    url.startsWith('/language/') ||
    url.startsWith('/standard-library/') ||
    url.startsWith('/package-management/') ||
    url.startsWith('/cli-and-compiler/') ||
    url.startsWith('/introduction') ||
    url.startsWith('/quick-start') ||
    url.startsWith('/for-js-developers')
  ) {
    return 'docs';
  }
  return 'other';
}

// Loader wrapper that hides Benchmark pages from the search indexer only
// (the pages themselves remain fully navigable).
const filteredSource = Object.create(source) as typeof source;
filteredSource.getPages = () =>
  source.getPages().filter((page) => !page.url.startsWith('/benchmarks/'));

export const { staticGET: GET } = createFromSource(filteredSource, {
  // https://docs.orama.com/docs/orama-js/supported-languages
  language: 'english',
  // Same default indexing as createFromSource, plus the priority tier tag.
  buildIndex: async (page) => {
    const data = page.data as {
      title?: string;
      description?: string;
      structuredData?: unknown;
      load?: () => Promise<{ structuredData: unknown }>;
    };
    let structuredData: unknown = data.structuredData;
    if (typeof structuredData === 'function') {
      structuredData = await (structuredData as () => Promise<unknown>)();
    }
    if (!structuredData && data.load) {
      structuredData = (await data.load()).structuredData;
    }
    if (!structuredData) {
      throw new Error('Cannot find structured data from page, please define the page to index function.');
    }
    return {
      title: data.title ?? page.path,
      description: data.description,
      url: page.url,
      id: page.url,
      structuredData,
      tag: tierForUrl(page.url),
    } as AdvancedIndex;
  },
});
