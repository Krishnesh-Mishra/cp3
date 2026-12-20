'use client';

import { ArrowLeft, ArrowRight } from 'lucide-react';
import Link from 'next/link';
import { useEffect, useRef, useState, type ReactNode } from 'react';
import styles from '@/app/home.module.css';

export function OptimizationList({ children }: { children: ReactNode }) {
  const section = useRef<HTMLElement>(null);
  const panel = useRef<HTMLDivElement>(null);
  const list = useRef<HTMLDivElement>(null);
  const progress = useRef<HTMLSpanElement>(null);
  const move = useRef<(direction: number) => void>(() => {});
  const [atStart, setAtStart] = useState(true);
  const [atEnd, setAtEnd] = useState(false);

  useEffect(() => {
    const area = section.current!;
    const sticky = panel.current!;
    const el = list.current!;
    const bar = progress.current!;
    const motion = matchMedia('(prefers-reduced-motion: no-preference)');
    let distance = 0;
    let pinned = false;
    let offset = 0;
    let lastLeft = 0;
    const position = () => offset - area.getBoundingClientRect().top - area.clientTop;
    const clamp = (x: number) => Math.min(distance, Math.max(0, x));

    function update(left: number) {
      setAtStart(left <= 1);
      setAtEnd(left >= distance - 1);
      bar.style.transform = `scaleX(${(el.clientWidth + left) / el.scrollWidth})`;
    }

    // The space below the sticky panel is exactly the horizontal overflow.
    // Use normal document scrolling in both directions, including fast flings.
    function onPageScroll() {
      if (!pinned) return;
      const left = clamp(position());
      if (Math.abs(left - lastLeft) < .5) return;
      el.scrollLeft = left;
      lastLeft = el.scrollLeft;
      update(lastLeft);
    }

    // Keep a direct swipe, keyboard focus or trackpad pan in sync with the page.
    function onPan() {
      if (el.scrollLeft === lastLeft) return;
      lastLeft = el.scrollLeft;
      update(lastLeft);
      if (!pinned) return;
      const y = position();
      if (y >= -1 && y <= distance + 1) {
        window.scrollBy({ top: clamp(lastLeft) - y, behavior: 'instant' });
      }
    }

    function measure() {
      distance = el.scrollWidth - el.clientWidth;
      offset = parseFloat(getComputedStyle(sticky).top);
      pinned = motion.matches && distance > 0 && sticky.offsetHeight + offset <= window.innerHeight + 1;
      area.toggleAttribute('data-pinned', pinned);
      area.style.setProperty('--travel', pinned ? `${distance}px` : '0px');
      lastLeft = el.scrollLeft;
      onPageScroll();
      update(lastLeft);
    }

    move.current = direction => {
      const [first, second] = el.children;
      if (!second) return;
      const step = second.getBoundingClientRect().left - first.getBoundingClientRect().left;
      const target = clamp((Math.round(el.scrollLeft / step) + direction) * step);
      if (pinned) window.scrollBy({ top: target - position(), behavior: 'smooth' });
      else el.scrollTo({ left: target });
    };

    const observer = new ResizeObserver(measure);
    observer.observe(el);
    observer.observe(sticky);
    motion.addEventListener('change', measure);
    window.addEventListener('resize', measure);
    window.addEventListener('scroll', onPageScroll, { passive: true });
    el.addEventListener('scroll', onPan, { passive: true });
    measure();
    return () => {
      observer.disconnect();
      motion.removeEventListener('change', measure);
      window.removeEventListener('resize', measure);
      window.removeEventListener('scroll', onPageScroll);
      el.removeEventListener('scroll', onPan);
    };
  }, []);

  return (
    <section className={styles.optimizations} aria-labelledby="optimizations-heading" ref={section}>
      <div className={styles.optimizationPanel} ref={panel}>
        <h2 id="optimizations-heading">Where the speed comes from.</h2>
        <div className={styles.optimizationFrame}>
          <div className={styles.optimizationList} id="optimization-examples" ref={list}>
            {children}
          </div>
          <div className={styles.optimizationControls}>
            <Link className={styles.more} href="/internal-engineering/06-optimization-inventory">
              All optimizations <ArrowRight size={16} />
            </Link>
            <span className={styles.optimizationProgress} aria-hidden="true"><span ref={progress} /></span>
            <button type="button" aria-label="Previous optimization" aria-controls="optimization-examples"
              onClick={() => move.current(-1)} disabled={atStart}>
              <ArrowLeft size={18} />
            </button>
            <button type="button" aria-label="Next optimization" aria-controls="optimization-examples"
              onClick={() => move.current(1)} disabled={atEnd}>
              <ArrowRight size={18} />
            </button>
          </div>
        </div>
      </div>
    </section>
  );
}
