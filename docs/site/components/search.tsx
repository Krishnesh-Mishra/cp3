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
import { useState } from 'react';
import { usePathname } from 'next/navigation';
import { archives } from '@/lib/versions';
import { parseRoute, docUrl } from '@/lib/routes.mjs';
import { useStaticSearch } from 'fumadocs-core/search/client';
import { useI18n } from 'fumadocs-ui/contexts/i18n';

const basePath = process.env.NEXT_PUBLIC_BASE_PATH ?? '';

export default function DefaultSearchDialog(props: SharedProps) {
  const { version, path } = parseRoute(usePathname());
  return archives[version] && !path.startsWith('/releases/') ? <ArchiveSearch {...props} version={version} /> : <PreviewSearch {...props} />;
}

function ArchiveSearch({ version, ...props }: SharedProps & { version: string }) {
  const [search, onSearchChange] = useState('');
  const query = search.trim().toLowerCase();
  const items = Object.entries(archives[version].titles)
    .filter(([path, title]) => (title + ' ' + path).toLowerCase().includes(query))
    .slice(0, 40)
    .map(([path, title]) => ({
      id: path, url: docUrl(path, version), type: 'page' as const, content: title,
      hastContent: { type: 'root' as const, children: [{ type: 'text' as const, value: title }] },
    }));
  return (
    <SearchDialog {...props} search={search} onSearchChange={onSearchChange} data={{ query: search, items }}>
      <SearchDialogOverlay className="docs-search-overlay" />
      <SearchDialogContent className="docs-search">
        <SearchDialogHeader>
          <SearchDialogIcon />
          <SearchDialogInput placeholder={'Search page titles in ' + version} />
          <SearchDialogClose />
        </SearchDialogHeader>
        <SearchDialogList />
      </SearchDialogContent>
    </SearchDialog>
  );
}

function PreviewSearch(props: SharedProps) {
  const { locale } = useI18n(); // (optional) for i18n
  // the search index is exported as a static file, so query it over fetch
  const search = useStaticSearch({
    locale,
    from: `${basePath}/api/search`,
  });

  return (
    <SearchDialog {...search} {...props}>
      <SearchDialogOverlay className="docs-search-overlay" />
      <SearchDialogContent className="docs-search">
        <SearchDialogHeader>
          <SearchDialogIcon />
          <SearchDialogInput />
          <SearchDialogClose />
        </SearchDialogHeader>
        <SearchDialogList />
      </SearchDialogContent>
    </SearchDialog>
  );
}
