'use client';

import { useId, type ReactNode } from 'react';
import { Card } from '@heroui/react/card';
import {
  Bar, BarChart, LabelList, ResponsiveContainer, Tooltip, XAxis, YAxis,
  matchByDataKey, useActiveTooltipLabel, type AnimationInterpolateFn, type BarRectangleItem, type BarShapeProps,
  type CartesianLayout,
} from 'recharts';
import styles from './benchmark-case-results.module.css';

export interface BenchmarkSeries {
  key: string;
  label: string;
  color?: string;
}

export interface BenchmarkRow {
  id: string;
  label: string;
  values: Record<string, number | null | undefined>;
  detail?: ReactNode;
}

interface ChartProps {
  title: string;
  rows: BenchmarkRow[];
  series: BenchmarkSeries[];
  unit?: string;
  subtitle?: string;
  lowerIsBetter?: boolean;
  showValues?: boolean;
  animateWidths?: boolean;
}

const matchImplementation = matchByDataKey('id');

// A new endpoint can change the ranking. Keep each bar beside its new label
// while its width moves from the previous measurement to the new one.
const interpolateWidths: AnimationInterpolateFn<BarRectangleItem, CartesianLayout> = (items, progress) =>
  (items ?? []).flatMap(item => {
    if (item.status === 'removed') return [];
    if (item.status === 'added' || progress === 1) return [item.next];
    const width = item.prev.width + (item.next.width - item.prev.width) * progress;
    return [{ ...item.next, width }];
  });

const colors = ['var(--case-strong)', 'var(--case-medium)', 'var(--case-light)', 'var(--case-faint)'];

type Measurement = { key: string; label: string; color: string; value: number };
type ChartRow = BenchmarkRow & { measurements: Measurement[]; extent: number };

const format = (value: number) => value.toLocaleString('en-US', { maximumFractionDigits: 3 });

function ChartTooltip({ row, unit }: { row: ChartRow; unit: string }) {
  const groups = new Map<number, Measurement[]>();
  for (const item of row.measurements) {
    groups.set(item.value, [...(groups.get(item.value) ?? []), item]);
  }
  return (
    <div className={styles.tooltip}>
      <div className={styles.tooltipTitle}>{row.label}</div>
      {[...groups].map(([value, items]) => (
        <div key={value} className={styles.tooltipRow}>
          <span>
            <span className={styles.dot} style={{ backgroundColor: items[0].color }} />
            {items.map(item => item.label).join(' · ')}
          </span>
          <span className={styles.tooltipVal}>{format(value)} {unit}</span>
        </div>
      ))}
      {row.detail && <div className={styles.tooltipVs}>{row.detail}</div>}
    </div>
  );
}

function LangTick({ x, y, payload, rows }: { rows: BenchmarkRow[]; x?: number; y?: number; payload?: { value: string } }) {
  const lang = String(payload?.value ?? '');
  const isCp3 = lang === 'cp3';
  return (
    <text
      x={x}
      y={y}
      dy="0.35em"
      textAnchor="end"
      fill={isCp3 ? 'var(--case-accent)' : 'var(--color-fd-muted-foreground)'}
      fontSize={11}
      fontWeight={isCp3 ? 650 : 450}
    >
      {rows.find(row => row.id === lang)?.label}
    </text>
  );
}

export function BenchmarkCard({ title, subtitle, children }: { title: string; subtitle?: string; children: ReactNode }) {
  return (
    <Card className={`${styles.root} not-prose`}>
      <Card.Header>
        <Card.Title className="text-xs leading-4">{title}</Card.Title>
        {subtitle && <Card.Description className="text-[11px] leading-4">{subtitle}</Card.Description>}
      </Card.Header>
      <Card.Content>{children}</Card.Content>
    </Card>
  );
}

