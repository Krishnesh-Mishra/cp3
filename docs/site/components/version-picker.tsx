'use client';

import { ArrowLeft, Check, ChevronDown, ChevronRight, Search, X } from 'lucide-react';
import { useEffect, useId, useLayoutEffect, useRef, useState } from 'react';
import { animate } from 'motion/mini';
import { useRouter } from 'next/navigation';
import { current, destination, versions } from '@/lib/versions';
import styles from './version-picker.module.css';

// Always start with major versions alongside Latest and Next. A one-release group
// is a direct link, even if both minor and patch levels were skipped.
function choices(group: string[], root: boolean) {
  for (let depth = root ? 1 : 2; depth <= 3; depth++) {
    const groups = new Map<string, string[]>();
    for (const version of group) {
      const prefix = version.split('.').slice(0, depth).join('.');
      const matches = groups.get(prefix) ?? [];
      matches.push(version);
      groups.set(prefix, matches);
    }
    if (root || groups.size > 1 || depth === 3) {
      return {
        level: ['Major', 'Minor', 'Patch'][depth - 1],
        options: [...groups].map(([prefix, releases]) => ({
          label: prefix + '.x'.repeat(3 - depth), releases,
        })),
      };
    }
  }
  throw new Error('No published versions');
}

export function VersionPicker({ path, selected }: { path: string; selected: string }) {
  const id = useId();
  const router = useRouter();
  const trigger = useRef<HTMLButtonElement>(null);
  const panel = useRef<HTMLDivElement>(null);
  const search = useRef<HTMLInputElement>(null);
  const list = useRef<HTMLDivElement>(null);
  const direction = useRef(0);
  const [open, setOpen] = useState(false);
  const [stack, setStack] = useState<string[][]>([]);
  const [query, setQuery] = useState('');
  const group = stack.at(-1) ?? versions;
  const { level, options } = choices(group, stack.length === 0);
  const filter = query.trim().toLowerCase();
  const results = filter ? group.filter(v => v.includes(filter)).map(v => ({label: v, releases: [v]})) : options;
  const active = selected === 'latest' ? current : selected === 'next' ? 'Next' : selected;
  const showNext = !stack.length && 'next unreleased master'.includes(filter);
  const showLatest = !stack.length && (!filter || 'latest'.includes(filter));

  const count = results.length + Number(showLatest) + Number(showNext);

  function align() {
    const rect = trigger.current!.getBoundingClientRect();
    const style = panel.current!.style;
    style.setProperty('--anchor-left', rect.left + 'px');
    style.setProperty('--anchor-center', rect.left + rect.width / 2 + 'px');
    style.top = rect.bottom + 4 + 'px';
  }

  useEffect(() => {
    if (!open) return;
    search.current?.focus({ preventScroll: true });
    window.addEventListener('resize', align);
    return () => window.removeEventListener('resize', align);
  }, [open]);

  // Keep the search field and dialog anchor fixed. Animate only a new level,
  // never a filter keystroke, and cancel the previous motion on rapid navigation.
  useLayoutEffect(() => {
    if (!open || !list.current || !direction.current || matchMedia('(prefers-reduced-motion: reduce)').matches) return;
    const motion = animate(list.current, {
      opacity: [.5, 1],
      transform: [`translateX(${direction.current * 10}px)`, 'translateX(0)'],
    }, { duration: .16, ease: [.2, .75, .3, 1] });
    return () => motion.cancel();
  }, [open, stack.length]);

  function move(next: string[][]) {
    direction.current = Math.sign(next.length - stack.length);
    setStack(next);
    setQuery('');
    search.current?.focus();
  }
  function choose(version: string) {
    panel.current?.hidePopover();
    const href = destination(path, version);
    router.push(href + (href.endsWith(path) ? window.location.hash : ''));
  }
  return (
    <>
      <button ref={trigger} type="button" popoverTarget={id} className={styles.trigger} title={selected === 'latest' ? 'Latest release' : selected === 'next' ? 'Unreleased documentation from master' : 'Pinned release'}
        aria-label={'Documentation version ' + active} aria-haspopup="dialog"
        onClick={() => {
          direction.current = 0;
          setStack([]);
          align();
          setQuery('');
        }}>
        {active}<ChevronDown size={14} />
      </button>
      <div popover="auto" id={id} ref={panel} role="dialog" aria-label="Documentation version"
        className={styles.panel} onToggle={event => setOpen(event.newState === 'open')}
        onBlur={event => {
          if (event.relatedTarget && !event.currentTarget.contains(event.relatedTarget) && event.relatedTarget !== trigger.current)
            event.currentTarget.hidePopover();
        }}
        onKeyDown={event => {
          if (event.nativeEvent.isComposing) return;
          if (event.key === 'Escape') {
            event.preventDefault();
            event.currentTarget.hidePopover();
            trigger.current?.focus();
            return;
          }
          const rows = Array.from(panel.current!.querySelectorAll<HTMLButtonElement>('[data-option]'));
          const i = rows.indexOf(document.activeElement as HTMLButtonElement);
          if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
            event.preventDefault();
            const index = event.key === 'ArrowDown' ? i + 1 : i < 0 ? rows.length - 1 : i - 1;
            (rows[index] ?? search.current)?.focus();
          } else if (event.key === 'Enter' && event.target === search.current) rows[0]?.click();
          else if ((event.key === 'Backspace' && !query || event.key === 'ArrowLeft' && i >= 0) && stack.length) {
            event.preventDefault();
            move(stack.slice(0, -1));
          } else if (event.key === 'ArrowRight' && rows[i]?.hasAttribute('data-group')) rows[i].click();
        }}>
        <div className={styles.search}>
          <Search size={17} />
          <input ref={search} type="search" autoComplete="off" spellCheck={false} name="version" aria-label="Search versions" placeholder="Search versions…"
            value={query} onChange={e => setQuery(e.target.value)} />
          {query ? <button type="button" aria-label="Clear search" onClick={() => {
            setQuery('');
            search.current?.focus();
          }}><X size={15} /></button> : <kbd>Esc</kbd>}
        </div>
        <div className="sr-only" role="status">
          {filter ? `${count} ${count === 1 ? 'match' : 'matches'}` : level + ' version'}
        </div>
        <div key={stack.length} ref={list} className={styles.list}>
          {stack.length > 0 && (
            <button className={styles.back} onClick={() => move(stack.slice(0, -1))}>
              <ArrowLeft size={16} /><span>{stack.length === 1 ? 'All versions' : 'Minor versions'}</span>
            </button>
          )}
          {showLatest &&
            <button data-option onClick={() => choose('latest')} aria-current={selected === 'latest'}>
              <span>Latest</span><span className={styles.detail}>{current}</span>
              {selected === 'latest' && <Check className={styles.check} size={16} />}
            </button>}
          {showNext &&
            <button data-option onClick={() => choose('next')} aria-current={selected === 'next'}>
              <span>Next</span><span className={styles.detail}>Unreleased · master</span>
              {selected === 'next' && <Check className={styles.check} size={16} />}
            </button>}
          {results.length > 0 && <p>{filter ? 'Matching releases' : level + ' version'}</p>}
          {results.map(({label, releases}) => {
            const nested = releases.length > 1;
            const pinned = releases.includes(selected);
            return (
              <button key={label} data-option data-group={nested || undefined} aria-current={pinned}
                onClick={() => nested ? move([...stack, releases]) : choose(releases[0])}>
                <span>{label}</span>
                <span className={styles.detail}>
                  {nested ? `${releases.length} releases` : label !== releases[0] && releases[0]}
                </span>
                {nested ? <ChevronRight size={16} /> : pinned && <Check className={styles.check} size={16} />}
              </button>
            );
          })}
          {!results.length && !showLatest && !showNext && <div className={styles.empty}>No matching releases</div>}
        </div>
      </div>
    </>
  );
}
