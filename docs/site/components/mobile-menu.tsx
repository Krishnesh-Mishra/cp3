'use client';

import { useSearchContext } from 'fumadocs-ui/contexts/search';
import { ThemeSwitch } from 'fumadocs-ui/layouts/shared/slots/theme-switch';
import { ArrowUpRight, BookOpen, Braces, ChartNoAxesColumn, ChevronRight, Search, Tag } from 'lucide-react';
import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useEffect, useId, useRef, useState, type ReactNode } from 'react';
import styles from './mobile-menu.module.css';

type Destination = { title: string; url: string };
const sectionIcons = { Docs: BookOpen, 'API reference': Braces, Benchmarks: ChartNoAxesColumn, Releases: Tag };

export function MobileMenu({ links, active, children, version }: {
  links: Destination[];
  active?: string;
  children?: (close: () => void) => ReactNode;
  version?: ReactNode;
}) {
  const id = useId();
  const panel = useRef<HTMLDialogElement>(null);
  const trigger = useRef<HTMLButtonElement>(null);
  const [open, setOpen] = useState(false);
  const pathname = usePathname();
  const search = useSearchContext();
  const close = () => panel.current?.close();

  useEffect(() => {
    panel.current?.close();
  }, [pathname, search.open]);

  useEffect(() => {
    const mobile = matchMedia(active
      ? '(max-width: 767px), (pointer: coarse) and (max-height: 540px)'
      : '(max-width: 1023px)');
    const dismiss = () => panel.current?.close();
    mobile.addEventListener('change', dismiss);
    return () => mobile.removeEventListener('change', dismiss);
  }, [active]);

  return (
    <>
      <button ref={trigger} type="button" className={styles.toggle} aria-label="Open navigation"
        aria-haspopup="dialog" aria-controls={id} aria-expanded={open}
        onClick={event => {
          const rect = event.currentTarget.getBoundingClientRect();
          const dialog = panel.current!;
          dialog.style.setProperty('--x', rect.left + rect.width / 2 + 'px');
          dialog.style.setProperty('--y', rect.top + rect.height / 2 + 'px');
          dialog.showModal();
          setOpen(true);
        }}>
        <span aria-hidden="true" />
      </button>
      <dialog className={styles.panel} id={id} ref={panel} aria-label="Navigation"
        onClose={async event => {
          if (event.target !== event.currentTarget) return;
          const dialog = event.currentTarget;
          // Keep the page tree visible during the reverse morph.
          await Promise.allSettled(dialog.getAnimations().map(animation => animation.finished));
          if (!dialog.open) setOpen(false);
        }}>
        <div className={styles.top}>
          <button type="button" className={styles.search} aria-haspopup="dialog" onClick={() => {
            close();
            trigger.current?.focus({ preventScroll: true });
            search.setOpenSearch(true);
          }}>
            <Search size={20} aria-hidden="true" />Search
          </button>
          <button type="button" aria-label="Close navigation" className={styles.toggle} onClick={close}>
            <span aria-hidden="true" />
          </button>
        </div>
        <div className={styles.body}>
          <nav aria-label="Site sections" className={active ? styles.parts : styles.links}>
            {links.map(({ title, url }) => {
              const Icon = sectionIcons[title as keyof typeof sectionIcons];
              return (
                <Link key={url} href={url} aria-current={active === title ? 'location' : undefined} onClick={close}>
                  {active && Icon && <Icon size={18} aria-hidden="true" />}
                  {title}
                  {!active && <ChevronRight size={20} aria-hidden="true" />}
                </Link>
              );
            })}
          </nav>
          {open && children?.(close)}
        </div>
        <div className={styles.bottom}>
          <a href="https://github.com/Krishnesh-Mishra/cp3" target="_blank" rel="noreferrer">
            GitHub <ArrowUpRight size={15} aria-hidden="true" />
          </a>
          {open && version}
          <ThemeSwitch />
        </div>
      </dialog>
    </>
  );
}
