'use client';

import { useState } from 'react';
import { DocsTable } from './docs-table';
import { langLabel } from './benchmark-labels';
import styles from './benchmark-case-results.module.css';
import { BenchmarkCard } from './benchmark-chart';
import { IndustryMetricResults } from './benchmark-industry-metrics';

export interface IndustryRow {
  language: string;
  route?: string | null;
  path?: string | null;
  status?: string;
  rps: number | null;
  bestRps?: number;
  worstRps?: number;
  requests?: number | null;
  errors?: number | null;
  p50Ms?: number | null;
  p95Ms?: number | null;
  bootMs?: number | null;
  rssMb?: number | null;
  binaryKb?: number | null;
  buildMs?: number | null;
}

const metrics = [
  { key: 'rps', label: 'Median', group: 'Throughput', unit: 'req/s', lowerIsBetter: false, color: 'var(--case-medium)' },
  { key: 'bestRps', label: 'Best', group: 'Throughput', unit: 'req/s', lowerIsBetter: false, color: 'var(--case-light)' },
  { key: 'worstRps', label: 'Worst', group: 'Throughput', unit: 'req/s', lowerIsBetter: false, color: 'var(--case-strong)' },
  { key: 'p50Ms', label: 'P50', group: 'Request latency', unit: 'ms', lowerIsBetter: true },
  { key: 'p95Ms', label: 'P95', group: 'Request latency', unit: 'ms', lowerIsBetter: true },
  { key: 'rssMb', label: 'Peak memory', unit: 'MiB', lowerIsBetter: true },
  { key: 'bootMs', label: 'Startup', unit: 'ms', lowerIsBetter: true },
] as const;

const columns = [
  ['rps', 'Median req/s'],
  ['bestRps', 'Best req/s'],
  ['worstRps', 'Worst req/s'],
  ['p50Ms', 'P50 ms'],
  ['p95Ms', 'P95 ms'],
  ['rssMb', 'Peak MiB'],
  ['requests', 'Total requests'],
  ['errors', 'Errors'],
  ['bootMs', 'Boot ms'],
  ['binaryKb', 'Binary KiB'],
  ['buildMs', 'Build ms'],
] as const;

const valid = (r: IndustryRow) => r.status === 'ok' && r.rps != null && r.rps > 0 && r.errors === 0;

export function IndustryDetailResults({ data }: { data: IndustryRow[] }) {
  const routes = [...new Set(data.map(row => row.path ?? row.route))];
  const [selection, setSelection] = useState(routes[0]);
  const route = routes.includes(selection) ? selection : routes[0];
  const rows = data.filter(row => (row.path ?? row.route) === route)
    .sort((a, b) => Number(valid(b)) - Number(valid(a)) || (b.rps ?? 0) - (a.rps ?? 0));
  const passed = rows.filter(valid);
  if (!rows.length) return <p>No results recorded yet.</p>;
  return (
    <section className={`${styles.root} ${styles.results} not-prose`} aria-label="HTTP benchmark">
      <div className={styles.routes} role="group" aria-label="Endpoint">
        {routes.map(path => (
          <button type="button" key={path} aria-pressed={path === route} onClick={() => setSelection(path)}>
            {path}
          </button>
        ))}
      </div>
      <IndustryMetricResults
        title={`GET ${route}`}
        showTable={false}
        animateWidths={routes.length > 1}
        metrics={metrics.filter(m => passed.some(row => row[m.key] != null))}
        rows={passed.map(row => ({
          language: row.language, label: langLabel(row.language),
          values: Object.fromEntries(metrics.map(m => [m.key, row[m.key]])),
        }))}
      />
      <BenchmarkCard title="Results">
        <DocsTable label={`Results for ${route}`} singleLine
          columns={[
            { key: 'entry', label: 'Entry' },
            { key: 'status', label: 'Status' },
            ...columns.map(([key, label]) => ({ key, label })),
          ]}
          rows={rows.map(row => ({
            id: row.language,
            cells: [
              langLabel(row.language),
              row.status ?? '—',
              ...columns.map(([key]) => row[key]?.toLocaleString('en-US', { maximumFractionDigits: 3 }) ?? '—'),
            ],
          }))}
        />
        {passed.length !== rows.length && <p className="text-xs text-fd-muted-foreground">Only successful entries appear in the chart.</p>}
      </BenchmarkCard>
    </section>
  );
}

export const IndustryResults = IndustryDetailResults;