function MeasurementBar({ x, y, width, height, payload }: BarShapeProps) {
  const clipId = useId();
  // Keep the chart data stable on hover so Recharts preserves the SVG nodes.
  const active = useActiveTooltipLabel();
  const row: ChartRow = payload;
  const radius = Math.min(8, width / 2);
  const scale = row.extent ? width / row.extent : 0;
  const dimmed = active != null && active !== row.id;
  return (
    <g className={dimmed ? `${styles.bar} ${styles.dimmed}` : styles.bar}
      role="img" aria-label={`${row.label}, ${row.measurements.map(m => `${m.label} ${m.value}`).join(', ')}`}>
      <defs>
        <clipPath id={clipId}>
          <rect x={x} y={y} width={width} height={height} rx={radius} />
        </clipPath>
      </defs>
      <g clipPath={`url(#${clipId})`}>
        {row.measurements.map(({ key, color, value }, index) => {
          // Each endpoint is a measured value on the same axis. Only the gap
          // between consecutive endpoints belongs to this segment.
          const start = (row.measurements[index - 1]?.value ?? 0) * scale;
          const end = value * scale;
          return <rect key={key} x={x + start} y={y} width={end - start} height={height} fill={color} />;
        })}
      </g>
      {row.id === 'cp3' && (
        <rect x={x - 3} y={y - 3} width={width + 6} height={height + 6} rx={radius + 3}
          fill="none" stroke="var(--case-accent)" strokeWidth={2} strokeDasharray="1 4" strokeLinecap="round" />
      )}
    </g>
  );
}

export function BenchmarkChart({ title, rows, series, unit = '', subtitle = unit, lowerIsBetter, showValues, animateWidths }: ChartProps) {
  const styled = series.map((item, index) => ({
    ...item,
    color: item.color ?? (series.length === 1 ? 'var(--case-medium)' : colors[index % colors.length]),
  }));
  const data = rows.flatMap(row => {
    const measurements = styled.flatMap(({ key, label, color }) => {
      const value = row.values[key];
      return value != null && Number.isFinite(value) && value >= 0 ? [{ key, label, color, value }] : [];
    }).sort((a, b) => a.value - b.value);
    if (!measurements.length) return [];
    return [{ ...row, measurements, extent: measurements[measurements.length - 1].value }];
  });
  if (!data.length) return null;
  const drawn = styled.filter(item => data.some(row => row.measurements.some(m => m.key === item.key)));

  const primary = drawn[0].key;
  // Show the legend in the same order as the endpoints on the bar.
  drawn.sort((a, b) => colors.indexOf(a.color) - colors.indexOf(b.color));
  if (lowerIsBetter != null) {
    const direction = lowerIsBetter ? 1 : -1;
    data.sort((a, b) => direction * ((a.values[primary] ?? direction * Infinity) - (b.values[primary] ?? direction * Infinity)));
  }
  const cp3 = data.find(row => row.id === 'cp3');
  const grouped = drawn.length > 1;
  const barSize = 24;
  const height = data.length * (barSize + 14);
  const labelValues = showValues ?? !grouped;
  const axisWidth = Math.max(60, ...data.map(row => row.label.length * 6.5 + 14));
  const direction = lowerIsBetter == null ? '' : lowerIsBetter ? 'lower is better' : 'higher is better';
  return (
    <BenchmarkCard title={title} subtitle={[subtitle, direction].filter(Boolean).join(' · ')}>
      {grouped && <div className={styles.chartLegend}>
        <span className={styles.legendItem}>Each color ends at its value</span>
        {drawn.map(item => (
          <span key={item.key} className={styles.legendItem}>
            <span className={styles.dot} style={{ backgroundColor: item.color }} />
            {item.label}
          </span>
        ))}
        {cp3 && <span className={styles.legendItem}>
          <span className={styles.cp3dot} />CP3 row
        </span>}
      </div>}
      <ResponsiveContainer width="100%" height={height}>
        <BarChart data={data} layout="vertical" margin={{ top: 0, right: labelValues ? 58 : 6, bottom: 0, left: 0 }}>
          <XAxis type="number" domain={[0, 'dataMax']} hide />
          <YAxis type="category" dataKey="id" width={axisWidth} tick={<LangTick rows={data} />} tickLine={false} axisLine={false} />
          <Tooltip cursor={false} offset={8} animationDuration={150} animationEasing="ease-out"
            content={({ active, payload }) => active && payload[0] &&
              <ChartTooltip row={payload[0].payload} unit={unit} />} />
          <Bar dataKey="extent" barSize={barSize} shape={MeasurementBar}
            isAnimationActive={animateWidths ? 'auto' : false} animationDuration={360} animationEasing="ease-out"
            animationMatchBy={matchImplementation} animationInterpolateFn={interpolateWidths}>
            {labelValues && <LabelList position="right" offset={8} fontSize={11} fill="var(--color-fd-foreground)"
              formatter={value => format(Number(value))} />}
          </Bar>
        </BarChart>
      </ResponsiveContainer>
    </BenchmarkCard>
  );
}
