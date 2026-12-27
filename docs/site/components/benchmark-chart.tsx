'use client';

import { useState, type ReactNode } from 'react';
import { Bar, BarChart, Cell, LabelList, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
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
  delay?: number;
  showValues?: boolean;
}

const fmt = (v: number | undefined, digits = 2): string =>
  v == null ? '—' : v.toLocaleString('en-US', { maximumFractionDigits: digits });

const colors = ['var(--case-mid)', 'var(--case-light)', 'var(--case-p95)', 'var(--color-fd-muted-foreground)'];

function ChartTooltip({ row, series, unit }: { row: BenchmarkRow; series: BenchmarkSeries[]; unit: string }) {
  const groups = new Map<number, BenchmarkSeries[]>();
  for (const item of series) {
    const value = row.values[item.key];
    if (value != null && Number.isFinite(value)) groups.set(value, [...(groups.get(value) ?? []), item]);
  }
  return (
    <div className={styles.tooltip}>
      <div className={styles.tooltipTitle}>
        {row.label}
        {row.id === 'cp3' && <span className={styles.badge}>CP3</span>}
      </div>
      {[...groups].map(([value, items]) => (
        <div key={value} className={styles.tooltipRow}>
          <span>
            <span className={styles.dot} style={{ backgroundColor: row.id === 'cp3' ? 'var(--case-accent)' : items[0].color }} />
            {items.map(item => item.label).join(' · ')}
          </span>
          <span className={styles.tooltipVal}>{fmt(value, 3)} {unit}</span>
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
      fontSize={12.5}
      fontWeight={isCp3 ? 650 : 450}
    >
      {rows.find(row => row.id === lang)?.label}
    </text>
  );
}

export function BenchmarkCard({ title, subtitle, headline, delay, children }: { title: string; subtitle: string; headline?: string; delay: number; children: ReactNode }) {
  return (
    <figure className={`${styles.root} ${styles.card} not-prose`} style={{ animationDelay: `${delay}ms` }}>
      <div className={styles.headRow}>
        <figcaption>
          <span className={styles.title}>{title}</span>
          <span className={styles.sub}>{subtitle}</span>
        </figcaption>
        {headline && <span className={styles.headline}>{headline}</span>}
      </div>
      {children}
    </figure>
  );
}

function headlineFor(rows: BenchmarkRow[], key: string, unit: string, lowerIsBetter?: boolean) {
  const value = rows.find(row => row.id === 'cp3')?.values[key];
  if (value == null || !Number.isFinite(value) || lowerIsBetter == null) return;
  const headline = `CP3 ${fmt(value)} ${unit}`;
  const others = rows.flatMap(row => {
    const number = row.values[key];
    return row.id !== 'cp3' && number != null && Number.isFinite(number) ? [number] : [];
  });
  if (!others.length) return headline;
  const best = lowerIsBetter ? Math.min(...others) : Math.max(...others);
  const rank = lowerIsBetter ? 'lowest' : 'highest';
  if (lowerIsBetter ? value <= best : value >= best) return `${headline} · ${rank}`;
  return best === 0 ? headline : `${headline} · ${(value / best).toFixed(2)}× the ${rank}`;
}

// The tooltip keeps exact values, including ties. Bar labels compare each series to CP3.
function InsideDelta(props: Record<string, unknown>) {
  const x = Number(props.x ?? 0);
  const y = Number(props.y ?? 0);
  const width = Number(props.width ?? 0);
  const height = Number(props.height ?? 0);
  const value = props.value as number | undefined;
  const payload = props.payload as BenchmarkRow | undefined;
  const cp3Val = props.cp3Val as number | undefined;
  const darkText = props.darkText as boolean | undefined;
  if (cp3Val == null || cp3Val === 0 || value == null || !payload || payload.id === 'cp3') return null;
  const label = `${Number((Number(value) / cp3Val).toFixed(2))}×`;
  const wide = width >= 48;
  return (
    <text
      x={wide ? x + width - 8 : x + width + 6}
      y={y + height / 2}
      dy="0.35em"
      textAnchor={wide ? 'end' : 'start'}
      fontSize={12}
      fontWeight={600}
      fill={wide ? (darkText ? 'var(--color-fd-foreground)' : 'var(--color-fd-background)') : 'var(--color-fd-muted-foreground)'}
    >
      {label}
    </text>
  );
}

export function BenchmarkChart({ title, rows, series, unit = '', subtitle = unit, lowerIsBetter, delay = 0, showValues }: ChartProps) {
  const [active, setActive] = useState<string | null>(null);
  const data = rows.map(row => {
    // Keep all measurements for the tooltip while drawing each distinct value once.
    const seen = new Set<number>();
    const bars: Record<string, number> = {};
    for (const item of series) {
      const value = row.values[item.key];
      if (value == null || !Number.isFinite(value) || seen.has(value)) continue;
      seen.add(value);
      bars[item.key] = value;
    }
    return { ...row, bars };
  }).filter(row => Object.keys(row.bars).length > 0);
  const styled = series.map((item, index) => ({ ...item, color: item.color ?? colors[index % colors.length] }));
  const drawn = styled.filter(item => data.some(row => row.bars[item.key] != null));
  if (!drawn.length) return null;

  const primary = drawn[0].key;
  if (lowerIsBetter != null) {
    const direction = lowerIsBetter ? 1 : -1;
    data.sort((a, b) => direction * ((a.bars[primary] ?? direction * Infinity) - (b.bars[primary] ?? direction * Infinity)));
  }
  const cp3 = data.find(row => row.id === 'cp3');
  const grouped = drawn.length > 1;
  const height = grouped ? Math.max(210, data.length * (drawn.length * 12 + 26)) : Math.max(180, data.length * 40 + 24);
  const axisWidth = Math.max(72, ...data.map(row => row.label.length * 7 + 12));
  const direction = lowerIsBetter == null ? '' : lowerIsBetter ? 'lower is better' : 'higher is better';
  return (
    <BenchmarkCard title={title} subtitle={[subtitle, direction].filter(Boolean).join(' · ')}
      headline={headlineFor(data, primary, unit, lowerIsBetter)} delay={delay}>
      {grouped && <div className={styles.legend} aria-hidden="true">
        {drawn.map(item => (
          <span key={item.key} className={styles.legendItem}>
            <span className={styles.dot} style={{ backgroundColor: item.color }} />
            {item.label}
          </span>
        ))}
        {cp3 && <span className={styles.legendItem}>
          <span className={`${styles.dot} ${styles.cp3dot}`} />CP3 row
        </span>}
      </div>}
      <ResponsiveContainer width="100%" height={height}>
        <BarChart data={data} layout="vertical" margin={{ top: 2, right: 64, bottom: 0, left: 4 }}
          barCategoryGap={grouped ? '36%' : '34%'} barGap={3}
          onMouseMove={state => setActive(state?.activeLabel != null ? String(state.activeLabel) : null)}
          onMouseLeave={() => setActive(null)}>
          <XAxis type="number" hide />
          <YAxis type="category" dataKey="id" width={axisWidth} tick={<LangTick rows={data} />} tickLine={false} axisLine={false} />
          <Tooltip cursor={{ fill: 'var(--color-fd-border)', opacity: 0.18 }}
            content={({ active, payload }) => active && payload[0] &&
              <ChartTooltip row={payload[0].payload} series={styled} unit={unit} />} />
          {drawn.map((item, index) => (
            <Bar key={item.key} dataKey={`bars.${item.key}`} name={item.label} fill={item.color}
              barSize={grouped ? 12 : 15} background={{ fill: 'var(--case-track)' }}
              animationDuration={900} animationBegin={index * 80} animationEasing="ease-out">
              {data.map(row => (
                <Cell key={row.id} fill={row.id === 'cp3' ? 'var(--case-accent)' : item.color}
                  fillOpacity={active && row.id !== active ? (grouped ? 0.22 : 0.3) : 1} />
              ))}
              {showValues ? (
                <LabelList position="right" fontSize={12} fill="var(--color-fd-foreground)" />
              ) : cp3 && (
                <LabelList dataKey={`bars.${item.key}`} content={props => (
                  <InsideDelta {...props} cp3Val={cp3.values[item.key]} darkText={item.color === 'var(--case-light)' || item.color === 'var(--case-bar)'} />
                )} />
              )}
            </Bar>
          ))}
        </BarChart>
      </ResponsiveContainer>
    </BenchmarkCard>
  );
}
