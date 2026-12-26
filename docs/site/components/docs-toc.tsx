'use client';

import type { TOCItemType } from 'fumadocs-core/toc';
import { ChevronDown, ListTree } from 'lucide-react';
import { useEffect, useMemo, useState, type MouseEvent } from 'react';

// Custom "On this page" table of contents.
//
// Desktop (>=1280px): a sticky rail in the layout's right column, always
// visible, tracking the article scroll position.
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
    const reader = document.querySelector<HTMLElement>('#nd-page .docs-reader');
    if (!reader || !headings.length) return;

    // Read the heading above the first quarter of the article viewport.
    // A direct jump can skip every intermediate intersection.
    function update() {
      if (!reader) return;
      const end = reader.scrollHeight - reader.clientHeight;
      if (end > 0 && reader.scrollTop >= end - 1) {
        setActive(headings[headings.length - 1].id);
        return;
      }
      const reference = reader.getBoundingClientRect().top + reader.clientHeight * .25;
      let low = 0;
      let high = headings.length;
      while (low < high) {
        const mid = (low + high) >>> 1;
        if (headings[mid].getBoundingClientRect().top <= reference) low = mid + 1;
        else high = mid;
      }
      setActive(headings[Math.max(0, low - 1)].id);
    }

    const observer = new ResizeObserver(update);
    observer.observe(reader);
    reader.addEventListener('scroll', update, { passive: true });
    return () => {
      observer.disconnect();
      reader.removeEventListener('scroll', update);
    };
  }, [ids]);

  return active;
}

function scrollToHeading(event: MouseEvent, url: string, onNavigate?: () => void) {
  if (event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
  const el = document.getElementById(url.slice(1));
  if (!el) return;
  event.preventDefault();
  onNavigate?.();
  // The mobile list closes above the heading. Measure after React commits it.
  requestAnimationFrame(() => {
    el.scrollIntoView({ behavior: 'instant', block: 'start' });
    el.querySelector('a')?.focus({ preventScroll: true });
    window.history.replaceState(window.history.state, '', url);
  });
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
              style={{ paddingLeft: `${12 + (item.depth - baseDepth) * 12}px` }}
              onClick={(e) => scrollToHeading(e, item.url, onNavigate)}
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
            <TocList items={items} active={null} onNavigate={() => setOpen(false)} />
          </nav>
        </div>
      </div>
    </div>
  );
}
