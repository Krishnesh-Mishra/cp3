'use client';

import { ArrowLeft, Check, ChevronDown, ChevronRight, Search } from 'lucide-react';
import { useId, useRef, useState } from 'react';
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
  const [stack, setStack] = useState<string[][]>([]);
  const [back, setBack] = useState(false);
  const [query, setQuery] = useState('');
  const group = stack.at(-1) ?? versions;
  const { level, options } = choices(group, stack.length === 0);
  const filter = query.trim().toLowerCase();
  const results = filter ? group.filter(v => v.includes(filter)).map(v => ({label: v, releases: [v]})) : options;
  const active = selected === 'latest' ? current : selected === 'next' ? 'Next' : selected;
  const showNext = !stack.length && 'next unreleased master'.includes(filter);
  const showLatest = !stack.length && (!filter || 'latest'.includes(filter));

  function move(next: string[][]) {
    setBack(next.length < stack.length);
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
          const rect = trigger.current!.getBoundingClientRect();
          panel.current!.style.left = Math.max(10, Math.min(rect.left, document.documentElement.clientWidth - 304)) + 'px';
          panel.current!.style.top = rect.bottom + 8 + 'px';
          setStack([]);
          setBack(false);
          setQuery('');
        }}>
        {active}<ChevronDown size={13} />
      </button>
      <div popover="auto" id={id} ref={panel} role="dialog" aria-label="Documentation version"
        className={styles.panel} onToggle={event => {
          if (event.newState === 'open') search.current?.focus();
        }}
        onKeyDown={event => {
          const rows = Array.from(panel.current!.querySelectorAll<HTMLButtonElement>('[data-option]'));
          const i = rows.indexOf(document.activeElement as HTMLButtonElement);
          if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
            event.preventDefault();
            const index = event.key === 'ArrowDown' ? i + 1 : i < 0 ? rows.length - 1 : i - 1;
            (rows[index] ?? search.current)?.focus();
          } else if (event.key === 'Enter' && event.target === search.current) rows[0]?.click();
          else if (event.key === 'Backspace' && !query && stack.length) move(stack.slice(0,-1));
        }}>
        <div className={styles.search}>
          <Search size={16} />
          <input ref={search} type="search" aria-label="Search versions" placeholder="Search versions…"
            value={query} onChange={e => setQuery(e.target.value)} />
        </div>
        <div key={stack.length} className={styles.list} data-back={back}>
          {stack.length > 0 && <button onClick={() => move(stack.slice(0,-1))}><ArrowLeft size={15} />Back</button>}
          {showLatest &&
            <button data-option onClick={() => choose('latest')} aria-current={selected === 'latest'}>
              Latest <span>{current}</span>{selected === 'latest' && <Check size={16} />}
            </button>}
          {showNext &&
            <button data-option onClick={() => choose('next')} aria-current={selected === 'next'}>
              Next <span>Unreleased · master</span>{selected === 'next' && <Check size={16} />}
            </button>}
          {results.length > 0 && <p aria-live="polite">{filter ? 'Matching releases' : level + ' version'}</p>}
          {results.map(({label, releases}) => {
            const nested = releases.length > 1;
            const pinned = releases.includes(selected);
            return (
              <button key={label} data-option aria-current={pinned}
                onClick={() => nested ? move([...stack, releases]) : choose(releases[0])}>
                {label}
                {nested ? <><span>{releases.length} releases</span><ChevronRight size={15} /></>
                  : <><span>{label !== releases[0] && releases[0]}</span>{pinned && <Check size={16} />}</>}
              </button>
            );
          })}
          {!results.length && !showLatest && !showNext && <div className={styles.empty}>No matching releases</div>}
        </div>
      </div>
    </>
  );
}
