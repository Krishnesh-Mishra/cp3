'use client';

import { useState } from 'react';
import { Bar, BarChart, Cell, LabelList, ResponsiveContainer, Tooltip, XAxis, YAxis } from 'recharts';
import styles from './benchmark-case-results.module.css';
import { IndustryMetricResults } from './benchmark-industry-metrics';

// TechEmpower industry-benchmark charts/tables, injected into the generated
// industry pages (see scripts/generate-benchmarks.mjs). Rows are inlined from
// benchmarks/industry/results.md at generation time, so the
// chart/table always match that recorded full run. Visual language mirrors
// benchmark-case-results.tsx (CaseResults): square bars, gray context series
// with CP3 in the blue accent, CP3 row highlighted in the table. Only
// error-free rows are charted; failed rows (status "failed" / errors > 0)
// are excluded from the chart and shown as "failed" in the table.

export interface IndustryRow {
  language: string;
  route?: string | null;
  path?: string | null;
  status?: string;
  rps: number | null;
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

const fmt0 = (v: number | null | undefined): string =>
  v == null ? '—' : Math.round(v).toLocaleString('en-US');
const fmt2 = (v: number | null | undefined): string =>
  v == null ? '—' : v.toLocaleString('en-US', { maximumFractionDigits: 2 });

const isCharted = (r: IndustryRow): boolean =>
  r.status !== 'failed' && r.rps != null && (r.errors ?? 0) === 0;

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

function RpsTooltip({ active, payload, label }: { active?: boolean; payload?: { value: number; payload?: IndustryRow }[]; label?: string }) {
  if (!active || !payload?.length) return null;
  const row = payload[0]?.payload;
  return (
    <div className={styles.tooltip}>
      <div className={styles.tooltipTitle}>
        {label ? langLabel(label) : label}
        {label === 'cp3' && <span className={styles.badge}>CP3</span>}
      </div>
      <div className={styles.tooltipRow}>
        <span>
          <span className={styles.dot} style={{ backgroundColor: label === 'cp3' ? 'var(--case-accent)' : 'var(--case-bar)' }} />
          Requests/sec
        </span>
        <span className={styles.tooltipVal}>{fmt0(Number(payload[0].value))} req/s</span>
      </div>
      {row?.requests != null && (
        <div className={styles.tooltipRow}>
          <span>Requests</span>
          <span className={styles.tooltipVal}>{fmt0(row.requests)}</span>
        </div>
      )}
      {row?.errors != null && (
        <div className={styles.tooltipRow}>
          <span>Errors</span>
          <span className={styles.tooltipVal}>{fmt0(row.errors)}</span>
        </div>
      )}
    </div>
  );
}

// Value label drawn just outside the end of each bar.
function RpsLabel(props: Record<string, unknown>) {
  const x = Number(props.x ?? 0);
  const y = Number(props.y ?? 0);
  const width = Number(props.width ?? 0);
  const height = Number(props.height ?? 0);
  const value = props.value as number | undefined;
  if (value == null) return null;
  return (
    <text
      x={x + width + 6}
      y={y + height / 2}
      dy="0.35em"
      textAnchor="start"
      fontSize={12}
      fontWeight={600}
      fill="var(--color-fd-muted-foreground)"
    >
      {fmt0(value)}
    </text>
  );
}

function IndustryChart({ charted }: { charted: IndustryRow[] }) {
  const [active, setActive] = useState<string | null>(null);
  if (!charted.length) return null;
  const cp3Rank = charted.findIndex((r) => r.language === 'cp3');
  const cp3Row = charted.find((r) => r.language === 'cp3');
  const headline =
    cp3Row && cp3Rank >= 0
      ? `CP3 ${fmt0(cp3Row.rps)} req/s · rank ${cp3Rank + 1} of ${charted.length}`
      : undefined;
  const height = Math.max(180, charted.length * 40 + 24);
  return (
    <figure className={styles.card}>
      <div className={styles.headRow}>
        <figcaption>
          <span className={styles.title}>Throughput</span>
          <span className={styles.sub}>requests per second · higher is better</span>
        </figcaption>
        {headline && <span className={styles.headline}>{headline}</span>}
      </div>
      <ResponsiveContainer width="100%" height={height}>
        <BarChart
          data={charted}
          layout="vertical"
          margin={{ top: 2, right: 72, bottom: 0, left: 4 }}
          barCategoryGap="34%"
          onMouseMove={(state) => setActive(state?.activeLabel != null ? String(state.activeLabel) : null)}
          onMouseLeave={() => setActive(null)}
        >
          <XAxis type="number" hide tickLine={false} axisLine={{ stroke: 'var(--color-fd-border)', strokeOpacity: 0.7 }} />
          <YAxis type="category" dataKey="language" width={104} tick={<LangTick />} tickLine={false} axisLine={false} />
          <Tooltip content={<RpsTooltip />} cursor={{ fill: 'var(--color-fd-border)', opacity: 0.18 }} />
          <Bar dataKey="rps" name="Requests/sec" fill="var(--case-bar)" barSize={15} background={{ fill: 'var(--case-track)' }} animationDuration={900} animationEasing="ease-out">
            {charted.map((r) => (
              <Cell
                key={r.language}
                fill={r.language === 'cp3' ? 'var(--case-accent)' : 'var(--case-bar)'}
                fillOpacity={active && r.language !== active ? 0.3 : 1}
              />
            ))}
            <LabelList dataKey="rps" content={(p: any) => <RpsLabel {...p} />} />
          </Bar>
        </BarChart>
      </ResponsiveContainer>
    </figure>
  );
}

export function IndustryResults({ data }: { data: IndustryRow[] }) {
  if (!data.length) return null;
  const charted = data.filter(isCharted).sort((a, b) => (b.rps ?? 0) - (a.rps ?? 0));
  const failed = data.filter((r) => !isCharted(r));
  const ordered = [...charted, ...failed];
  const showCol = (key: 'requests' | 'errors' | 'p50Ms' | 'p95Ms' | 'bootMs' | 'rssMb') =>
    data.some((r) => r[key] != null);
  return (
    <div className={`${styles.root} not-prose`}>
      <IndustryChart charted={charted} />
      <figure className={styles.card} style={{ animationDelay: '90ms' }}>
        <div className={styles.headRow}>
          <figcaption>
            <span className={styles.title}>All recorded metrics</span>
            <span className={styles.sub}>latest recorded run · same numbers as the chart above</span>
          </figcaption>
        </div>
        <div className={styles.tblWrap}>
          <table className={styles.tbl}>
            <thead>
              <tr>
                <th>Language</th>
                <th>RPS</th>
                {showCol('requests') && <th>Requests</th>}
                {showCol('errors') && <th>Errors</th>}
                {showCol('p50Ms') && <th>P50 ms</th>}
                {showCol('p95Ms') && <th>P95 ms</th>}
                {showCol('bootMs') && <th>Boot ms</th>}
                {showCol('rssMb') && <th>RSS MiB</th>}
              </tr>
            </thead>
            <tbody>
              {ordered.map((r) => {
                const chartable = isCharted(r);
                return (
                  <tr key={r.language} className={r.language === 'cp3' ? styles.cp3row : undefined}>
                    <td>
                      {r.language === 'cp3' && <span className={styles.langDot} />}
                      {langLabel(r.language)}
                    </td>
                    <td>
                      {chartable ? fmt0(r.rps) : <span className={styles.muted}>failed</span>}
                    </td>
                    {showCol('requests') && <td>{fmt0(r.requests)}</td>}
                    {showCol('errors') && <td>{fmt0(r.errors)}</td>}
                    {showCol('p50Ms') && <td>{fmt2(r.p50Ms)}</td>}
                    {showCol('p95Ms') && <td>{fmt2(r.p95Ms)}</td>}
                    {showCol('bootMs') && <td>{fmt0(r.bootMs)}</td>}
                    {showCol('rssMb') && <td>{fmt2(r.rssMb)}</td>}
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
        {failed.length > 0 && (
          <p className="mt-2 text-xs text-fd-muted-foreground">
            Failed rows are excluded from the chart: {failed.map((r) => `${langLabel(r.language)} — failed`).join(' · ')}.
          </p>
        )}
      </figure>
    </div>
  );
}

// Detailed per-case page: same throughput chart as IndustryResults, plus a
// full-metrics table (status, rps, requests, errors, boot time, p50/p95
// latency, peak RSS RAM, binary size, and build time) for every recorded
// entry. All columns are always shown; a metric not recorded for an entry
// renders as "—". Failed rows keep their recorded requests/errors here and
// stay excluded from the chart.
export function IndustryDetailResults({ data }: { data: IndustryRow[] }) {
  if (!data.length) return null;
  const charted = data.filter(isCharted).sort((a, b) => (b.rps ?? 0) - (a.rps ?? 0));
  const failed = data.filter((r) => !isCharted(r));
  const ordered = [...charted, ...failed];
  return (
    <div className={`${styles.root} not-prose`}>
      <IndustryChart charted={charted} />
      <IndustryMetricResults title="Latency and peak memory" showTable={false}
        metrics={[
          {key:'p50',label:'P50 latency',unit:'ms',lowerIsBetter:true},
          {key:'p95',label:'P95 latency',unit:'ms',lowerIsBetter:true},
          {key:'rss',label:'Peak RSS',unit:'MiB',lowerIsBetter:true},
        ].filter(metric => charted.some(row => metric.key==='p50'?row.p50Ms!=null:metric.key==='p95'?row.p95Ms!=null:row.rssMb!=null))}
        rows={charted.map(row=>({language:row.language,label:langLabel(row.language),
          values:{p50:row.p50Ms,p95:row.p95Ms,rss:row.rssMb}}))} />

      <figure className={styles.card} style={{ animationDelay: '90ms' }}>
        <div className={styles.headRow}>
          <figcaption>
            <span className={styles.title}>Full metrics</span>
            <span className={styles.sub}>latest recorded run · all recorded fields per entry</span>
          </figcaption>
        </div>
        <div className={styles.tblWrap}>
          <table className={styles.tbl}>
            <thead>
              <tr>
                <th>Language</th>
                <th>Status</th>
                <th>RPS</th>
                <th>Requests</th>
                <th>Errors</th>
                <th>Boot ms</th>
                <th>P50 ms</th>
                <th>P95 ms</th>
                <th>RAM (peak RSS MB)</th>
                <th>Binary KB</th>
                <th>Build ms</th>
              </tr>
            </thead>
            <tbody>
              {ordered.map((r) => {
                const chartable = isCharted(r);
                return (
                  <tr key={r.language} className={r.language === 'cp3' ? styles.cp3row : undefined}>
                    <td>
                      {r.language === 'cp3' && <span className={styles.langDot} />}
                      {langLabel(r.language)}
                    </td>
                    <td>{r.status ?? (chartable ? 'ok' : 'failed')}</td>
                    <td>{chartable ? fmt0(r.rps) : '—'}</td>
                    <td>{fmt0(r.requests)}</td>
                    <td>{fmt0(r.errors)}</td>
                    <td>{fmt0(r.bootMs)}</td>
                    <td>{fmt2(r.p50Ms)}</td>
                    <td>{fmt2(r.p95Ms)}</td>
                    <td>{fmt2(r.rssMb)}</td>
                    <td>{fmt2(r.binaryKb)}</td>
                    <td>{fmt0(r.buildMs)}</td>
                  </tr>
                );
              })}
            </tbody>
          </table>
        </div>
        {failed.length > 0 && (
          <p className="mt-2 text-xs text-fd-muted-foreground">
            Failed rows are excluded from the chart and shown with their recorded requests and errors: {failed.map((r) => `${langLabel(r.language)} — failed`).join(' · ')}.
          </p>
        )}
      </figure>
    </div>
  );
}
