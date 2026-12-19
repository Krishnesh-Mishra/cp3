'use client';

import { useState, type ReactNode } from 'react';
import { Bar, BarChart, Cell, LabelList, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
import styles from './benchmark-case-results.module.css';

// Injected into every generated benchmark case page (see
// scripts/generate-benchmarks.mjs): rows are parsed from the latest recorded
// result in benchmarks/custom/results.md at generation time, so charts/table always
// match the raw result block below them. Timing metrics (Median/Best/P50/
// P95) share one grouped chart with equal values collapsed to a single bar;
// RSS gets its own chart titled "Max RAM Consumption". CV%, binary size,
// req/s, OK/run, errors and boot time appear in the table only.
// Style: Apple-like restraint — square bars, no gridlines, direct value
// labels, gray context series with CP3 in blue accent — with the home page's
// easing/entrance/hover micro-interactions (see the module CSS).

export interface CaseRow {
  lang: string;
  kind: 'baseline' | 'faster' | 'slower' | 'none' | 'failed';
  x: number | null;
  note?: string;
  medianMs?: number;
  bestMs?: number;
  p50Ms?: number;
  p95Ms?: number;
  bootMs?: number;
  okRun?: string;
  reqPerSec?: number;
  cv?: number;
  rpsCv?: number;
  errors?: number;
  rss?: number;
  binKiB?: number;
}

type ChartRow = CaseRow & { _timing?: Record<string, number> };
type TimingKey = 'medianMs' | 'bestMs' | 'p50Ms' | 'p95Ms';

const TIMING_SERIES: { key: TimingKey; label: string; cssVar: string }[] = [
  { key: 'medianMs', label: 'Median', cssVar: 'var(--case-mid)' },
  { key: 'bestMs', label: 'Best', cssVar: 'var(--case-light)' },
  { key: 'p50Ms', label: 'P50', cssVar: 'var(--case-mid)' },
  { key: 'p95Ms', label: 'P95', cssVar: 'var(--case-p95)' },
];

const SERIES_COLORS: Record<string, string> = Object.fromEntries(TIMING_SERIES.map((s) => [s.label, s.cssVar]));

// results.md language tokens are lowercase ids; display names are proper nouns
const LANG_LABELS: Record<string, string> = {
  cp3: 'CP3',
  cpp: 'C++',
  rust: 'Rust',
  go: 'Go',
  js: 'JS',
  'js-fastify': 'Fastify',
  java: 'Java',
  python: 'Python',
  goose: 'Goose',
  dotnet: '.NET',
};

const langLabel = (lang: string): string =>
  LANG_LABELS[lang] ?? (lang ? lang.charAt(0).toUpperCase() + lang.slice(1) : lang);

const fmt = (v: number | undefined, digits = 2): string =>
  v == null ? '—' : v.toLocaleString('en-US', { maximumFractionDigits: digits });

function vsText(r: CaseRow): { text: string; className?: string } {
  if (r.note) return { text: r.note, className: styles.noteCell };
  if (r.kind === 'failed') return { text: 'build failed', className: styles.muted };
  if (r.kind === 'baseline') return { text: 'baseline', className: styles.muted };
  if (r.kind === 'none') return { text: 'no run', className: styles.muted };
  return { text: `${r.x}× ${r.kind}`, className: r.kind === 'faster' ? styles.faster : styles.slower };
}

interface TooltipEntry {
  name: string;
  value: number;
  color?: string;
  payload?: ChartRow;
}

function CaseTooltip({ active, payload, label, unit }: { active?: boolean; payload?: TooltipEntry[]; label?: string; unit: string }) {
  if (!active || !payload?.length) return null;
  const row = payload[0]?.payload;
  const vs = row ? vsText(row) : null;
  // timing rows carry every recorded timing value; equal values (single-run
  // cases where Median = Best = P95) collapse into one line, matching the chart
  const grouped: { labels: string; value: number; color: string }[] = [];
  if (row?._timing) {
    const byValue = new Map<number, string[]>();
    for (const [name, v] of Object.entries(row._timing)) {
      byValue.set(v, [...(byValue.get(v) ?? []), name]);
    }
    for (const [value, names] of byValue) {
      grouped.push({ labels: names.join(' · '), value, color: label === 'cp3' ? 'var(--case-accent)' : (SERIES_COLORS[names[0]] ?? 'var(--case-mid)') });
    }
  }
  const lines = grouped.length ? grouped : payload.map((p) => ({ labels: p.name, value: Number(p.value), color: p.color ?? 'var(--case-mid)' }));
  return (
    <div className={styles.tooltip}>
      <div className={styles.tooltipTitle}>
        {label ? langLabel(label) : label}
        {label === 'cp3' && <span className={styles.badge}>CP3</span>}
      </div>
      {lines.map((l) => (
        <div key={l.labels} className={styles.tooltipRow}>
          <span>
            <span className={styles.dot} style={{ backgroundColor: l.color }} />
            {l.labels}
          </span>
          <span className={styles.tooltipVal}>
            {fmt(l.value)} {unit}
          </span>
        </div>
      ))}
      {vs && row?.kind !== 'baseline' && (
        <div className={`${styles.tooltipVs} ${vs.className ?? ''}`}>{vs.text}</div>
      )}
    </div>
  );
}

function LangTick({ x, y, payload }: { x?: number; y?: number; payload?: { value: string } }) {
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
      {langLabel(lang)}
    </text>
  );
}

