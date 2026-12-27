'use client';

import { BenchmarkChart, type BenchmarkSeries } from './benchmark-chart';
import { langLabel } from './benchmark-labels';
import styles from './benchmark-case-results.module.css';

interface Metric extends BenchmarkSeries {
  unit?: string;
  group?: string;
  lowerIsBetter?: boolean;
}
interface MetricRow {
  language: string;
  label?: string;
  status?: string;
  values: Record<string, number | null | undefined>;
}

const labelOf = (row: MetricRow) => row.label ?? langLabel(row.language);
const format = (value?: number | null) => value == null ? '—' : value.toLocaleString('en-US', { maximumFractionDigits: 3 });

export function IndustryMetricResults({ title, metrics, rows, showTable = true }: {
  title: string; metrics: Metric[]; rows: MetricRow[]; showTable?: boolean;
}) {
  const groups = new Map<string, Metric[]>();
  for (const metric of metrics) {
    if (!rows.some(row => Number.isFinite(row.values[metric.key]))) continue;
    const group = metric.group ?? (metric.unit ? metric.label : title);
    groups.set(group, [...(groups.get(group) ?? []), metric]);
  }
  const data = rows.filter(row => row.status !== 'failed').map(row => ({
    id: row.language, label: labelOf(row), values: row.values,
  }));
  return (
    <section className={`${styles.root} not-prose`} aria-label={title}>
      {[...groups].map(([name, series]) => (
        <BenchmarkChart key={name} title={name} rows={data} series={series}
          unit={series[0].unit} lowerIsBetter={series[0].lowerIsBetter} />
      ))}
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
