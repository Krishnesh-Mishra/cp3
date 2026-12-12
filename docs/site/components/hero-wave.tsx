'use client';

import { useEffect, useRef } from 'react';
import styles from '@/app/home.module.css';

// Draw once at the rendered size. The dots are dense at each fold and
// become smaller as they approach the reading area.
export function HeroWave() {
  const ref = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = ref.current;
    const context = canvas?.getContext('2d');
    if (!canvas || !context) return;

    const observer = new ResizeObserver(([{ contentRect: { width, height } }]) => {
      if (!width || !height) return;
      const scale = Math.min(2, window.devicePixelRatio);
      canvas.width = Math.round(width * scale);
      canvas.height = Math.round(height * scale);
      context.scale(scale, scale);
      context.fillStyle = '#998046';

      const compact = width < 760;
      const spacing = compact ? 7 : 9;
      const rows = compact ? 19 : 32;
      const span = Math.min(width * .46, 970);

      for (const side of [-1, 1]) {
        for (let row = 0; row <= rows; row++) {
          const v = row / rows;
          for (let col = 0; col * spacing < span; col++) {
            const u = col * spacing / span;
            const x = side === -1 ? u * span : width - u * span;
            const phase = (u * 1.45 + v * .75) * Math.PI + side * .48;
            const fold = .16 * Math.sin(phase) * (1 - u);
            const y = height * (.26 + .52 * u + (v - .5) * .44 + fold);
            const clearance = Math.abs(x - width / 2) / width;
            const fade = Math.max(0, Math.min(1, (clearance - (compact ? .31 : .15)) * 5));
            const depth = Math.sin(Math.PI * v) * fade;
            context.globalAlpha = depth * (compact ? .20 : .37);
            context.beginPath();
            context.arc(x, y, .55 + .68 * depth, 0, Math.PI * 2);
            context.fill();
          }
        }
      }
    });
    observer.observe(canvas);
    return () => observer.disconnect();
  }, []);

  return <canvas className={styles.wave} aria-hidden="true" ref={ref} />;
}
