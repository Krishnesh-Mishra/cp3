'use client';

import type { ReactNode } from 'react';
import { BenchmarkCard, BenchmarkChart } from './benchmark-chart';
import { DocsTable } from './docs-table';
import { langLabel } from './benchmark-labels';
import styles from './benchmark-case-results.module.css';

// Injected into every generated benchmark case page (see
// scripts/generate-benchmarks.mjs): rows are parsed from the latest recorded
// result in benchmarks/custom/results.md at generation time, so charts/table always
// match the raw result block below them. Timing metrics (Median/Best/P50/
// P95) share one grouped chart with equal values collapsed to a single bar;
// RSS gets its own chart titled "Max RAM Consumption". CV%, binary size,
// OK/run, errors and boot time appear in the table only.
export interface CaseRow {
  lang: string;
  kind: 'baseline' | 'faster' | 'slower' | 'tie' | 'measured' | 'none' | 'failed';
  x: number | null;
  note?: string;
  medianMs?: number;
  bestMs?: number;
  p50Ms?: number;
  p95Ms?: number;
  bootMs?: number;
  okRun?: string;
  reqPerSec?: number;
  bestRps?: number;
  cv?: number;
  rpsCv?: number;
  errors?: number;
  rss?: number;
  binKiB?: number;
}

type TimingKey = 'medianMs' | 'bestMs' | 'p50Ms' | 'p95Ms';

const TIMING_SERIES: { key: TimingKey; label: string; color: string }[] = [
  { key: 'medianMs', label: 'Median', color: 'var(--case-medium)' },
  { key: 'bestMs', label: 'Best', color: 'var(--case-strong)' },
  { key: 'p50Ms', label: 'P50', color: 'var(--case-medium)' },
  { key: 'p95Ms', label: 'P95', color: 'var(--case-light)' },
];

const fmt = (v: number | undefined, digits = 2): string =>
  v == null ? '—' : v.toLocaleString('en-US', { maximumFractionDigits: digits });

function vsText(r: CaseRow): { text: string; className?: string } {
  if (r.note) return { text: r.note, className: styles.noteCell };
  if (r.kind === 'failed') return { text: 'build failed', className: styles.muted };
  if (r.kind === 'baseline') return { text: 'baseline', className: styles.muted };
  if (r.kind === 'none') return { text: 'unranked', className: styles.muted };
  if (r.kind === 'measured') return { text: '—' };
  if (r.kind === 'tie') return { text: 'tie' };
  return { text: `${r.x}× ${r.kind}`, className: r.kind === 'faster' ? styles.faster : styles.slower };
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
  numCol('reqPerSec', 'Median req/s', 0),
  numCol('bestRps', 'Best req/s', 0),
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

function ResultsTable({ rows }: { rows: CaseRow[] }) {
  const cols = COLUMNS.filter((c) => c.key === 'vs' || rows.some((r) => (r as unknown as Record<string, unknown>)[c.key] != null));
  return (
    <BenchmarkCard title="All recorded metrics" subtitle="rank and comparisons use the best result when available">
      <DocsTable label="All recorded metrics" singleLine
        columns={[
          { key: 'lang', label: 'Language' },
          ...cols.map(({ key, label }) => ({ key, label })),
        ]}
        rows={rows.map(row => ({
          id: row.lang,
          cells: [langLabel(row.lang), ...cols.map(column => column.render(row))],
        }))}
      />
    </BenchmarkCard>
  );
}

export function CaseResults({ data }: { data: CaseRow[] }) {
  if (!data.length) return null;
  const rows = data.filter(row => row.kind !== 'none' && row.kind !== 'failed').map(row => {
    const vs = vsText(row);
    return {
      id: row.lang,
      label: langLabel(row.lang),
      values: { medianMs: row.medianMs, bestMs: row.bestMs, p50Ms: row.p50Ms, p95Ms: row.p95Ms,
        rss: row.rss, rps: row.reqPerSec, bestRps: row.bestRps },
      detail: row.kind !== 'baseline' && <span className={vs.className}>{vs.text}</span>,
    };
  });
  const hasTiming = TIMING_SERIES.some((s) => data.some((r) => r[s.key] != null));
  const hasMemory = data.some((r) => r.rss != null);
  return (
    <div className={styles.results}>
      {rows.some(r => r.values.rps != null) && <BenchmarkChart title="Throughput" rows={rows}
        series={[{ key: 'rps', label: 'Median' }, { key: 'bestRps', label: 'Best' }]}
        unit="req/s" subtitle="requests per second" lowerIsBetter={false} />}
      {hasTiming && <BenchmarkChart title="Timing" rows={rows} series={TIMING_SERIES}
        unit="ms" subtitle="milliseconds" lowerIsBetter />}
      {hasMemory && <BenchmarkChart title="Max RAM Consumption" rows={rows}
        series={[{ key: 'rss', label: 'Max RAM Consumption' }]}
        unit="MiB" subtitle="peak RSS · MiB" lowerIsBetter />}
      <ResultsTable rows={data} />
    </div>
  );
}
