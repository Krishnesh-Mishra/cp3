'use client';

import type { ReactNode } from 'react';
import { BenchmarkCard, BenchmarkChart } from './benchmark-chart';
import { langLabel } from './benchmark-labels';
import styles from './benchmark-case-results.module.css';

// Injected into every generated benchmark case page (see
// scripts/generate-benchmarks.mjs): rows are parsed from the latest recorded
// result in benchmarks/custom/results.md at generation time, so charts/table always
// match the raw result block below them. Timing metrics (Median/Best/P50/
// P95) share one grouped chart with equal values collapsed to a single bar;
// RSS gets its own chart titled "Max RAM Consumption". CV%, binary size,
// req/s, OK/run, errors and boot time appear in the table only.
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

type TimingKey = 'medianMs' | 'bestMs' | 'p50Ms' | 'p95Ms';

const TIMING_SERIES: { key: TimingKey; label: string; color: string }[] = [
  { key: 'medianMs', label: 'Median', color: 'var(--case-mid)' },
  { key: 'bestMs', label: 'Best', color: 'var(--case-light)' },
  { key: 'p50Ms', label: 'P50', color: 'var(--case-mid)' },
  { key: 'p95Ms', label: 'P95', color: 'var(--case-p95)' },
];

const fmt = (v: number | undefined, digits = 2): string =>
  v == null ? '—' : v.toLocaleString('en-US', { maximumFractionDigits: digits });

function vsText(r: CaseRow): { text: string; className?: string } {
  if (r.note) return { text: r.note, className: styles.noteCell };
  if (r.kind === 'failed') return { text: 'build failed', className: styles.muted };
  if (r.kind === 'baseline') return { text: 'baseline', className: styles.muted };
  if (r.kind === 'none') return { text: 'no run', className: styles.muted };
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
    <BenchmarkCard title="All recorded metrics" subtitle="latest recorded run · same numbers as the raw result below" delay={delay}>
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
    </BenchmarkCard>
  );
}

export function CaseResults({ data }: { data: CaseRow[] }) {
  if (!data.length) return null;
  const rows = data.map(row => {
    const vs = vsText(row);
    return {
      id: row.lang,
      label: langLabel(row.lang),
      values: { medianMs: row.medianMs, bestMs: row.bestMs, p50Ms: row.p50Ms, p95Ms: row.p95Ms, rss: row.rss },
      detail: row.kind !== 'baseline' && <span className={vs.className}>{vs.text}</span>,
    };
  });
  const hasTiming = TIMING_SERIES.some((s) => data.some((r) => r[s.key] != null));
  const hasMemory = data.some((r) => r.rss != null);
  return (
    <div className={`${styles.root} not-prose`}>
      {hasTiming && <BenchmarkChart title="Timing" rows={rows} series={TIMING_SERIES}
        unit="ms" subtitle="milliseconds" lowerIsBetter />}
      {hasMemory && <BenchmarkChart title="Max RAM Consumption" rows={rows}
        series={[{ key: 'rss', label: 'Max RAM Consumption', color: 'var(--case-bar)' }]}
        unit="MiB" subtitle="peak RSS · MiB" lowerIsBetter delay={hasTiming ? 90 : 0} />}
      <ResultsTable rows={data} delay={hasTiming || hasMemory ? 180 : 0} />
    </div>
  );
}
