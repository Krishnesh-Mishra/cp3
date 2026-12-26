import Link from '@/components/latest-link';
import benchData from './benchmark-data.json';
import { XkcdBar, XkcdPie } from './benchmark-charts';

// Hand-written Overview pages (docs/content/benchmarks/overview/**) render
// these components; every number comes from benchmark-data.json, regenerated
// from both benchmarks results files on each `npm run dev` / `npm run build`.

interface Agg {
  total: number;
  withResults: number;
  counted: number;
  firstCount: number;
  medianRank: number | null;
  medianDeficit: number | null;
  rankDist: number[];
  coverage: { lang: string; count: number }[];
  ramCounted: number;
  lowestRssCount: number;
  medianCp3Rss: number | null;
  medianRssRatio: number | null;
  medianRssByLang: { lang: string; medianRss: number }[];
}

interface BenchData {
  totals: Agg;
  categories: Record<string, Agg>;
  groups: { dsa: Agg; standardLibrary: Agg };
  reports: Record<string, Agg>;
  suites: { name: string; title: string; workloads: { name: string; url: string; recorded: boolean }[] }[];
}

const data = benchData as unknown as BenchData;

function fmtRank(agg: Agg): string {
  return agg.medianRank == null ? '—' : String(agg.medianRank);
}

function StatTiles({ agg, memory, showMemory }: { agg: Agg; memory: boolean; showMemory: boolean }) {
  const firstPct = agg.counted > 0 ? Math.round((agg.firstCount / agg.counted) * 100) : 0;
  const tiles = [
    { label: 'Compared workloads', value: String(agg.counted) },
    { label: memory ? 'Lowest memory use' : 'Ranked first', value: String(agg.firstCount) + ' (' + firstPct + '%)' },
    { label: 'Median rank of CP3', value: fmtRank(agg) },
  ];
  if (memory || showMemory) {
    tiles.push({ label: 'Median CP3 peak memory', value: agg.medianCp3Rss == null ? '—' : String(agg.medianCp3Rss) + ' MiB' });
  }
  if (!memory && agg.medianDeficit != null) {
    tiles.push({ label: 'Median gap when behind', value: String(agg.medianDeficit) + '×' });
  }
  return (
    <div className="my-6 grid grid-cols-2 gap-3 lg:grid-cols-3">
      {tiles.map((t) => (
        <div key={t.label} className="rounded-xl border border-fd-border bg-fd-card px-3 py-3 sm:px-4">
          <div className="text-xl font-semibold tracking-tight text-fd-foreground sm:text-2xl">{t.value}</div>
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
    </div>
  );
}

function RamSection({ agg }: { agg: Agg }) {
  if (!agg.medianRssByLang.length) return null;
  return (
    <div className="my-4">
      <XkcdBar
        labels={agg.medianRssByLang.map(row => row.lang)}
        data={agg.medianRssByLang.map(row => row.medianRss)}
        colors={['#3aa981']}
      />
      <p className="mt-2 text-xs text-fd-muted-foreground">
        Median peak resident memory in MiB across each language’s measured workloads.
      </p>
    </div>
  );
}

export function IndustrySuiteIndex() {
  const total = data.suites.reduce((sum, suite) => sum + suite.workloads.length, 0);
  return (
    <div className="not-prose">
      <div className="my-4 grid grid-cols-2 gap-3">
        <div className="rounded-xl border border-fd-border bg-fd-card p-4">
          <div className="text-2xl font-semibold">{data.suites.length}</div>
          <div className="text-sm text-fd-muted-foreground">Industry suites</div>
        </div>
        <div className="rounded-xl border border-fd-border bg-fd-card p-4">
          <div className="text-2xl font-semibold">{total}</div>
          <div className="text-sm text-fd-muted-foreground">Workloads</div>
        </div>
      </div>
      <div className="grid gap-3 sm:grid-cols-2">
        {data.suites.map(suite => (
          <Link version="next" key={suite.name} href={`/benchmarks/industry/${suite.name}/`}
            className="rounded-xl border border-fd-border bg-fd-card px-4 py-4 hover:border-fd-primary/60 transition-colors">
            <div className="font-semibold">{suite.title}</div>
            <div className="text-sm text-fd-muted-foreground mt-1">
              {suite.workloads.length} cases · {suite.workloads.filter(workload=>workload.recorded).length} with results
            </div>
            <div className="mt-2 text-sm text-fd-primary">View benchmarks →</div>
          </Link>
        ))}
      </div>
    </div>
  );
}

function CollectionCards() {
  const collections = [
    { name:'Custom Benchmarks', href:'/benchmarks/custom/', agg:data.reports.customHome },
    { name:'Industry Standard Benchmarks', href:'/benchmarks/industry/', agg:data.reports.industryHome },
  ];
  return (
    <div className="my-6 grid gap-3 sm:grid-cols-2">
      {collections.map(({name,href,agg}) => (
        <Link version="next" key={name} href={href} className="rounded-xl border border-fd-border bg-fd-card px-4 py-4 hover:border-fd-primary/60 transition-colors">
          <div className="font-semibold">{name}</div>
          <div className="text-sm text-fd-muted-foreground mt-1">{agg.total} cases and routes · {agg.counted} compared</div>
          <div className="text-sm text-fd-muted-foreground">CP3 first in {agg.firstCount} · median rank {fmtRank(agg)}</div>
        </Link>
      ))}
    </div>
  );
}

export function BenchmarkReport({ scope }: { scope: string }) {
  const memory = scope === 'memory' || scope.endsWith('Memory');
  const agg = data.reports[scope]
    ?? (scope === 'dsa' ? data.groups.dsa
      : scope === 'standardLibrary' ? data.groups.standardLibrary
      : data.categories[scope] ?? data.totals);
  const sections = scope === 'home';
  return (
    <div>
      <StatTiles agg={agg} memory={memory} showMemory={sections} />
      <h2 className="mt-8 text-xl font-semibold tracking-tight">{memory ? 'CP3 memory-use positions' : 'CP3 performance positions'}</h2>
      <RankBar agg={agg} />
      {memory || sections ? (
        <>
          <h2 className="mt-8 text-xl font-semibold tracking-tight">Peak memory by language</h2>
          <RamSection agg={agg} />
        </>
      ) : null}
      <h2 className="mt-8 text-xl font-semibold tracking-tight">Language coverage</h2>
      <CoverageBars agg={agg} />
      {sections && (
        <>
          <h2 className="mt-8 text-xl font-semibold tracking-tight">Benchmark collections</h2>
          <CollectionCards />
        </>
      )}
    </div>
  );
}
