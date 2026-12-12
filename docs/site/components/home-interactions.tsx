'use client';

import { useEffect } from 'react';
import styles from '@/app/home.module.css';

type Axis = { value: number; velocity: number; target: number };
const axis = (): Axis => ({ value: 0, velocity: 0, target: 0 });

// Critically damped motion preserves velocity across sudden direction changes.
// Integrating the elapsed time keeps the feel consistent at different refresh rates.
function advance(a: Axis, seconds: number) {
  const frequency = 17;
  const delta = a.value - a.target;
  const slope = a.velocity + frequency * delta;
  const decay = Math.exp(-frequency * seconds);
  a.value = a.target + (delta + slope * seconds) * decay;
  a.velocity = (a.velocity - frequency * slope * seconds) * decay;
  return Math.abs(a.value - a.target) < .005 && Math.abs(a.velocity) < .05;
}

// Share pointer feedback across the homepage without re-rendering on movement.
// Only free-standing controls move. Segmented controls keep a fixed hit area.
export function HomeInteractions() {
  useEffect(() => {
    const root = document.getElementById('nd-home-layout');
    if (!root) return;
    const motion = matchMedia('(prefers-reduced-motion: no-preference)');
    const fine = matchMedia('(hover: hover) and (pointer: fine)');
    const magnetic = `.${styles.actions} a, .${styles.copy}`;
    const springs = new Map<HTMLElement, { x: Axis; y: Axis }>();
    let frame = 0;
    let last = 0;

    function tick(now: number) {
      const seconds = Math.max(0, (now - last) / 1000);
      last = now;
      frame = 0;
      for (const [button, { x, y }] of springs) {
        const doneX = advance(x, seconds);
        const doneY = advance(y, seconds);
        if (doneX && doneY && !x.target && !y.target) {
          button.style.removeProperty('translate');
          springs.delete(button);
          continue;
        }
        button.style.translate = `${x.value}px ${y.value}px`;
        if (!doneX || !doneY) frame ||= requestAnimationFrame(tick);
      }
    }

    function start() {
      if (frame || !springs.size) return;
      last = performance.now();
      frame = requestAnimationFrame(tick);
    }

    function release() {
      for (const { x, y } of springs.values()) x.target = y.target = 0;
      start();
    }

    function reset() {
      cancelAnimationFrame(frame);
      frame = 0;
      for (const button of springs.keys()) button.style.removeProperty('translate');
      springs.clear();
    }

    function move(event: PointerEvent) {
      if (!fine.matches || !motion.matches || event.pointerType !== 'mouse') return;
      const target = event.target instanceof Element ? event.target.closest<HTMLElement>(magnetic) : null;
      release();
      if (!target) return;
      const spring = springs.get(target) ?? { x: axis(), y: axis() };
      const rect = target.getBoundingClientRect();
      // Measure from the resting centre and limit total travel to two pixels.
      const x = 2 * (event.clientX - rect.left + spring.x.value) / rect.width - 1;
      const y = 2 * (event.clientY - rect.top + spring.y.value) / rect.height - 1;
      const strength = 2 / Math.max(1, Math.hypot(x, y));
      spring.x.target = x * strength;
      spring.y.target = y * strength;
      springs.set(target, spring);
      start();
    }

    function ripple(event: MouseEvent) {
      if (!motion.matches || event.button !== 0 || !(event.target instanceof Element)) return;
      // Start on contact so navigation never has to wait for feedback.
      // A keyboard activation sends a click with no preceding pointer event.
      if (event.type === 'click' && event.detail !== 0) return;
      const button = event.target.closest<HTMLElement>(`.${styles.actions} a, section button`);
      if (!button || button.classList.contains(styles.copy)) return;
      const rect = button.getBoundingClientRect();
      const x = event.type === 'pointerdown' ? event.clientX - rect.left : rect.width / 2;
      const y = event.type === 'pointerdown' ? event.clientY - rect.top : rect.height / 2;
      button.animate([
        { clipPath: `circle(0px at ${x}px ${y}px)`, opacity: .18 },
        { clipPath: `circle(${Math.hypot(rect.width, rect.height)}px at ${x}px ${y}px)`, opacity: 0 },
      ], { duration: 440, easing: 'cubic-bezier(.2,.75,.3,1)', pseudoElement: '::after' });
    }

    root.addEventListener('pointermove', move);
    root.addEventListener('pointerleave', release);
    window.addEventListener('scroll', release, { passive: true });
    window.addEventListener('blur', release);
    root.addEventListener('pointerdown', ripple);
    root.addEventListener('click', ripple);
    motion.addEventListener('change', reset);
    return () => {
      reset();
      root.removeEventListener('pointermove', move);
      root.removeEventListener('pointerleave', release);
      window.removeEventListener('scroll', release);
      window.removeEventListener('blur', release);
      root.removeEventListener('pointerdown', ripple);
      root.removeEventListener('click', ripple);
      motion.removeEventListener('change', reset);
    };
  }, []);

  return null;
}
