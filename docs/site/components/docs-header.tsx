'use client';

import { VersionPicker } from './version-picker';
import { archives } from '@/lib/versions';
import { parseRoute, docUrl } from '@/lib/routes.mjs';
import { Switch, Tabs } from '@heroui/react';
import { useGlassLayout } from 'fumadocs-ui/layouts/glass';
import { useDocsSidebar } from '@/components/docs-sidebar';
import { Cp3Logo } from '@/components/cp3-logo';
import Link from 'next/link';
import { Moon, PanelLeft, Sun } from 'lucide-react';
import { usePathname } from 'next/navigation';
import { useEffect, useState } from 'react';
import { useTheme } from 'next-themes';

function ThemeSwitch() {
  const { resolvedTheme, setTheme } = useTheme();
  const [mounted, setMounted] = useState(false);
  useEffect(() => setMounted(true), []);
  return (
    <Switch aria-label="Dark mode" className="docs-theme-switch" isSelected={mounted && resolvedTheme === 'dark'}
      onChange={dark => setTheme(dark ? 'dark' : 'light')}>
      <Switch.Content>
        <Switch.Control>
          <Switch.Thumb />
          <Sun size={15} aria-hidden="true" />
          <Moon size={15} aria-hidden="true" />
        </Switch.Control>
      </Switch.Content>
    </Switch>
  );
}

function GithubIcon({ className }: { className?: string }) {
  return (
    <svg viewBox="0 0 16 16" fill="currentColor" className={className} aria-hidden="true">
      <path d="M8 0C3.58 0 0 3.58 0 8c0 3.54 2.29 6.53 5.47 7.59.4.07.55-.17.55-.38 0-.19-.01-.82-.01-1.49-2.01.37-2.53-.49-2.69-.94-.09-.23-.48-.94-.82-1.13-.28-.15-.68-.52-.01-.53.63-.01 1.08.58 1.23.82.72 1.21 1.87.87 2.33.66.07-.52.28-.87.51-1.07-1.78-.2-3.64-.89-3.64-3.95 0-.87.31-1.59.82-2.15-.08-.2-.36-1.02.08-2.12 0 0 .67-.21 2.2.82.64-.18 1.32-.27 2-.27s1.36.09 2 .27c1.53-1.04 2.2-.82 2.2-.82.44 1.1.16 1.92.08 2.12.51.56.82 1.27.82 2.15 0 3.07-1.87 3.75-3.65 3.95.29.25.54.73.54 1.48 0 1.07-.01 1.93-.01 2.2 0 .21.15.46.55.38A8.01 8.01 0 0 0 16 8c0-4.42-3.58-8-8-8Z" />
    </svg>
  );
}

interface TabDef {
  title: string;
  url: string;
  match: string[];
}

const L1: TabDef[] = [
  {
    title: 'Docs',
    url: '/introduction',
    match: ['/introduction', '/quick-start', '/for-js-developers', '/language/', '/standard-library/', '/package-management/', '/cli-and-compiler/', '/internal-engineering/'],
  },
  { title: 'API reference', url: '/api-reference/00-overview', match: ['/api-reference/'] },
  { title: 'Benchmarks', url: '/benchmarks/overview', match: ['/benchmarks/'] },
  { title: 'Releases', url: '/releases/00-overview', match: ['/releases/'] },
];

