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
import { useStaticSearch, type SearchResultRecord } from 'fumadocs-core/search/client';
import suggestions from '@/lib/generated/search-start.json';

const basePath = process.env.NEXT_PUBLIC_BASE_PATH ?? '';
type Lesson = { path: string; title: string; summary: string };
const lessons: Record<string, Lesson[]> = suggestions;

export default function DefaultSearchDialog(props: SharedProps) {
  const { version, path } = parseRoute(usePathname());
  const selected = path.startsWith('/releases/') ? 'next' : version;
  return <VersionSearch key={selected} {...props} version={selected} />;
}

function VersionSearch({ version, ...props }: SharedProps & { version: string }) {
  const index = version === 'next' ? '/api/search' : '/api/archive-search/' + version;
  const search = useStaticSearch({ from: basePath + index });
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
