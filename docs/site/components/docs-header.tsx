'use client';

import { VersionPicker } from './version-picker';
import { archives } from '@/lib/versions';
import { parseRoute, docUrl } from '@/lib/routes.mjs';
import { Tabs } from '@heroui/react';
import { useGlassLayout } from 'fumadocs-ui/layouts/glass';
import { MobilePages } from '@/components/docs-sidebar';
import { MobileMenu } from './mobile-menu';
import { Cp3Logo } from '@/components/cp3-logo';
import Link from 'next/link';
import { ChevronDown, ChevronRight } from 'lucide-react';

function GithubIcon({ className }: { className?: string }) {
  return (
    <svg viewBox="0 0 16 16" fill="currentColor" className={className} aria-hidden="true">
      <path d="M8 0C3.58 0 0 3.58 0 8c0 3.54 2.29 6.53 5.47 7.59.4.07.55-.17.55-.38 0-.19-.01-.82-.01-1.49-2.01.37-2.53-.49-2.69-.94-.09-.23-.48-.94-.82-1.13-.28-.15-.68-.52-.01-.53.63-.01 1.08.58 1.23.82.72 1.21 1.87.87 2.33.66.07-.52.28-.87.51-1.07-1.78-.2-3.64-.89-3.64-3.95 0-.87.31-1.59.82-2.15-.08-.2-.36-1.02.08-2.12 0 0 .67-.21 2.2.82.64-.18 1.32-.27 2-.27s1.36.09 2 .27c1.53-1.04 2.2-.82 2.2-.82.44 1.1.16 1.92.08 2.12.51.56.82 1.27.82 2.15 0 3.07-1.87 3.75-3.65 3.95.29.25.54.73.54 1.48 0 1.07-.01 1.93-.01 2.2 0 .21.15.46.55.38A8.01 8.01 0 0 0 16 8c0-4.42-3.58-8-8-8Z" />
    </svg>
  );
}
import { usePathname } from 'next/navigation';
import { useEffect, useLayoutEffect, useRef, useState, type MouseEvent } from 'react';

// Header layout (LangChain-docs style):
//   Row 1 - own top bar: brand, Level-1 links (Docs / API reference /
//           Releases), search, GitHub, theme switch.
//   Row 2 - HeroUI secondary Tabs for the Level-2 sections of the active
//           part (Language, Standard Library, ...).
// The sidebar below shows the selected section's pages/chapters, with
// sub-pages inside expandable arrow folders.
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

const cn = (...parts: (string | false | undefined)[]) => parts.filter(Boolean).join(' ');

function isActive(tab: TabDef, pathname: string) {
  return tab.match.some(
    (m) => pathname === m || pathname.startsWith(m.endsWith('/') ? m : `${m}/`),
  );
}

