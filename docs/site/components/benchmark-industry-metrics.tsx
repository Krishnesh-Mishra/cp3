'use client';

import { useState } from 'react';
import styles from './benchmark-case-results.module.css';

interface Metric {
  key: string;
  label: string;
  unit?: string;
  lowerIsBetter?: boolean;
}
interface MetricRow {
  language: string;
  label?: string;
  status?: string;
  values: Record<string, number | null | undefined>;
}

const labels: Record<string, string> = {
  cp3: 'CP3', cpp: 'C++', go: 'Go', js: 'JavaScript', node: 'Node.js',
  python: 'Python', rust: 'Rust', java: 'Java', rapidjson: 'RapidJSON', memtier: 'memtier',
};
const labelOf = (row: MetricRow) => row.label ?? labels[row.language] ?? row.language;
const format = (value?: number | null) => value == null ? '—' : value.toLocaleString('en-US', { maximumFractionDigits: 3 });

export function IndustryMetricResults({ title, metrics, rows, showTable = true }: {
  title: string; metrics: Metric[]; rows: MetricRow[]; showTable?: boolean;
}) {
  const [key, setKey] = useState(metrics[0]?.key);
  const metric = metrics.find(item => item.key === key);
  if (!metric || !rows.length) return null;
  const successful = rows.filter(row => row.status !== 'failed' && Number.isFinite(row.values[metric.key]));
  const ordered = [...successful].sort((a, b) => {
    const difference = Number(a.values[metric.key]) - Number(b.values[metric.key]);
    return metric.lowerIsBetter ? difference : -difference;
  });
  const maximum = Math.max(1, ...ordered.map(row => Number(row.values[metric.key])));
  return (
    <section className={`${styles.root} not-prose`} aria-label={title}>
      <figure className={styles.card}>
        <div className={styles.headRow}>
          <figcaption><span className={styles.title}>{title}</span><span className={styles.sub}>{metric.label}{metric.unit ? ` · ${metric.unit}` : ''}</span></figcaption>
        </div>
        <div className={styles.legend} role="group" aria-label="Measurement">
          {metrics.map(item => <button key={item.key} type="button" className={styles.chip} aria-pressed={key === item.key} onClick={() => setKey(item.key)}>{item.label}</button>)}
        </div>
        <div className="space-y-3" aria-live="polite">
          {ordered.map(row => <div key={row.language} className="grid grid-cols-[minmax(0,1fr)_auto] items-center gap-2 text-sm sm:grid-cols-[6rem_1fr_auto] sm:gap-3">
            <span>{labelOf(row)}</span>
            <div className="h-4 overflow-hidden rounded-sm max-sm:col-span-full max-sm:row-start-2" style={{ background: 'var(--case-track)' }}>
              <div className="h-full transition-all duration-300" style={{ width: `${100 * Number(row.values[metric.key]) / maximum}%`, background: row.language === 'cp3' ? 'var(--case-accent)' : 'var(--case-bar)' }} />
            </div>
            <span className="font-mono tabular-nums">{format(row.values[metric.key])}</span>
          </div>)}
          {!ordered.length && <p className="text-fd-muted-foreground text-sm">No measured values for this metric.</p>}
        </div>
      </figure>
      {showTable && <figure className={styles.card}>
        <figcaption className={styles.title}>Recorded metrics</figcaption>
        <div className={styles.tblWrap}>
          <table className={styles.tbl}>
            <thead><tr><th>Entry</th><th>Status</th>{metrics.map(item => <th key={item.key}>{item.label}{item.unit ? ` (${item.unit})` : ''}</th>)}</tr></thead>
            <tbody>{rows.map(row => <tr key={row.language} className={row.language === 'cp3' ? styles.cp3row : undefined}>
              <td>{labelOf(row)}</td><td>{row.status ?? 'recorded'}</td>
              {metrics.map(item => <td key={item.key}>{format(row.values[item.key])}</td>)}
            </tr>)}</tbody>
          </table>
        </div>
      </figure>}
    </section>
  );
}
