'use client';

import {
  SearchDialog,
  SearchDialogClose,
  SearchDialogContent,
  SearchDialogHeader,
  SearchDialogIcon,
  SearchDialogInput,
  SearchDialogList,
  SearchDialogOverlay,
  type SharedProps,
} from 'fumadocs-ui/components/dialog/search';
import { usePathname } from 'next/navigation';
import { current } from '@/lib/versions';
import { parseRoute, docUrl } from '@/lib/routes.mjs';
import { useCallback } from 'react';
import { staticClient } from 'fumadocs-core/search/client/orama-static';
import { experimental_useSearch, type SearchResultRecord } from 'fumadocs-core/search/client';
import suggestions from '@/lib/generated/search-start.json';

const basePath = process.env.NEXT_PUBLIC_BASE_PATH ?? '';
type Lesson = { path: string; title: string; summary: string };
const lessons: Record<string, Lesson[]> = suggestions;

export default function DefaultSearchDialog(props: SharedProps) {
  const { version, path } = parseRoute(usePathname());
  const selected = path.startsWith('/releases/') ? 'next' : version;
  return <VersionSearch key={selected} {...props} version={selected} />;
}

// Keep just the searchable documents on Pages. Rebuild the same Fumadocs
// index lazily, once per selected version, when someone starts typing.
const indexes = new Map<string, Promise<ReturnType<typeof staticClient>>>();

async function loadIndex(from: string) {
  const response = await fetch(from + '.bin');
  if (!response.ok || !response.body) throw Error('Missing search data for ' + from);
  const stream = response.body.pipeThrough(new DecompressionStream('gzip'));
  const { language, documents } = await new Response(stream).json();
  const { create, insertMultipleAsync, save } = await import('zbsearch');
  const db = create({
    language,
    schema: {
      content: 'string', page_id: 'string', type: 'string', breadcrumbs: 'string[]',
      tags: 'enum[]', url: 'string', locale: 'enum', embeddings: 'vector[512]',
    },
  });
  await insertMultipleAsync(db, documents);
  const blob = new Blob([JSON.stringify({ type: 'advanced', ...save(db) })], { type: 'application/json' });
  return staticClient({ from: URL.createObjectURL(blob) });
}

function VersionSearch({ version, ...props }: SharedProps & { version: string }) {
  const index = version === 'next' ? '/api/search' : '/api/archive-search/' + version;
  const run = useCallback(async (query: string) => {
    const from = basePath + index;
    if (process.env.NODE_ENV === 'development') return staticClient({ from }).search(query);
    if (!indexes.has(from)) {
      indexes.set(from, loadIndex(from).catch(error => {
        indexes.delete(from);
        throw error;
      }));
    }
    return (await indexes.get(from)!).search(query);
  }, [index]);
  const search = experimental_useSearch(run);
  const pages = lessons[version === 'latest' ? current : version] ?? [];
  const initial = pages.map(({ path, title, summary }): SearchResultRecord => ({
    id: path, url: docUrl(path, version), type: 'page', content: title,
    hastContent: {
      type: 'root',
      children: [
        { type: 'text', value: title },
        {
          type: 'element', tagName: 'span',
          properties: { className: ['line-clamp-2', 'font-normal', 'text-fd-muted-foreground'] },
          children: [{ type: 'text', value: summary }],
        },
      ],
    },
  }));

  return (
    <SearchDialog {...search} {...props}>
      <SearchDialogOverlay />
      <SearchDialogContent>
        <SearchDialogHeader>
          <SearchDialogIcon />
          <SearchDialogInput />
          <SearchDialogClose />
        </SearchDialogHeader>
        <SearchDialogList defaultItems={search.search ? null : initial} />
      </SearchDialogContent>
    </SearchDialog>
  );
}