// The route replaces the header, so HeroUI loses the previous indicator's box.
let pendingSlide: { href: string; rect: DOMRect; time: number } | undefined;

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
  const section = l2tabs.find(tab => isActive(tab, pathname));
  const selected = section ?? l2tabs[0];
  const SearchFull = slots.searchTrigger ? slots.searchTrigger.full : undefined;
  const SearchSm = slots.searchTrigger ? slots.searchTrigger.sm : undefined;
  const ThemeSwitch = slots.themeSwitch;

  const [scrolled, setScrolled] = useState(false);
  useEffect(() => {
    const onScroll = () => setScrolled(window.scrollY > 8);
    onScroll();
    window.addEventListener('scroll', onScroll, { passive: true });
    return () => window.removeEventListener('scroll', onScroll);
  }, []);

  const strip = useRef<HTMLDivElement>(null);

  function rememberIndicator(event: MouseEvent<HTMLDivElement>) {
    if (event.metaKey || event.ctrlKey || event.altKey || event.shiftKey || event.button !== 0) return;
    const href = (event.target as Element).closest('a')?.getAttribute('href');
    if (!href) return;
    const indicator = strip.current?.querySelector('.tabs__indicator');
    if (indicator) {
      pendingSlide = { href, rect: indicator.getBoundingClientRect(), time: performance.now() };
    }
  }

  useLayoutEffect(() => {
    // Bring the selected tab into view when the desktop strip scrolls.
    const tab = strip.current?.querySelector<HTMLAnchorElement>('[aria-selected="true"]');
    tab?.scrollIntoView({ inline: 'center', block: 'nearest' });
  }, [selected?.title, pathname]);

  function slideIndicator(indicator: HTMLDivElement | null) {
    if (!indicator) return;
    const tab = indicator.closest('a');
    const slide = pendingSlide;
    pendingSlide = undefined;
    if (!tab || !slide || tab.getAttribute('href') !== slide.href ||
        performance.now() - slide.time > 5000 || matchMedia('(prefers-reduced-motion: reduce)').matches) return;

    const target = indicator.getBoundingClientRect();
    const offset = slide.rect.left - target.left;
    indicator.animate([
      { transform: `translateX(${offset}px)`, width: `${slide.rect.width}px` },
      { transform: 'translateX(0)', width: `${target.width}px` },
    ], { duration: 260, easing: 'cubic-bezier(.22, 1, .36, 1)' });
  }


  return (
    <>
    <header
      // span the full layout width (sidebar column included), unlike the
      // default glass header which only covers the content columns
      style={{ gridArea: '1 / 1 / 2 / -1' }}
      className={cn(
        'sticky top-0 z-40 min-w-0 self-start overflow-x-clip border-b border-fd-border bg-fd-background/95 backdrop-blur-md transition-shadow duration-300',
        scrolled && 'shadow-[0_10px_36px_-16px_rgba(0,0,0,0.45)]',
      )}
    >
      {/* Row 1: top bar */}
      <div className="mx-auto flex h-16 w-full min-w-0 max-w-[1600px] items-center gap-2 px-5 md:h-14 md:px-6">
        <Link href="/" className="flex shrink-0 items-center" aria-label="CP3 home">
          <Cp3Logo className="h-5 w-auto" />
        </Link>
        <div className="docs-mobile-nav ml-auto">
          <MobileMenu
            links={L1.filter(available).map(tab => ({ title: tab.title, url: docUrl(tab.url, selectedVersion) }))}
            active={l1.title}
            version={version && <VersionPicker path={pathname} selected={selectedVersion} mobile />}
          >
            {close => (
              <div className="docs-mobile-pages">
                {l1.title !== 'Docs' || !section ? <MobilePages close={close} /> : (
                  <nav aria-label={l1.title + ' sections'}>
                    {l2tabs.map(tab => {
                      const url = docUrl(tab.url, selectedVersion);
                      return tab === section ? (
                        <details key={url} open>
                          <summary className="docs-mobile-section">
                            {tab.title}<ChevronDown size={18} aria-hidden="true" />
                          </summary>
                          <MobilePages close={close} landing={url} />
                        </details>
                      ) : (
                        <Link key={url} href={url} className="docs-mobile-section" onClick={close}>
                          {tab.title}<ChevronRight size={18} aria-hidden="true" />
                        </Link>
                      );
                    })}
                  </nav>
                )}
              </div>
            )}
          </MobileMenu>
        </div>
        {version && <div className="docs-desktop-nav"><VersionPicker path={pathname} selected={selectedVersion} /></div>}

        <nav aria-label="Documentation parts" className="docs-desktop-nav flex min-w-0 flex-1 basis-0 items-center gap-1 overflow-x-auto [scrollbar-width:none] lg:ml-4 max-lg:[&_a]:px-1 max-lg:[&_a]:text-[13px] [&::-webkit-scrollbar]:hidden">
          {L1.filter(available).map((tab) => {
            const active = tab.title === l1.title;
            return (
              <Link
                key={tab.title}
                href={docUrl(tab.url, selectedVersion)}
                aria-current={active ? 'page' : undefined}
                className={cn(
                  'group relative inline-flex min-h-10 items-center whitespace-nowrap px-3 text-sm transition-colors',
                  active
                    ? 'font-semibold text-fd-foreground'
                    : 'text-fd-muted-foreground hover:text-fd-foreground',
                )}
              >
                {tab.title}
                <span
                  aria-hidden="true"
                  className={cn(
                    'absolute inset-x-1 bottom-0.5 h-0.5 origin-left rounded-full bg-fd-primary transition-transform duration-300 ease-out lg:inset-x-3',
                    active ? 'scale-x-100' : 'scale-x-0 group-hover:scale-x-90',
                  )}
                />
              </Link>
            );
          })}
        </nav>

        <div className="docs-desktop-nav ml-auto flex items-center gap-1.5">
          <span aria-hidden="true" className="mx-1 hidden h-6 w-px bg-fd-border lg:block" />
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
            className="flex size-9 items-center justify-center rounded-lg text-fd-muted-foreground transition-colors hover:bg-fd-accent hover:text-fd-accent-foreground max-sm:hidden"
          >
            <GithubIcon className="size-5" />
          </a>
          {ThemeSwitch && <ThemeSwitch />}
        </div>
      </div>

      {/* Row 2: HeroUI secondary tabs (Level 2). Hidden on Releases:
          the sidebar already lists versions there. */}
      {l1.title !== 'Releases' && l2tabs.length > 0 && (
      <div ref={strip} onClickCapture={rememberIndicator} className="docs-desktop-nav mx-auto w-full min-w-0 max-w-[1600px] px-6">
        <Tabs
          variant="secondary"
          align="start"
          selectedKey={selected?.url}
          aria-label={`${l1.title} sections`}
          className="docs-section-tabs w-full "
        >
          <Tabs.ListContainer>
            <Tabs.List aria-label={`${l1.title} sections`}>
              {l2tabs.map((tab) => (
                <Tabs.Tab
                  key={tab.url}
                  className='text-center max-w-fit'
                  id={tab.url}
                  href={docUrl(tab.url, selectedVersion)}
                  // eslint-disable-next-line @typescript-eslint/no-explicit-any
                  render={(domProps: any) => <Link {...domProps} />}
                >
                  <span className="lg:pr-12">{tab.title}</span>
                  <Tabs.Indicator ref={slideIndicator} />
                </Tabs.Tab>
              ))}
            </Tabs.List>
          </Tabs.ListContainer>
        </Tabs>
      </div>
      )}
    </header>
    </>
  );
}
