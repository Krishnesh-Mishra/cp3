'use client';

import { useEffect, useRef } from 'react';
import chartXkcd from 'chart.xkcd';

// chart.xkcd (https://timqian.com/chart.xkcd) hand-drawn charts, drawn after
// mount into an <svg>. The library sizes the <svg> from its parent element's
// clientWidth, so the wrapper div (not CSS width/height on the svg) controls
// the chart size. Background stays transparent; stroke colour follows the
// site theme (light stroke on dark, dark stroke on light) and the chart is
// redrawn when the theme or the available width changes.

interface ChartProps {
  labels: string[];
  data: number[];
  colors?: string[];
}

function useXkcdChart(kind: 'Bar' | 'Pie', labels: string[], data: number[], colors?: string[]) {
  const ref = useRef<SVGSVGElement | null>(null);
  useEffect(() => {
    const container = ref.current?.parentElement;
    if (!container) return;
    let width = 0;
    const draw = () => {
      const svg = ref.current;
      if (!svg || !container.clientWidth) return;
      width = container.clientWidth;
      svg.innerHTML = '';
      const dark = document.documentElement.classList.contains('dark');
      const options = {
        title: '',
        data: { labels, datasets: [{ data }] },
        options: {
          yTickCount: 3,
          showLegend: false,
          dataColors: colors,
          strokeColor: dark ? '#e8e8e8' : '#191919',
          backgroundColor: 'transparent',
        },
      };
      if (kind === 'Bar') new chartXkcd.Bar(svg, options);
      else
        new chartXkcd.Pie(svg, {
          ...options,
          options: {
            ...options.options,
            innerRadius: 0.55,
          },
        });
    };
    const resize = new ResizeObserver(() => {
      if (width !== container.clientWidth) draw();
    });
    resize.observe(container);
    const observer = new MutationObserver(draw);
    observer.observe(document.documentElement, { attributes: true, attributeFilter: ['class'] });
    return () => {
      resize.disconnect();
      observer.disconnect();
    };
  }, [kind, labels, data, colors]);
  return ref;
}

export function XkcdBar({ labels, data, colors }: ChartProps) {
  const ref = useXkcdChart('Bar', labels, data, colors);
  const maximum = Math.max(1, ...data);
  return (
    <div className="@container mx-auto w-full max-w-[640px]">
      <div className="hidden @xl:block">
        <svg ref={ref} className="block" role="img" aria-label="Benchmark chart" />
      </div>
      <ul className="not-prose space-y-3 text-sm @xl:hidden">
        {labels.map((label, index) => (
          <li key={label}>
            <div className="flex justify-between gap-2">
              <span>{label}</span>
              <span className="tabular-nums">{data[index]}</span>
            </div>
            <div className="mt-1 h-2 rounded bg-fd-muted" aria-hidden="true">
              <div className="h-full rounded" style={{
                width: `${data[index] / maximum * 100}%`,
                backgroundColor: colors?.[0] ?? 'var(--color-fd-primary)',
              }} />
            </div>
          </li>
        ))}
      </ul>
    </div>
  );
}

export function XkcdPie({ labels, data, colors }: ChartProps) {
  const ref = useXkcdChart('Pie', labels, data, colors);
  return (
    <div style={{ width: '100%', maxWidth: 480, margin: '0 auto' }}>
      <svg ref={ref} className="block" role="img" aria-label="Benchmark chart" />
    </div>
  );
}