const L2: Record<string, TabDef[]> = {
  Docs: [
    { title: 'Getting started', url: '/introduction', match: ['/introduction', '/quick-start', '/for-js-developers'] },
    { title: 'Language', url: '/language/00-overview', match: ['/language/'] },
    { title: 'Standard Library', url: '/standard-library/00-overview', match: ['/standard-library/'] },
    { title: 'Package Management', url: '/package-management/00-overview', match: ['/package-management/'] },
    { title: 'CLI', url: '/cli-and-compiler/00-overview', match: ['/cli-and-compiler/'] },
    { title: 'Internal Engineering', url: '/internal-engineering/00-overview', match: ['/internal-engineering/'] },
  ],
  'API reference': [
    { title: 'Language APIs', url: '/api-reference/language-apis/00-overview', match: ['/api-reference/language-apis/'] },
    { title: 'Standard Library', url: '/api-reference/standard-library/00-overview', match: ['/api-reference/standard-library/'] },
    { title: 'Error codes', url: '/api-reference/error-codes/00-overview', match: ['/api-reference/error-codes/'] },
  ],
  Benchmarks: [
    { title: 'Overview', url: '/benchmarks/overview', match: ['/benchmarks/overview'] },
    { title: 'Custom Benchmarks', url: '/benchmarks/custom', match: ['/benchmarks/custom'] },
    { title: 'Industry Standard Benchmarks', url: '/benchmarks/industry', match: ['/benchmarks/industry'] },
  ],
  Releases: [
    { title: 'Overview', url: '/releases/00-overview', match: ['/releases/00-overview'] },
    { title: 'v0.4.1', url: '/releases/v0.4.1', match: ['/releases/v0.4.1'] },
    { title: 'v0.3.1', url: '/releases/v0.3.1', match: ['/releases/v0.3.1'] },
    { title: 'v0.3.0', url: '/releases/v0.3.0', match: ['/releases/v0.3.0'] },
    { title: 'v0.2.6', url: '/releases/v0.2.6', match: ['/releases/v0.2.6'] },
    { title: 'v0.2.5', url: '/releases/v0.2.5', match: ['/releases/v0.2.5'] },
    { title: 'v0.2.4', url: '/releases/v0.2.4', match: ['/releases/v0.2.4'] },
    { title: 'v0.2.2', url: '/releases/v0.2.2', match: ['/releases/v0.2.2'] },
    { title: 'v0.2.1', url: '/releases/v0.2.1', match: ['/releases/v0.2.1'] },
    { title: 'v0.2', url: '/releases/v0.2', match: ['/releases/v0.2'] },
  ],
};

function isActive(tab: TabDef, pathname: string) {
  return tab.match.some(
    (m) => pathname === m || pathname.startsWith(m.endsWith('/') ? m : `${m}/`),
  );
}

