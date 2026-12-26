'use client';

import { ArrowLeft, ChevronDown, ChevronRight, ChevronUp, X } from 'lucide-react';
import { useEffect, useId, useLayoutEffect, useRef, useState } from 'react';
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

export function VersionPicker({ path, selected, mobile = false }: { path: string; selected: string; mobile?: boolean }) {
  const id = useId();
  const router = useRouter();
  const trigger = useRef<HTMLButtonElement>(null);
  const panel = useRef<HTMLDialogElement>(null);
  const [stack, setStack] = useState<string[][]>([]);
  const [back, setBack] = useState(false);
  const group = stack.at(-1) ?? versions;
  const root = stack.length === 0;
  const options = choices(group, root);
  const active = selected === 'latest' ? current : selected === 'next' ? 'Next' : selected;

  useLayoutEffect(() => {
    if (panel.current?.open) panel.current.querySelector<HTMLButtonElement>('[data-option]')?.focus();
  }, [stack]);

  function position() {
    const rect = trigger.current!.getBoundingClientRect();
    const dialog = panel.current!;
    const viewport = document.documentElement.clientWidth;
    const width = mobile ? Math.min(400, viewport - 32) : Math.min(216, viewport - 16);
    const left = mobile ? (viewport - width) / 2 : Math.max(8, Math.min(rect.left - 8, viewport - width - 8));
    const top = Math.max(4, rect.top - 4);
    dialog.style.left = left + 'px';
    dialog.style.top = mobile ? 'auto' : top + 'px';
    dialog.style.bottom = mobile ? Math.max(4, window.innerHeight - rect.bottom - 4) + 'px' : 'auto';
    dialog.style.width = width + 'px';
    dialog.style.setProperty('--start-x', rect.left - left + 'px');
    dialog.style.setProperty('--start-y', mobile ? 'calc(100% - var(--start-height) - 4px)' : rect.top - top + 'px');
    dialog.style.setProperty('--start-width', rect.width + 'px');
    dialog.style.setProperty('--start-height', rect.height + 'px');
  }

  useEffect(() => {
    const resize = () => {
      if (panel.current?.open) position();
    };
    window.addEventListener('resize', resize);
    return () => window.removeEventListener('resize', resize);
  }, [mobile]);

  function open() {
    position();
    setStack([]);
    setBack(false);
    panel.current!.showModal();
  }

  function move(next: string[][]) {
    setBack(next.length < stack.length);
    setStack(next);
  }
  function choose(version: string) {
    panel.current?.close();
    const href = destination(path, version);
    router.push(href + (href.endsWith(path) ? window.location.hash : ''));
  }
  return (
    <>
      <button ref={trigger} type="button" aria-controls={id} className={styles.trigger} title={selected === 'latest' ? 'Latest release' : selected === 'next' ? 'Unreleased documentation from master' : 'Pinned release'}
        aria-label={'Documentation version ' + active} aria-haspopup="dialog"
        onClick={open}>
        {active}{mobile ? <ChevronUp size={16} /> : <ChevronDown size={13} />}
      </button>
      <dialog id={id} ref={panel} aria-label="Documentation version"
        className={styles.panel} data-mobile={mobile}
        onClick={event => {
          if (event.target !== event.currentTarget) return;
          const bounds = event.currentTarget.getBoundingClientRect();
          if (event.clientX < bounds.left || event.clientX > bounds.right ||
              event.clientY < bounds.top || event.clientY > bounds.bottom) {
            event.currentTarget.close();
          }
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
          <span>{active}</span><span>Currently viewing</span>
          {mobile && <button type="button" aria-label="Close version picker" onClick={() => panel.current?.close()}>
            <X size={18} aria-hidden="true" />
          </button>}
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
      </dialog>
    </>
  );
}
