'use client';

import { Bar, BarChart, Cell, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
import styles from './benchmark-case-results.module.css';

interface Metric {
  key: string;
  label: string;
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

const labels: Record<string, string> = {
  cp3: 'CP3', cpp: 'C++', go: 'Go', js: 'JavaScript', node: 'Node.js',
  python: 'Python', rust: 'Rust', java: 'Java', rapidjson: 'RapidJSON', memtier: 'memtier',
};
const labelOf = (row: MetricRow) => row.label ?? labels[row.language] ?? row.language;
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
  const colors = ['var(--case-mid)', 'var(--case-light)', 'var(--case-p95)', 'var(--color-fd-muted-foreground)'];
  return (
    <section className={`${styles.root} not-prose`} aria-label={title}>
      {[...groups].map(([name, series]) => {
        const primary = series[0];
        const data = rows.filter(row => row.status !== 'failed' &&
          series.some(metric => Number.isFinite(row.values[metric.key])))
          .map(row => ({ values: row.values, language: row.language, label: labelOf(row) }));
        if (!data.length) return null;
        if (primary.lowerIsBetter != null) {
          const direction = primary.lowerIsBetter ? 1 : -1;
          data.sort((a, b) => direction * ((a.values[primary.key] ?? direction * Infinity) - (b.values[primary.key] ?? direction * Infinity)));
        }
        const subtitle = [primary.unit, primary.lowerIsBetter == null ? null :
          primary.lowerIsBetter ? 'lower is better' : 'higher is better'].filter(Boolean).join(' \u00b7 ');
        return (
          <figure key={name} className={styles.card}>
            <figcaption className={styles.headRow}>
              <span><span className={styles.title}>{name}</span><span className={styles.sub}>{subtitle}</span></span>
            </figcaption>
            {series.length > 1 && <div className={styles.legend}>
              {series.map((metric, i) => (
                <span key={metric.key} className={styles.legendItem}>
                  <span className={styles.dot} style={{ background: colors[i] }} />{metric.label}
                </span>
              ))}
              {data.some(row => row.language === 'cp3') && <span className={styles.legendItem}>
                <span className={`${styles.dot} ${styles.cp3dot}`} />CP3 row
              </span>}
            </div>}
            <ResponsiveContainer width="100%" height={Math.max(140, data.length * (series.length * 14 + 24))}>
              <BarChart data={data} layout="vertical" barGap={3} margin={{ right: 12 }}>
                <XAxis type="number" hide />
                <YAxis type="category" dataKey="label" width={112} interval={0} tickLine={false}
                  axisLine={false} tick={{ fontSize: 12, fill: 'var(--color-fd-muted-foreground)' }} />
                <Tooltip cursor={{ fill: 'var(--case-track)' }} contentStyle={{ background: 'var(--color-fd-background)' }}
                  itemStyle={{ color: 'var(--color-fd-foreground)' }}
                  formatter={value => `${format(Number(value))} ${primary.unit ?? ''}`} />
                {series.map((metric, i) => (
                  <Bar key={metric.key} dataKey={`values.${metric.key}`} name={metric.label} barSize={series.length > 1 ? 11 : 15}
                    fill={colors[i]} background={{ fill: 'var(--case-track)' }} animationDuration={500}>
                    {data.map(row => <Cell key={row.language}
                      fill={row.language === 'cp3' ? 'var(--case-accent)' : colors[i]}
                      fillOpacity={row.language === 'cp3' ? [1, 0.45, 0.7, 0.85][i] : 1} />)}
                  </Bar>
                ))}
              </BarChart>
            </ResponsiveContainer>
          </figure>
        );
      })}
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
