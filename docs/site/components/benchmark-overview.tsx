import benchData from './benchmark-data.json';
import { XkcdBar, XkcdPie } from './benchmark-charts';

// Hand-written Overview pages (docs/content/benchmarks/overview/**) render
// these components; every number comes from benchmark-data.json, regenerated
// from benchmarks/results.md on each `npm run dev` / `npm run build`.

interface CaseBrief {
  name: string;
  url: string;
  category: string;
  margin: number | null;
  deficit: number | null;
  cp3Rss: number | null;
  minOtherRss: number | null;
  rssRatio: number | null;
}

interface Agg {
  total: number;
  withResults: number;
  counted: number;
  firstCount: number;
  medianRank: number | null;
  medianDeficit: number | null;
  rankDist: number[];
  strongest: CaseBrief[];
  weakest: CaseBrief[];
  coverage: { lang: string; count: number }[];
  ramCounted: number;
  lowestRssCount: number;
  medianCp3Rss: number | null;
  medianRssRatio: number | null;
  medianRssByLang: { lang: string; medianRss: number }[];
  lowestRss: CaseBrief[];
  highestRss: CaseBrief[];
  casesTable: CaseBrief[];
}

interface IndustryRowSummary {
  lang: string;
  label: string;
  rps: number;
  requests: number | null;
  errors: number | null;
}

interface IndustryCaseSummary {
  route?: string;
  path: string | null;
  charted: number;
  failed: number;
  rows: IndustryRowSummary[];
  winner: IndustryRowSummary | null;
  cp3Rank: number | null;
  cp3Rps: number | null;
}

interface IndustryData {
  load: { method: string; duration_seconds: number; concurrency: number } | null;
  plain: IndustryCaseSummary;
  postgres: { charted: number; failed: number; routes: IndustryCaseSummary[] };
  cache: IndustryCaseSummary;
  failedGroups: { task: string; language: string; routes: string[] }[];
}

interface BenchData {
  totals: Agg;
  categories: Record<string, Agg>;
  groups: { dsa: Agg; standardLibrary: Agg };
  industry: IndustryData | null;
}

const data = benchData as unknown as BenchData;

const CATEGORY_OVERVIEW_URL: Record<string, string> = {
  compute: '/benchmarks/overview/compute/',
  memory: '/benchmarks/overview/memory/',
  'dsa-array': '/benchmarks/overview/dsa/array/',
  'dsa-map': '/benchmarks/overview/dsa/map/',
  'dsa-object': '/benchmarks/overview/dsa/object/',
  'dsa-string': '/benchmarks/overview/dsa/string/',
  network: '/benchmarks/overview/standard-library/networking/',
  stdlib: '/benchmarks/overview/standard-library/others/',
};

const CATEGORY_TITLES: Record<string, string> = {
  compute: 'Compute',
  memory: 'Memory',
  'dsa-array': 'DSA: array',
  'dsa-map': 'DSA: map',
  'dsa-object': 'DSA: object',
  'dsa-string': 'DSA: string',
  network: 'Network',
  stdlib: 'Standard library',
};

function fmtRank(agg: Agg): string {
  return agg.medianRank == null ? '—' : String(agg.medianRank);
}

function StatTiles({ agg }: { agg: Agg }) {
  const firstPct = agg.counted > 0 ? Math.round((agg.firstCount / agg.counted) * 100) : 0;
  const tiles = [
    { label: 'Cases', value: String(agg.total) },
    { label: 'With recorded results', value: String(agg.withResults) },
    { label: 'Ranked first', value: `${agg.firstCount} (${firstPct}%)` },
    { label: 'Median rank of CP3', value: fmtRank(agg) },
    { label: 'Lowest RAM use', value: `${agg.lowestRssCount} cases` },
    { label: 'Median CP3 RAM use', value: agg.medianCp3Rss == null ? '—' : `${agg.medianCp3Rss} MiB` },
  ];
  return (
    <div className="my-6 grid grid-cols-2 gap-3 lg:grid-cols-3">
      {tiles.map((t) => (
        <div key={t.label} className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
          <div className="text-2xl font-semibold tracking-tight text-fd-foreground">{t.value}</div>
          <div className="mt-1 text-xs text-fd-muted-foreground">{t.label}</div>
        </div>
      ))}
    </div>
  );
}

