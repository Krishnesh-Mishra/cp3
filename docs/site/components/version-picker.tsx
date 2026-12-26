'use client';

import { ArrowLeft, ChevronDown, ChevronRight } from 'lucide-react';
import { useId, useLayoutEffect, useRef, useState } from 'react';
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
      return [...groups].map(([prefix, releases]) => ({
        label: prefix + '.x'.repeat(3 - depth), releases,
      }));
    }
  }
  throw new Error('No published versions');
}

export function VersionPicker({ path, selected }: { path: string; selected: string }) {
  const id = useId();
  const router = useRouter();
  const trigger = useRef<HTMLButtonElement>(null);
  const panel = useRef<HTMLDivElement>(null);
  const [stack, setStack] = useState<string[][]>([]);
  const [back, setBack] = useState(false);
  const group = stack.at(-1) ?? versions;
  const root = stack.length === 0;
  const options = choices(group, root);
  const active = selected === 'latest' ? current : selected === 'next' ? 'Next' : selected;

  function focusFirst() {
    panel.current?.querySelector('button')?.focus();
  }

  useLayoutEffect(() => {
    if (panel.current?.matches(':popover-open')) focusFirst();
  }, [stack]);

  function open() {
    const rect = trigger.current!.getBoundingClientRect();
    const dialog = panel.current!;
    const width = Math.min(224, document.documentElement.clientWidth - 16);
    const left = Math.max(8, Math.min(rect.left - 8, document.documentElement.clientWidth - width - 8));
    const top = Math.max(4, rect.top - 4);
    dialog.style.left = left + 'px';
    dialog.style.top = top + 'px';
    dialog.style.width = width + 'px';
    dialog.style.setProperty('--start-x', rect.left - left + 'px');
    dialog.style.setProperty('--start-y', rect.top - top + 'px');
    dialog.style.setProperty('--start-width', rect.width + 'px');
    dialog.style.setProperty('--start-height', rect.height + 'px');
    setStack([]);
    setBack(false);
  }

  function move(next: string[][]) {
    setBack(next.length < stack.length);
    setStack(next);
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
        onClick={open}>
        {active}<ChevronDown size={13} />
      </button>
      <div popover="auto" id={id} ref={panel} role="dialog" aria-label="Documentation version"
        className={styles.panel}
        onToggle={event => {
          if (event.newState === 'open') focusFirst();
        }}
        onKeyDown={event => {
          const rows = Array.from(panel.current!.querySelectorAll<HTMLButtonElement>('[data-option]'));
          const i = rows.indexOf(document.activeElement as HTMLButtonElement);
          if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
            event.preventDefault();
            const index = event.key === 'ArrowDown' ? i + 1 : i < 0 ? rows.length - 1 : i - 1;
            rows[(index + rows.length) % rows.length]?.focus();
          } else if (event.key === 'Backspace' && !root) move(stack.slice(0,-1));
        }}>
        <div className={styles.current}>
          <strong>{active}</strong><span>Currently viewing</span>
        </div>
        <div key={stack.length} className={styles.list} data-back={back} data-root={root}>
          {root ? <>
            <button data-option onClick={() => choose('next')} aria-current={selected === 'next'}>
              <span>Next</span><span>Unreleased · master</span>
            </button>
            <button data-option onClick={() => choose('latest')} aria-current={selected === 'latest'}>
              <span>Latest</span><span>{current}</span>
            </button>
          </> : <button data-option onClick={() => move(stack.slice(0,-1))}><ArrowLeft size={15} /><span>Back</span></button>}
          {options.map(({label, releases}) => {
            const nested = releases.length > 1;
            return (
              <button key={label} data-option aria-current={releases.includes(selected)}
                onClick={() => nested ? move([...stack, releases]) : choose(releases[0])}>
                <span>{label}</span>
                {nested ? <><span>{releases.length} releases</span><ChevronRight size={15} /></>
                  : label !== releases[0] && <span>{releases[0]}</span>}
              </button>
            );
          })}
        </div>
      </div>
    </>
  );
}
