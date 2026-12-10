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
}

interface BenchData {
  totals: Agg;
  categories: Record<string, Agg>;
  groups: { dsa: Agg; standardLibrary: Agg };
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
  ];
  return (
    <div className="my-6 grid grid-cols-2 gap-3 lg:grid-cols-4">
      {tiles.map((t) => (
        <div key={t.label} className="rounded-xl border border-fd-border bg-fd-card px-4 py-3">
          <div className="text-2xl font-semibold tracking-tight text-fd-foreground">{t.value}</div>
          <div className="mt-1 text-xs text-fd-muted-foreground">{t.label}</div>
        </div>
      ))}
    </div>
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
        Distribution of CP3 finishing positions across {agg.counted} recorded cases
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
        Number of recorded cases in which each language is present: {top.map((t) => `${t.lang} ${t.count}`).join(' · ')}.
      </p>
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
            {fmtRank(agg)}
          </div>
        </a>
      ))}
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
  return (
    <div>
      <StatTiles agg={agg} />
      <h2 className="mt-8 text-xl font-semibold tracking-tight">CP3 finishing positions</h2>
      <RankBar agg={agg} />
      <CaseLists agg={agg} showCategory={scope === 'home' || scope === 'dsa' || scope === 'standardLibrary'} />
      <h2 className="mt-8 text-xl font-semibold tracking-tight">Language coverage</h2>
      <CoverageBars agg={agg} />
      {scope === 'home' && (
        <>
          <h2 className="mt-8 text-xl font-semibold tracking-tight">Results by category</h2>
          <CategoryCards />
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
