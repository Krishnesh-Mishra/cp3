'use client';

import type { TOCItemType } from 'fumadocs-core/toc';
import { ChevronDown, ListTree } from 'lucide-react';
import { useEffect, useMemo, useState, type MouseEvent } from 'react';

// Custom "On this page" table of contents.
//
// Desktop (>=1280px): a sticky rail in the layout's right column, always
// visible, active heading tracked with an IntersectionObserver.
// Below that: a collapsible panel at the top of the article (MobileToc) —
// no hover sliver, no edge-peeking card that overflows small screens.

const cn = (...parts: (string | false | undefined)[]) => parts.filter(Boolean).join(' ');

function useActiveHeading(items: TOCItemType[]): string | null {
  const [active, setActive] = useState<string | null>(null);
  const ids = useMemo(() => items.map((item) => item.url), [items]);

  useEffect(() => {
    const headings = ids
      .map((url) => document.getElementById(url.slice(1)))
      .filter((el): el is HTMLElement => el !== null);
    if (headings.length === 0) return;
    const observer = new IntersectionObserver(
      (entries) => {
        for (const entry of entries) {
          if (entry.isIntersecting) setActive(entry.target.id);
        }
      },
      // active band: just below the sticky header, upper quarter of the viewport
      { rootMargin: '-96px 0px -72% 0px', threshold: 0 },
    );
    headings.forEach((h) => observer.observe(h));
    return () => observer.disconnect();
  }, [ids]);

  return active;
}

async function scrollToHeading(event: MouseEvent, url: string) {
  event.preventDefault();
  const el = document.getElementById(url.slice(1));
  if (!el) return;
  // The mobile panel changes the heading's position as it collapses.
  const panel = event.currentTarget.closest('.docs-toc-mobile-panel');
  if (panel) {
    await new Promise(requestAnimationFrame);
    await Promise.allSettled(panel.getAnimations().map(animation => animation.finished));
  }
  const reduce = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  el.scrollIntoView({ behavior: reduce ? 'auto' : 'smooth', block: 'start' });
  window.history.replaceState(null, '', url);
}

function TocList({
  items,
  active,
  onNavigate,
}: {
  items: TOCItemType[];
  active: string | null;
  onNavigate?: () => void;
}) {
  const baseDepth = Math.min(...items.map((i) => i.depth));
  return (
    <ul className="docs-toc-list">
      {items.map((item) => {
        const isActive = active !== null && item.url === `#${active}`;
        return (
          <li key={item.url}>
            <a
              href={item.url}
              data-active={isActive || undefined}
              aria-current={isActive ? 'location' : undefined}
              className="docs-toc-link"
              style={{ paddingLeft: `${(item.depth - baseDepth) * 12}px` }}
              onClick={(e) => {
                onNavigate?.();
                void scrollToHeading(e, item.url);
              }}
            >
              {item.title}
            </a>
          </li>
        );
      })}
    </ul>
  );
}

export function DocsTocRail({ items }: { items: TOCItemType[] }) {
  const active = useActiveHeading(items);
  if (items.length === 0) return null;
  return (
    <aside className="docs-toc-rail" style={{ gridArea: 'right' }} aria-label="On this page">
      <p className="docs-toc-title">On this page</p>
      <nav aria-label="On this page">
        <TocList items={items} active={active} />
      </nav>
    </aside>
  );
}

export function DocsTocMobile({ items }: { items: TOCItemType[] }) {
  const active = useActiveHeading(items);
  const [open, setOpen] = useState(false);
  if (items.length === 0) return null;
  return (
    <div className="docs-toc-mobile">
      <button
        type="button"
        className="docs-toc-mobile-head"
        aria-expanded={open}
        aria-controls="docs-toc-mobile-panel"
        onClick={() => setOpen((v) => !v)}
      >
        <ListTree className="size-4 shrink-0" aria-hidden="true" />
        <span>On this page</span>
        <ChevronDown
          className={cn('docs-toc-mobile-chevron', open && 'is-open')}
          aria-hidden="true"
        />
      </button>
      <div
        id="docs-toc-mobile-panel"
        className={cn('docs-toc-mobile-panel', open && 'is-open')}
        inert={!open || undefined}
      >
        <div className="docs-toc-mobile-inner">
          <nav aria-label="On this page">
            <TocList items={items} active={active} onNavigate={() => setOpen(false)} />
          </nav>
        </div>
      </div>
    </div>
  );
}
