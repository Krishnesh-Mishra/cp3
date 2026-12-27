'use client';

import { BenchmarkCard, BenchmarkChart, type BenchmarkSeries } from './benchmark-chart';
import { DocsTable } from './docs-table';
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

export function IndustryMetricResults({ title, metrics, rows, showTable = true, animateWidths }: {
  title: string; metrics: Metric[]; rows: MetricRow[]; showTable?: boolean; animateWidths?: boolean;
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
    <section className={styles.results} aria-label={title}>
      {[...groups].map(([name, series]) => (
        <BenchmarkChart key={name} title={name} rows={data} series={series} animateWidths={animateWidths}
          unit={series[0].unit} lowerIsBetter={series[0].lowerIsBetter} />
      ))}
      {showTable && <BenchmarkCard title="Recorded metrics">
        <DocsTable label={title} singleLine
          columns={[
            { key: 'entry', label: 'Entry' },
            { key: 'status', label: 'Status' },
            ...metrics.map(item => ({
              key: item.key,
              label: item.unit ? `${item.label} (${item.unit})` : item.label,
            })),
          ]}
          rows={rows.map(row => ({
            id: row.language,
            cells: [labelOf(row), row.status ?? 'recorded', ...metrics.map(item => format(row.values[item.key]))],
          }))}
        />
      </BenchmarkCard>}
    </section>
  );
}