function Takeaway({ agg }: { agg: Agg }) {
  const parts: string[] = [];
  if (agg.counted > 0) {
    parts.push(
      `Across ${agg.counted} recorded cases, CP3 ranks first in ${agg.firstCount} and at a median rank of ${fmtRank(agg)}`,
    );
    if (agg.medianDeficit != null) parts.push(`with a median gap to the best language of ${agg.medianDeficit}× where it is not first`);
    if (agg.ramCounted > 0) {
      parts.push(
        `RAM use is the lowest of all compared languages in ${agg.lowestRssCount} of ${agg.ramCounted} cases with RAM data (median ratio to the lowest other language: ${agg.medianRssRatio}×)`,
      );
    }
  }
  if (!parts.length) return null;
  return (
    <p className="my-4 rounded-xl border border-fd-border bg-fd-card px-4 py-3 text-sm text-fd-foreground">
      {parts.join('; ')}.
    </p>
  );
}

const RANK_COLORS = ['#3aa981', '#5b8def', '#c9a13b', '#8a8f98'];
const RANK_LABELS = ['Rank 1', 'Rank 2', 'Rank 3', 'Rank 4 or lower'];

function RankBar({ agg }: { agg: Agg }) {
  if (agg.counted === 0) {
    return <p className="text-sm text-fd-muted-foreground">No recorded case results are available yet.</p>;
  }
  return (
    <div className="my-4">
      <div className="py-2">
        <XkcdPie labels={RANK_LABELS} data={agg.rankDist} colors={RANK_COLORS} />
      </div>
      <div className="mt-2 flex flex-wrap gap-x-4 gap-y-1 text-xs text-fd-muted-foreground">
        {RANK_LABELS.map((label, i) => (
          <span key={label} className="inline-flex items-center gap-1.5">
            <span className="inline-block size-2.5 rounded-sm" style={{ backgroundColor: RANK_COLORS[i] }} />
            {label}: {agg.rankDist[i]}
          </span>
        ))}
      </div>
      <p className="mt-2 text-xs text-fd-muted-foreground">
        Notation: each colour is one finishing-position band — green Rank 1, blue Rank 2, amber Rank 3, grey
        Rank 4 or lower — also labelled in the chart legend; hover a slice for its value. Distribution of CP3
        finishing positions across {agg.counted} recorded cases
        {agg.medianDeficit != null
          ? `; where CP3 is not first, the median gap to the best language is ${agg.medianDeficit}×`
          : ''}
        .
      </p>
    </div>
  );
}

function CoverageBars({ agg }: { agg: Agg }) {
  const top = agg.coverage.slice(0, 8);
  if (!top.length) return null;
  return (
    <div className="my-4">
      <div className="py-2">
        <XkcdBar labels={top.map((t) => t.lang)} data={top.map((t) => t.count)} colors={['#5b8def']} />
      </div>
      <p className="pt-2 text-xs text-fd-muted-foreground">
        Notation: blue bars, left to right in the order labelled under each bar, show the number of recorded
        cases in which each language is present — {top.map((t) => `${t.lang} ${t.count}`).join(' · ')}. Hover a
        bar for its value.
      </p>
    </div>
  );
}

