'use client';

import { useEffect } from 'react';

// The docs shell scrolls the article inside its own pane
// (#nd-page [data-slot="scroll-shadow"]), so wheel events over the margins
// around the article do nothing. Forward those (and only those) to the
// article scroller: the sidebar, TOC, and nested scrollers inside the
// article (code blocks) keep their native scrolling.
export function WheelForward() {
  useEffect(() => {
    const onWheel = (e: WheelEvent) => {
      if (e.ctrlKey) return; // pinch-zoom gesture, not scrolling
      const target = e.target as Element | null;
      if (!target || typeof target.closest !== 'function') return;
      if (target.closest('#nd-sidebar, .docs-toc-rail, .docs-sidebar-drawer, [role="dialog"], dialog')) return;
      const scroller = document.querySelector<HTMLElement>('#nd-page [data-slot="scroll-shadow"]');
      if (!scroller || scroller.scrollHeight <= scroller.clientHeight) return;
      if (target.closest('[data-slot="scroll-shadow"]') === scroller) return;
      const unit = e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? scroller.clientHeight : 1;
      const delta = (e.deltaY !== 0 ? e.deltaY : e.shiftKey ? e.deltaX : 0) * unit;
      if (delta) scroller.scrollTop += delta;
    };
    document.addEventListener('wheel', onWheel, { passive: true });
    return () => document.removeEventListener('wheel', onWheel);
  }, []);
  return null;
}