export function DocsHeader({ version }: { version?: string | null }) {
  const { path: pathname, version: selectedVersion } = parseRoute(usePathname() ?? '/');
  const titles = archives[selectedVersion]?.titles;
  const available = (tab: TabDef) => !titles || tab.url.startsWith('/releases/') || Boolean(titles[tab.url]);
  const { slots } = useGlassLayout();
  const l1 = L1.find((tab) => isActive(tab, pathname)) ?? L1[0];
  const l2tabs = L2[l1.title].filter(available);
  if (l1.title === 'Docs' && titles?.['/00-welcome/00-welcome']) {
    const sections = new Set<string>();
    for (const url of Object.keys(titles)) {
      const part = url.split('/')[1];
      if (!/^\d+-/.test(part) || sections.has(part)) continue;
      sections.add(part);
      l2tabs.push({ title: part.slice(3).replaceAll('-', ' ').replace(/^./, c => c.toUpperCase()), url, match: ['/' + part + '/'] });
    }
  }
  const selected = l2tabs.find((tab) => isActive(tab, pathname)) ?? l2tabs[0];
  const sidebar = useDocsSidebar();
  const SearchFull = slots.searchTrigger ? slots.searchTrigger.full : undefined;
  const SearchSm = slots.searchTrigger ? slots.searchTrigger.sm : undefined;

  useEffect(() => {
    document.querySelector('.docs-part[aria-current]')?.scrollIntoView({ inline: 'nearest', block: 'nearest' });
    // on small screens the tab list scrolls: bring the selected tab into view
    document
      .querySelector('.docs-section-tabs [data-selected="true"]')
      ?.scrollIntoView({ inline: 'center', block: 'nearest' });
  }, [selected?.title, pathname]);

  return (
    <>
    <header
      // span the full layout width (sidebar column included), unlike the
      // default glass header which only covers the content columns
      style={{ gridArea: '1 / 1 / 2 / -1' }}
      className="docs-header sticky top-0 z-40 min-w-0 self-start"
    >
      {/* Row 1: top bar */}
      <div className="docs-topbar mx-auto flex w-full min-w-0 max-w-[1600px] items-center gap-2 px-4 sm:px-6 max-sm:flex-wrap max-sm:pt-2">
        <button
          type="button"
          aria-label="Toggle Sidebar"
          aria-expanded={sidebar.open}
          onClick={() => sidebar.setOpen(!sidebar.open)}
          className="flex size-10 shrink-0 items-center justify-center text-fd-muted-foreground transition-colors hover:text-fd-foreground md:hidden"
        >
          <PanelLeft className="size-5" aria-hidden="true" />
        </button>

        <Link href="/" className="docs-brand flex shrink-0 items-center" aria-label="CP3 home">
          <Cp3Logo className="h-5 w-auto" />
        </Link>
        {version && <VersionPicker path={pathname} selected={selectedVersion} />}

        <nav aria-label="Documentation parts" className="ml-2 flex min-w-0 flex-1 basis-0 items-center gap-1 overflow-x-auto [scrollbar-width:none] sm:ml-4 max-sm:order-last max-sm:basis-full max-sm:ml-0 max-sm:justify-between [&::-webkit-scrollbar]:hidden">
          {L1.filter(available).map((tab) => {
            const active = tab.title === l1.title;
            return (
              <Link
                key={tab.title}
                href={docUrl(tab.url, selectedVersion)}
                aria-current={active ? 'page' : undefined}
                className="docs-part"
              >
                {tab.title}
              </Link>
            );
          })}
        </nav>

        <div className="docs-actions ml-auto flex items-center gap-1.5">
          {SearchFull && (
            <>
              <span className="flex h-9 items-center max-lg:hidden">
                <SearchFull />
              </span>
              <span className="lg:hidden">{SearchSm && <SearchSm />}</span>
            </>
          )}
          <a
            href="https://github.com/Krishnesh-Mishra/cp3"
            target="_blank"
            rel="noreferrer"
            aria-label="GitHub"
            className="flex size-9 items-center justify-center text-fd-muted-foreground transition-colors hover:text-fd-foreground max-sm:hidden"
          >
            <GithubIcon className="size-5" />
          </a>
          {slots.themeSwitch && <ThemeSwitch />}
        </div>
      </div>

      {/* Row 2: HeroUI secondary tabs (Level 2). Hidden on Releases:
          the sidebar already lists versions there. */}
      {l1.title !== 'Releases' && l2tabs.length > 0 && (
      <div className="mx-auto w-full min-w-0 max-w-[1600px] px-4 sm:px-6">
        <Tabs
          variant="secondary"
          align="start"
          selectedKey={selected?.url}
          aria-label={`${l1.title} sections`}
          className="docs-section-tabs w-full"
        >
          <Tabs.ListContainer>
            <Tabs.List aria-label={`${l1.title} sections`}>
              {l2tabs.map((tab) => (
                <Tabs.Tab
                  key={tab.url}
                  id={tab.url}
                  href={docUrl(tab.url, selectedVersion)}
                  // eslint-disable-next-line @typescript-eslint/no-explicit-any
                  render={(domProps: any) => <Link {...domProps} />}
                >
                  {tab.title}
                  <Tabs.Indicator />
                </Tabs.Tab>
              ))}
            </Tabs.List>
          </Tabs.ListContainer>
        </Tabs>
      </div>
      )}
    </header>
    {sidebar.collapsible && sidebar.collapsed && (
      <button
        type="button"
        aria-label="Show Sidebar"
        onClick={() => {
          sidebar.setCollapsed(false);
          requestAnimationFrame(() => document.querySelector<HTMLButtonElement>('#nd-sidebar button')?.focus());
        }}
        className="sidebar-reopen-btn fixed left-3 top-[112px] z-30 flex size-9 items-center justify-center max-md:hidden"
      >
        <PanelLeft className="size-5" />
      </button>
    )}
    </>
  );
}