function RamSection({ agg, showCategory }: { agg: Agg; showCategory?: boolean }) {
  if (agg.ramCounted === 0 || !agg.medianRssByLang.length) return null;
  const line = (c: CaseBrief, text: string) => (
    <li key={c.name} className="flex flex-wrap items-baseline justify-between gap-x-4 gap-y-1 py-2">
      <a href={c.url} className="font-medium text-fd-foreground underline decoration-fd-border underline-offset-4 hover:decoration-fd-primary">
        {c.name}
      </a>
      <span className="text-sm text-fd-muted-foreground">
        {showCategory ? `${CATEGORY_TITLES[c.category] ?? c.category} · ` : ''}
        {text}
      </span>
    </li>
  );
  return (
    <div className="my-4">
      <div className="py-2">
        <XkcdBar
          labels={agg.medianRssByLang.map((t) => t.lang)}
          data={agg.medianRssByLang.map((t) => t.medianRss)}
          colors={['#3aa981']}
        />
      </div>
      <p className="pt-2 text-xs text-fd-muted-foreground">
        Notation: green bars, left to right in the order labelled under each bar, show the median RAM use (RSS,
        MiB) of each language across recorded cases —{' '}
        {agg.medianRssByLang.map((t) => `${t.lang} ${t.medianRss}`).join(' · ')}. Lower bars use less memory.
        Hover a bar for its value.
      </p>
      <div className="my-6 grid gap-6 lg:grid-cols-2">
        <div className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
          <h3 className="text-base font-semibold text-fd-foreground">Lowest RAM use</h3>
          <p className="mt-1 text-xs text-fd-muted-foreground">Cases where CP3 uses the least RAM, by advantage over the next lowest language.</p>
          {agg.lowestRss.length ? (
            <ul className="mt-2 divide-y divide-fd-border">
              {agg.lowestRss.map((c) => line(c, `${c.cp3Rss} MiB vs ${c.minOtherRss} MiB for the next lowest`))}
            </ul>
          ) : (
            <p className="mt-2 text-sm text-fd-muted-foreground">No recorded cases with CP3 lowest.</p>
          )}
        </div>
        <div className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
          <h3 className="text-base font-semibold text-fd-foreground">Highest RAM relative to the lowest</h3>
          <p className="mt-1 text-xs text-fd-muted-foreground">Cases where CP3 uses the most RAM relative to the lowest language.</p>
          {agg.highestRss.length ? (
            <ul className="mt-2 divide-y divide-fd-border">
              {agg.highestRss.map((c) => line(c, `${c.rssRatio}× the lowest (${c.cp3Rss} MiB)`))}
            </ul>
          ) : (
            <p className="mt-2 text-sm text-fd-muted-foreground">No recorded cases above the lowest.</p>
          )}
        </div>
      </div>
    </div>
  );
}

function CaseLists({ agg, showCategory }: { agg: Agg; showCategory?: boolean }) {
  const line = (c: CaseBrief, text: string) => (
    <li key={c.name} className="flex flex-wrap items-baseline justify-between gap-x-4 gap-y-1 py-2">
      <a href={c.url} className="font-medium text-fd-foreground underline decoration-fd-border underline-offset-4 hover:decoration-fd-primary">
        {c.name}
      </a>
      <span className="text-sm text-fd-muted-foreground">
        {showCategory ? `${CATEGORY_TITLES[c.category] ?? c.category} · ` : ''}
        {text}
      </span>
    </li>
  );
  return (
    <div className="my-6 grid gap-6 lg:grid-cols-2">
      <div className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
        <h3 className="text-base font-semibold text-fd-foreground">Strongest recorded results</h3>
        <p className="mt-1 text-xs text-fd-muted-foreground">Cases where CP3 ranks first, by margin over second place.</p>
        {agg.strongest.length ? (
          <ul className="mt-2 divide-y divide-fd-border">
            {agg.strongest.map((c) => line(c, `ahead of second by ${c.margin}×`))}
          </ul>
        ) : (
          <p className="mt-2 text-sm text-fd-muted-foreground">No first-place results recorded.</p>
        )}
      </div>
      <div className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
        <h3 className="text-base font-semibold text-fd-foreground">Largest gaps to the best language</h3>
        <p className="mt-1 text-xs text-fd-muted-foreground">Cases where another language leads CP3 by the widest margin.</p>
        {agg.weakest.length ? (
          <ul className="mt-2 divide-y divide-fd-border">
            {agg.weakest.map((c) => line(c, `behind best by ${c.deficit}×`))}
          </ul>
        ) : (
          <p className="mt-2 text-sm text-fd-muted-foreground">No recorded gaps.</p>
        )}
      </div>
    </div>
  );
}

