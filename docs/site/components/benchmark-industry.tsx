'use client';

import { useState } from 'react';
import styles from './benchmark-case-results.module.css';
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

// results.json language ids; display names are proper nouns
const LANG_LABELS: Record<string, string> = {
  cp3: 'CP3',
  cpp: 'C++',
  rust: 'Rust',
  go: 'Go',
  js: 'JS',
  java: 'Java',
  'cpp-drogon': 'C++ · Drogon',
  'rust-axum': 'Rust · Axum',
  'go-gin': 'Go · Gin',
  'js-express': 'JS · Express',
};

const langLabel = (lang: string): string =>
  LANG_LABELS[lang] ?? (lang ? lang.charAt(0).toUpperCase() + lang.slice(1) : lang);

const metrics = [
  { key: 'rps', label: 'Median', group: 'Throughput', unit: 'req/s', lowerIsBetter: false },
  { key: 'bestRps', label: 'Best', group: 'Throughput', unit: 'req/s', lowerIsBetter: false },
  { key: 'worstRps', label: 'Worst', group: 'Throughput', unit: 'req/s', lowerIsBetter: false },
  { key: 'p50Ms', label: 'P50', group: 'Request latency', unit: 'ms', lowerIsBetter: true },
  { key: 'p95Ms', label: 'P95', group: 'Request latency', unit: 'ms', lowerIsBetter: true },
  { key: 'rssMb', label: 'Peak memory', unit: 'MiB', lowerIsBetter: true },
  { key: 'bootMs', label: 'Startup', unit: 'ms', lowerIsBetter: true },
] as const;

const tables = {
  Performance: [['rps', 'Req/s'], ['p50Ms', 'P50 ms'], ['p95Ms', 'P95 ms'], ['rssMb', 'Peak MiB']],
  Throughput: [['rps', 'Median req/s'], ['bestRps', 'Best req/s'], ['worstRps', 'Worst req/s']],
  Requests: [['requests', 'Total requests'], ['errors', 'Errors'], ['status', 'Status']],
  Build: [['bootMs', 'Boot ms'], ['binaryKb', 'Binary KiB'], ['buildMs', 'Build ms']],
} as const;

const valid = (r: IndustryRow) => r.status === 'ok' && r.rps != null && r.rps > 0 && r.errors === 0;

export function IndustryDetailResults({ data }: { data: IndustryRow[] }) {
  const routes = [...new Set(data.map(row => row.path ?? row.route))];
  const [selection, setSelection] = useState(routes[0]);
  const [view, setView] = useState<keyof typeof tables>('Performance');
  const route = routes.includes(selection) ? selection : routes[0];
  const rows = data.filter(row => (row.path ?? row.route) === route)
    .sort((a, b) => Number(valid(b)) - Number(valid(a)) || (b.rps ?? 0) - (a.rps ?? 0));
  const passed = rows.filter(valid);
  const columns = tables[view];
  if (!rows.length) return <p>No results recorded yet.</p>;
  return (
    <section className={`${styles.root} not-prose`} aria-label="HTTP benchmark">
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
        metrics={metrics.filter(m => passed.some(row => row[m.key] != null))}
        rows={passed.map(row => ({
          language: row.language, label: langLabel(row.language),
          values: Object.fromEntries(metrics.map(m => [m.key, row[m.key]])),
        }))}
      />
      <figure className={styles.card}>
        <div className={styles.headRow}>
          <figcaption className={styles.title}>Results <span className={styles.sub}>{route}</span></figcaption>
          <div className={styles.legend} role="group" aria-label="Table columns">
            {(Object.keys(tables) as (keyof typeof tables)[]).map(name => (
              <button type="button" key={name} className={styles.chip} aria-pressed={name === view}
                onClick={() => setView(name)}>{name}</button>
            ))}
          </div>
        </div>
        <div className={styles.tblWrap}>
          <table className={styles.tbl}>
            <thead><tr><th>Entry</th>{columns.map(([key, label]) => <th key={key}>{label}</th>)}</tr></thead>
            <tbody>{rows.map(row => (
              <tr key={row.language} className={row.language === 'cp3' ? styles.cp3row : undefined}>
                <td>{langLabel(row.language)}{!valid(row) && view !== 'Requests' && ` · ${row.status}`}</td>
                {columns.map(([key]) => {
                  const value = row[key];
                  return <td key={key}>{value == null || (!valid(row) && view === 'Performance')
                    ? '—' : typeof value === 'number' ? value.toLocaleString('en-US') : value}</td>;
                })}
              </tr>
            ))}</tbody>
          </table>
        </div>
        {passed.length !== rows.length && <p className="text-sm text-fd-muted-foreground">Only successful entries appear in the chart.</p>}
      </figure>
    </section>
  );
}

export const IndustryResults = IndustryDetailResults;