function Card({ title, subtitle, headline, delay, children }: { title: string; subtitle: string; headline?: string; delay: number; children: ReactNode }) {
  return (
    <figure className={styles.card} style={{ animationDelay: `${delay}ms` }}>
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

function headlineFor(rows: CaseRow[], key: TimingKey | 'rss', unit: string): string | undefined {
  const cp3 = rows.find((r) => r.lang === 'cp3');
  const cp3Val = cp3?.[key];
  if (cp3Val == null) return undefined;
  const otherMin = Math.min(...rows.filter((r) => r.lang !== 'cp3' && r[key] != null).map((r) => r[key] as number));
  if (!Number.isFinite(otherMin)) return `CP3 ${fmt(cp3Val)} ${unit}`;
  if (cp3Val <= otherMin) return `CP3 ${fmt(cp3Val)} ${unit} · lowest`;
  return `CP3 ${fmt(cp3Val)} ${unit} · ${(cp3Val / otherMin).toFixed(2)}× the lowest`;
}

// Relative-to-CP3 multiplier label drawn inside the end of each bar
// (falling back to just outside when the bar is too short to fit it).
// CP3's own bar carries no label — 1× is understood.
function InsideDelta(props: Record<string, unknown>) {
  const x = Number(props.x ?? 0);
  const y = Number(props.y ?? 0);
  const width = Number(props.width ?? 0);
  const height = Number(props.height ?? 0);
  const value = props.value as number | undefined;
  const payload = props.payload as CaseRow | undefined;
  const cp3Val = props.cp3Val as number | undefined;
  const darkText = props.darkText as boolean | undefined;
  if (cp3Val == null || cp3Val === 0 || value == null || !payload || payload.lang === 'cp3') return null;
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

function TimingChart({ rows, delay }: { rows: CaseRow[]; delay: number }) {
  const series = TIMING_SERIES.filter((s) => rows.some((r) => r[s.key] != null));
  const [active, setActive] = useState<string | null>(null);
  if (!series.length) return null;
  // collapse equal timing values per language (e.g. Median = Best = P95 on
  // single-run cases) into one bar; the full set rides along for the tooltip
  const chartData: ChartRow[] = rows
    .filter((r) => series.some((s) => r[s.key] != null))
    .map((r) => {
      const o: ChartRow = { ...r };
      const timing: Record<string, number> = {};
      for (const s of series) {
        const v = r[s.key];
        if (v != null) timing[s.label] = v;
      }
      o._timing = timing;
      const anchor = r.medianMs ?? r.p50Ms;
      if (anchor != null) {
        if (o.bestMs != null && o.bestMs === anchor) delete o.bestMs;
        if (o.p95Ms != null && (o.p95Ms === anchor || o.p95Ms === r.bestMs)) delete o.p95Ms;
        if (o.p50Ms != null && r.medianMs != null && o.p50Ms === r.medianMs) delete o.p50Ms;
      }
      return o;
    });
  // best on top: sort by each language's average across its timing metrics
  const avgOf = (r: CaseRow): number => {
    const vals = series.map((s) => r[s.key]).filter((v) => v != null) as number[];
    return vals.length ? vals.reduce((a, b) => a + b, 0) / vals.length : Infinity;
  };
  chartData.sort((a, b) => avgOf(a) - avgOf(b));
  if (!chartData.length) return null;
  const drawn = series.filter((s) => chartData.some((r) => r[s.key] != null));
  const primary: TimingKey = (['medianMs', 'p50Ms', 'bestMs', 'p95Ms'] as TimingKey[]).find((k) => series.some((s) => s.key === k)) ?? 'medianMs';
  const height = Math.max(210, chartData.length * (drawn.length * 12 + 26));
  return (
    <Card title="Timing" subtitle="milliseconds · lower is better" headline={headlineFor(rows, primary, 'ms')} delay={delay}>
      <div className={styles.legend} aria-hidden="true">
        {drawn.map((s) => (
          <span key={s.key} className={styles.legendItem}>
            <span className={styles.dot} style={{ backgroundColor: s.cssVar }} />
            {s.label}
          </span>
        ))}
        <span className={styles.legendItem}>
          <span className={`${styles.dot} ${styles.cp3dot}`} />
          CP3 row
        </span>
      </div>
      <ResponsiveContainer width="100%" height={height}>
        <BarChart
          data={chartData}
          layout="vertical"
          margin={{ top: 2, right: 64, bottom: 0, left: 4 }}
          barCategoryGap="36%"
          barGap={3}
          onMouseMove={(state) => setActive(state?.activeLabel != null ? String(state.activeLabel) : null)}
          onMouseLeave={() => setActive(null)}
        >
          <XAxis type="number" hide tickLine={false} axisLine={{ stroke: 'var(--color-fd-border)', strokeOpacity: 0.7 }} />
          <YAxis type="category" dataKey="lang" width={72} tick={<LangTick />} tickLine={false} axisLine={false} />
          <Tooltip content={<CaseTooltip unit="ms" />} cursor={{ fill: 'var(--color-fd-border)', opacity: 0.18 }} />
          {drawn.map((s, i) => (
            <Bar key={s.key} dataKey={s.key} name={s.label} fill={s.cssVar} barSize={12} background={{ fill: 'var(--case-track)' }} animationDuration={900} animationBegin={i * 80} animationEasing="ease-out">
              {chartData.map((r) => (
                <Cell
                  key={r.lang}
                  fill={r.lang === 'cp3' ? 'var(--case-accent)' : s.cssVar}
                  fillOpacity={active && r.lang !== active ? 0.22 : 1}
                />
              ))}
              <LabelList
                dataKey={s.key}
                content={(p: any) => (
                  <InsideDelta {...p} cp3Val={rows.find((r) => r.lang === 'cp3')?.[s.key]} darkText={s.key === 'bestMs'} />
                )}
              />
            </Bar>
          ))}
        </BarChart>
      </ResponsiveContainer>
    </Card>
  );
}

function MemoryChart({ rows, delay }: { rows: CaseRow[]; delay: number }) {
  // lowest RAM on top
  const data = rows.filter((r) => r.rss != null).sort((a, b) => (a.rss ?? Infinity) - (b.rss ?? Infinity));
  const [active, setActive] = useState<string | null>(null);
  if (!data.length) return null;
  const height = Math.max(180, data.length * 40 + 24);
  return (
    <Card title="Max RAM Consumption" subtitle="peak RSS · MiB · lower is better" headline={headlineFor(rows, 'rss', 'MiB')} delay={delay}>
      <ResponsiveContainer width="100%" height={height}>
        <BarChart
          data={data}
          layout="vertical"
          margin={{ top: 2, right: 64, bottom: 0, left: 4 }}
          barCategoryGap="34%"
          onMouseMove={(state) => setActive(state?.activeLabel != null ? String(state.activeLabel) : null)}
          onMouseLeave={() => setActive(null)}
        >
          <XAxis type="number" hide tickLine={false} axisLine={{ stroke: 'var(--color-fd-border)', strokeOpacity: 0.7 }} />
          <YAxis type="category" dataKey="lang" width={72} tick={<LangTick />} tickLine={false} axisLine={false} />
          <Tooltip content={<CaseTooltip unit="MiB" />} cursor={{ fill: 'var(--color-fd-border)', opacity: 0.18 }} />
          <Bar dataKey="rss" name="Max RAM Consumption" fill="var(--case-bar)" barSize={15} background={{ fill: 'var(--case-track)' }} animationDuration={900} animationEasing="ease-out">
            {data.map((r) => (
              <Cell
                key={r.lang}
                fill={r.lang === 'cp3' ? 'var(--case-accent)' : 'var(--case-bar)'}
                fillOpacity={active && r.lang !== active ? 0.3 : 1}
              />
            ))}
            <LabelList
              dataKey="rss"
              content={(p: any) => (
                <InsideDelta {...p} cp3Val={rows.find((r) => r.lang === 'cp3')?.rss} darkText />
              )}
            />
          </Bar>
        </BarChart>
      </ResponsiveContainer>
    </Card>
  );
}

type Column = { key: string; label: string; render: (r: CaseRow) => ReactNode };

function numCol(key: keyof CaseRow, label: string, digits = 2): Column {
  return { key, label, render: (r) => fmt(r[key] as number | undefined, digits) };
}

const COLUMNS: Column[] = [
  { key: 'okRun', label: 'OK/run', render: (r) => r.okRun ?? '—' },
  numCol('bootMs', 'Boot ms'),
  numCol('medianMs', 'Median ms'),
  numCol('bestMs', 'Best ms'),
  numCol('p50Ms', 'P50 ms'),
  numCol('p95Ms', 'P95 ms'),
  numCol('reqPerSec', 'Req/s', 0),
  numCol('cv', 'CV %', 1),
  numCol('rpsCv', 'RPS CV %', 1),
  numCol('errors', 'Errors', 0),
  {
    key: 'vs',
    label: 'vs CP3',
    render: (r) => {
      const vs = vsText(r);
      return <span className={vs.className}>{vs.text}</span>;
    },
  },
  numCol('rss', 'RSS MiB', 1),
  numCol('binKiB', 'Bin KiB', 0),
];

function ResultsTable({ rows, delay }: { rows: CaseRow[]; delay: number }) {
  const cols = COLUMNS.filter((c) => c.key === 'vs' || rows.some((r) => (r as unknown as Record<string, unknown>)[c.key] != null));
  return (
    <Card title="All recorded metrics" subtitle="latest recorded run · same numbers as the raw result below" delay={delay}>
      <div className={styles.tblWrap}>
        <table className={styles.tbl}>
          <thead>
            <tr>
              <th>Language</th>
              {cols.map((c) => (
                <th key={c.key}>{c.label}</th>
              ))}
            </tr>
          </thead>
          <tbody>
            {rows.map((r) => (
              <tr key={r.lang} className={r.lang === 'cp3' ? styles.cp3row : undefined}>
                <td>
                  {r.lang === 'cp3' && <span className={styles.langDot} />}
                  {langLabel(r.lang)}
                </td>
                {cols.map((c) => (
                  <td key={c.key}>{c.render(r)}</td>
                ))}
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </Card>
  );
}

export function CaseResults({ data }: { data: CaseRow[] }) {
  if (!data.length) return null;
  const hasTiming = TIMING_SERIES.some((s) => data.some((r) => r[s.key] != null));
  const hasMemory = data.some((r) => r.rss != null);
  return (
    <div className={`${styles.root} not-prose`}>
      {hasTiming && <TimingChart rows={data} delay={0} />}
      {hasMemory && <MemoryChart rows={data} delay={hasTiming ? 90 : 0} />}
      <ResultsTable rows={data} delay={hasTiming || hasMemory ? 180 : 0} />
    </div>
  );
}