function AllCases({ agg, showCategory }: { agg: Agg; showCategory?: boolean }) {
  if (!agg.casesTable.length) return null;
  return (
    <details className="my-6 rounded-xl border border-fd-border bg-fd-card px-4 py-3">
      <summary className="cursor-pointer font-semibold text-fd-foreground">
        All recorded cases ({agg.casesTable.length})
      </summary>
      <p className="mt-2 text-xs text-fd-muted-foreground">
        Sorted by largest gap to the best language. “Ahead” is the margin over second place for first-place
        results; RAM ratio compares CP3 RAM use with the lowest other language in the same case.
      </p>
      <div className="mt-3 overflow-x-auto">
        <table className="w-full text-left text-sm">
          <thead>
            <tr className="border-b border-fd-border text-xs text-fd-muted-foreground">
              <th className="py-2 pr-4 font-medium">Case</th>
              {showCategory && <th className="py-2 pr-4 font-medium">Category</th>}
              <th className="py-2 pr-4 font-medium">Result</th>
              <th className="py-2 pr-4 font-medium">CP3 RAM (MiB)</th>
              <th className="py-2 font-medium">RAM vs lowest</th>
            </tr>
          </thead>
          <tbody>
            {agg.casesTable.map((c) => (
              <tr key={c.name} className="border-b border-fd-border/60">
                <td className="py-2 pr-4">
                  <a href={c.url} className="text-fd-foreground underline decoration-fd-border underline-offset-4 hover:decoration-fd-primary">
                    {c.name}
                  </a>
                </td>
                {showCategory && <td className="py-2 pr-4 text-fd-muted-foreground">{CATEGORY_TITLES[c.category] ?? c.category}</td>}
                <td className="py-2 pr-4 text-fd-muted-foreground">
                  {c.deficit != null ? `behind best by ${c.deficit}×` : c.margin != null ? `ahead of second by ${c.margin}×` : '—'}
                </td>
                <td className="py-2 pr-4 text-fd-muted-foreground">{c.cp3Rss ?? '—'}</td>
                <td className="py-2 text-fd-muted-foreground">{c.rssRatio ?? '—'}×</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
    </details>
  );
}

function CategoryCards() {
  return (
    <div className="my-6 grid gap-3 sm:grid-cols-2">
      {Object.entries(data.categories).map(([cat, agg]) => (
        <a
          key={cat}
          href={CATEGORY_OVERVIEW_URL[cat] ?? `/benchmarks/custom/${cat}/`}
          className="rounded-xl border border-fd-border bg-fd-card px-4 py-3 transition-colors hover:border-fd-primary/60"
        >
          <div className="font-semibold text-fd-foreground">{CATEGORY_TITLES[cat] ?? cat}</div>
          <div className="mt-1 text-sm text-fd-muted-foreground">
            {agg.total} cases · {agg.withResults} with results · CP3 first in {agg.firstCount} · median rank{' '}
            {fmtRank(agg)} · lowest RAM in {agg.lowestRssCount}
          </div>
        </a>
      ))}
    </div>
  );
}

const fmtRps = (v: number | null | undefined): string =>
  v == null ? '—' : Math.round(v).toLocaleString('en-US');

function IndustryCard() {
  const ind = data.industry;
  if (!ind) return null;
  return (
    <a
      href="/benchmarks/industry/"
      className="my-6 block rounded-xl border border-fd-border bg-fd-card px-4 py-3 transition-colors hover:border-fd-primary/60"
    >
      <div className="font-semibold text-fd-foreground">Industry-grade benchmarks</div>
      <div className="mt-1 text-sm text-fd-muted-foreground">
        TechEmpower results (plain · PostgreSQL · cache) — plain-case winner{' '}
        {ind.plain.winner ? `${ind.plain.winner.label} (${fmtRps(ind.plain.winner.rps)} req/s)` : '—'} · CP3 plain rank{' '}
        {ind.plain.cp3Rank ?? '—'} of {ind.plain.charted} · PostgreSQL routes charted {ind.postgres.charted}
      </div>
      <div className="mt-1 text-sm text-fd-primary">Industry Standard Benchmarks →</div>
    </a>
  );
}

export function IndustryReport() {
  const ind = data.industry;
  if (!ind) {
    return <p className="text-sm text-fd-muted-foreground">No recorded industry benchmark results are available yet.</p>;
  }
  const failedTotal = ind.plain.failed + ind.postgres.failed + ind.cache.failed;
  const tiles = [
    { label: 'Plain entries charted', value: String(ind.plain.charted) },
    { label: 'PostgreSQL routes charted', value: String(ind.postgres.charted) },
    { label: 'Cache entries charted', value: String(ind.cache.charted) },
    { label: 'Failed rows excluded', value: String(failedTotal) },
    { label: 'CP3 plain rank', value: ind.plain.cp3Rank == null ? '—' : `${ind.plain.cp3Rank} of ${ind.plain.charted}` },
    {
      label: 'Load',
      value: ind.load ? `${ind.load.method} · ${ind.load.duration_seconds}s · concurrency ${ind.load.concurrency}` : '—',
    },
  ];
  const winnerCards: { title: string; summary: IndustryCaseSummary }[] = [
    { title: `Plain (${ind.plain.path ?? '/plaintext'})`, summary: ind.plain },
    ...ind.postgres.routes.map((r) => ({ title: r.path ?? r.route ?? 'PostgreSQL', summary: r })),
    { title: `Cache (${ind.cache.path ?? '/cached-queries'})`, summary: ind.cache },
  ];
  return (
    <div>
      <div className="my-6 grid grid-cols-2 gap-3 lg:grid-cols-3">
        {tiles.map((t) => (
          <div key={t.label} className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
            <div className="text-2xl font-semibold tracking-tight text-fd-foreground">{t.value}</div>
            <div className="mt-1 text-xs text-fd-muted-foreground">{t.label}</div>
          </div>
        ))}
      </div>
      {ind.plain.winner && ind.plain.cp3Rank != null && (
        <p className="my-4 rounded-xl border border-fd-border bg-fd-card px-4 py-3 text-sm text-fd-foreground">
          In the plain case CP3 ranks {ind.plain.cp3Rank} of {ind.plain.charted} at {fmtRps(ind.plain.cp3Rps)} req/s
          {ind.plain.winner.lang !== 'cp3'
            ? `; the winner is ${ind.plain.winner.label} at ${fmtRps(ind.plain.winner.rps)} req/s`
            : '; CP3 leads the plain case'}
          . PostgreSQL routes are reported per route below; failed rows are excluded from every chart.
        </p>
      )}
      <h2 className="mt-8 text-xl font-semibold tracking-tight">Plain-case throughput</h2>
      {ind.plain.rows.length ? (
        <div className="my-4">
          <div className="py-2">
            <XkcdBar
              labels={ind.plain.rows.map((r) => r.label)}
              data={ind.plain.rows.map((r) => r.rps)}
              colors={['#5b8def']}
            />
          </div>
          <p className="pt-2 text-xs text-fd-muted-foreground">
            Notation: blue bars, left to right in the order labelled under each bar, show requests per second on{' '}
            {ind.plain.path ?? '/plaintext'} — {ind.plain.rows.map((r) => `${r.label} ${fmtRps(r.rps)}`).join(' · ')}. Hover a
            bar for its value. Full per-case charts and tables are under{' '}
            <a href="/benchmarks/industry/" className="underline decoration-fd-border underline-offset-4 hover:decoration-fd-primary">
              Industry Standard Benchmarks
            </a>
            .
          </p>
        </div>
      ) : (
        <p className="text-sm text-fd-muted-foreground">No charted plain-case results are available yet.</p>
      )}
      <h2 className="mt-8 text-xl font-semibold tracking-tight">Winners by case and route</h2>
      <div className="my-6 grid gap-3 sm:grid-cols-2">
        {winnerCards.map(({ title, summary }) => (
          <div key={title} className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
            <div className="font-semibold text-fd-foreground">{title}</div>
            <div className="mt-1 text-sm text-fd-muted-foreground">
              Winner {summary.winner ? `${summary.winner.label} (${fmtRps(summary.winner.rps)} req/s)` : '—'} · CP3 rank{' '}
              {summary.cp3Rank ?? '—'} of {summary.charted}
              {summary.cp3Rps != null ? ` (${fmtRps(summary.cp3Rps)} req/s)` : ''}
            </div>
          </div>
        ))}
      </div>
      {ind.failedGroups.length > 0 && (
        <p className="mt-2 text-xs text-fd-muted-foreground">
          Excluded failed rows: {ind.failedGroups.map((g) => `${g.language} (${g.task}) routes ${g.routes.join(', ')} — failed in this run`).join(' · ')}.
          They are shown as failed in the tables and excluded from all charts above.
        </p>
      )}
      <p className="mt-6 text-xs text-fd-muted-foreground">
        Figures are computed from <code>benchmarks/industry/tech-empower/results.json</code> when the documentation is built
        or the development server starts
        {ind.load
          ? `; rps is the runners' computed throughput from a ${ind.load.method} run of ${ind.load.duration_seconds}s at concurrency ${ind.load.concurrency}`
          : ''}
        . See <a href="/benchmarks/industry/" className="underline decoration-fd-border underline-offset-4 hover:decoration-fd-primary">Industry Standard Benchmarks</a> for
        the full per-case and per-route tables.
      </p>
    </div>
  );
}

export function BenchmarkReport({ scope }: { scope: string }) {
  const agg =
    scope === 'home'
      ? data.totals
      : scope === 'dsa'
        ? data.groups.dsa
        : scope === 'standardLibrary'
          ? data.groups.standardLibrary
          : data.categories[scope] ?? data.totals;
  const grouped = scope === 'home' || scope === 'dsa' || scope === 'standardLibrary';
  return (
    <div>
      <StatTiles agg={agg} />
      <Takeaway agg={agg} />
      <h2 className="mt-8 text-xl font-semibold tracking-tight">CP3 finishing positions</h2>
      <RankBar agg={agg} />
      <CaseLists agg={agg} showCategory={grouped} />
      <h2 className="mt-8 text-xl font-semibold tracking-tight">Language coverage</h2>
      <CoverageBars agg={agg} />
      <h2 className="mt-8 text-xl font-semibold tracking-tight">Memory use</h2>
      <RamSection agg={agg} showCategory={grouped} />
      <AllCases agg={agg} showCategory={grouped} />
      {scope === 'home' && (
        <>
          <h2 className="mt-8 text-xl font-semibold tracking-tight">Results by category</h2>
          <CategoryCards />
          <IndustryCard />
        </>
      )}
      <p className="mt-6 text-xs text-fd-muted-foreground">
        Figures are computed from <code>benchmarks/results.md</code> when the documentation is built or the
        development server starts. Each case page under Custom Benchmarks shows the recorded result for that
        case.
      </p>
    </div>
  );
}
