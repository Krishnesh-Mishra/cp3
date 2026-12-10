// Dynamic Benchmarks pages: parses ../../benchmarks/custom/** (case READMEs)
// and ../../benchmarks/results.md (latest-by-test sections) and (re)generates
// docs/content/benchmarks/**. Runs automatically at `npm run dev`
// (scripts/dev.mjs also watches for changes) and at `npm run build`.
// Only changed files are written, so unrelated edits do not dirty the tree.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const siteDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const repoRoot = path.resolve(siteDir, '..', '..');
const BENCH = path.join(repoRoot, 'benchmarks');
const SRC = path.join(BENCH, 'custom');
const RESULTS_FILE = path.join(BENCH, 'results.md');
const OUT = path.join(repoRoot, 'docs', 'content', 'benchmarks');

const CAT_TITLES = {
  compute: 'Compute',
  'dsa-array': 'DSA: array',
  'dsa-map': 'DSA: map',
  'dsa-object': 'DSA: object',
  'dsa-string': 'DSA: string',
  memory: 'Memory',
  network: 'Network',
  stdlib: 'Standard library',
};

function findReadme(dir) {
  if (!fs.existsSync(dir)) return null;
  const hit = fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isFile() && e.name.toLowerCase() === 'readme.md')
    .sort((a, b) => a.name.localeCompare(b.name))[0];
  return hit ? path.join(dir, hit.name) : null;
}

function rewriteLinks(seg) {
  return seg.replace(/(!?)\[([^\]]*)\]\(([^)\s]+)(?:\s+"[^"]*")?\)/g, (m, bang, label, target) => {
    if (bang === '!') return label;
    if (/^(https?:\/\/|mailto:|#|\/)/.test(target)) return m;
    if (target.includes('results.md')) return '`benchmarks/results.md`';
    return label;
  });
}

function escapeMdx(seg) {
  return seg.split(/(`[^`]*`)/g).map((part, i) =>
    i % 2 === 1 ? part : part.replace(/</g, '\\<').replace(/\{/g, '\\{'),
  ).join('');
}

// Internal-only benchmark cases that must never appear on the public site.
const EXCLUDED_CASES = new Set(['dev-reload', 'giant-repo-dev-reload']);

function scrubExcludedCases(seg) {
  return seg
    .replace(/giant-repo-dev-reload,\s*/g, '')
    .replace(/,\s*giant-repo-dev-reload/g, '')
    .replace(/dev-reload,\s*/g, '')
    .replace(/,\s*dev-reload/g, '')
    .replace(/giant-repo-dev-reload/g, '')
    .replace(/dev-reload/g, '');
}

function sanitize(md) {
  const fixed = md.replace(/^(\s*)```cp3(\s*)$/gm, '$1```ts$2');
  return fixed
    .split(/(```[\s\S]*?```)/g)
    .map((seg, i) => (i % 2 === 1 ? seg : scrubExcludedCases(escapeMdx(rewriteLinks(seg)))))
    .join('');
}

function dropFirstH1(md) {
  const lines = md.split('\n');
  for (let i = 0; i < lines.length; i++) {
    if (lines[i].trim() === '') continue;
    if (lines[i].startsWith('# ')) lines.splice(i, 1);
    break;
  }
  return lines.join('\n').replace(/^\n+/, '').replace(/\n+$/, '');
}

function firstPara(md) {
  for (const block of dropFirstH1(md).split(/\n\s*\n/)) {
    const b = block.trim();
    if (!b || '#-|*>`'.includes(b[0]) || /^\d+\./.test(b)) continue;
    const clean = b
      .replace(/\[([^\]]*)\]\([^)]*\)/g, '$1')
      .replace(/[*_`]/g, '')
      .replace(/\s+/g, ' ')
      .trim();
    return clean.length > 180 ? clean.slice(0, 177).replace(/\s+\S*$/, '') + '...' : clean;
  }
  return '';
}

function frontmatter(title, desc) {
  let fm = '---\ntitle: ' + JSON.stringify(title) + '\n';
  if (desc) fm += 'description: ' + JSON.stringify(desc) + '\n';
  return fm + '---\n';
}

function parseResults() {
  const text = fs.existsSync(RESULTS_FILE) ? fs.readFileSync(RESULTS_FILE, 'utf8') : '';
  const sections = new Map();
  const re = /<!-- test:([A-Za-z0-9-]+):start -->([\s\S]*?)<!-- test:\1:end -->/g;
  let m;
  while ((m = re.exec(text)) !== null) sections.set(m[1], m[2]);
  return sections;
}

function parseCaseRows(sec) {
  if (!sec) return [];
  const blocks = [...sec.matchAll(/```[\s\S]*?```/g)]
    .map((m) => m[0].replace(/^```[^\n]*\n/, '').replace(/\n```$/, ''));
  const rows = [];
  for (const block of blocks) {
    const lines = block.split('\n');
    // rows follow the column header line (contains "vs cp3"); separators vary
    // (ASCII dashes, box-drawing dashes, spaced dash segments)
    const start = lines.findIndex((l) => l.includes('vs cp3'));
    if (start < 0) continue;
    for (const line of lines.slice(start + 1)) {
      const trimmed = line.trim();
      if (trimmed.startsWith('gate:')) break;
      if (!trimmed) continue;
      const m = line.match(/^\s*([a-z][a-z0-9-]*)\s+(.*)$/);
      if (!m || m[1] === 'x') continue;
      const vs = line.match(/(\d+(?:\.\d+)?)x\s+(faster|slower)/);
      const isBase = /\bbaseline\b/.test(line);
      if (!vs && !isBase && !line.includes('no run')) continue;
      rows.push({ lang: m[1], kind: isBase ? 'baseline' : vs ? vs[2] : 'none', x: vs ? Number(vs[1]) : null });
    }
    if (rows.length) break;
  }
  return rows;
}

function median(nums) {
  if (!nums.length) return null;
  const s = [...nums].sort((a, b) => a - b);
  const mid = Math.floor(s.length / 2);
  return s.length % 2 ? s[mid] : Math.round(((s[mid - 1] + s[mid]) / 2) * 100) / 100;
}

function aggregate(list) {
  const counted = list.filter((c) => c.rank != null);
  const rankDist = [0, 0, 0, 0];
  for (const c of counted) rankDist[Math.min(c.rank, 4) - 1]++;
  const coverage = new Map();
  for (const c of list) for (const l of c.langs) coverage.set(l, (coverage.get(l) || 0) + 1);
  const brief = ({ name, url, category, margin, deficit }) => ({ name, url, category, margin, deficit });
  return {
    total: list.length,
    withResults: list.filter((c) => c.hasSection).length,
    counted: counted.length,
    firstCount: counted.filter((c) => c.rank === 1).length,
    medianRank: median(counted.map((c) => c.rank)),
    medianDeficit: median(counted.filter((c) => c.deficit != null).map((c) => c.deficit)),
    rankDist,
    strongest: counted.filter((c) => c.margin != null).sort((a, b) => b.margin - a.margin).slice(0, 3).map(brief),
    weakest: counted.filter((c) => c.deficit != null).sort((a, b) => b.deficit - a.deficit).slice(0, 3).map(brief),
    coverage: [...coverage.entries()].map(([lang, count]) => ({ lang, count })).sort((a, b) => b.count - a.count || a.lang.localeCompare(b.lang)),
  };
}

function resultsBody(name, sections) {
  const sec = sections.get(name);
  if (sec == null) return 'No recorded result for this case is present in `benchmarks/results.md`.';
  const body = sanitize(sec.split('\n').filter((l) => !l.startsWith('### ')).join('\n')).trim();
  return body || 'No recorded result for this case is present in `benchmarks/results.md`.';
}

export function generateBenchmarks() {
  const sections = parseResults();
  const files = new Map(); // absolute path -> content
  const put = (rel, content) => files.set(path.join(OUT, rel), content);
  const noResults = [];
  let withResults = 0;
  let caseCount = 0;

  const cats = fs.existsSync(SRC)
    ? fs.readdirSync(SRC, { withFileTypes: true }).filter((e) => e.isDirectory()).map((e) => e.name).sort()
    : [];

  const allCases = [];
  const byCat = {};
  for (const cat of cats) {
    const catCases = [];
    const catDir = path.join(SRC, cat);
    const caseDirs = fs.readdirSync(catDir, { withFileTypes: true })
      .filter((e) => e.isDirectory()).map((e) => e.name)
      .filter((name) => !EXCLUDED_CASES.has(name)).sort();
    const caseFiles = [];
    const listing = [];
    caseDirs.forEach((caseName, idx) => {
      const fname = `${String(idx + 1).padStart(2, '0')}-${caseName}.md`;
      caseFiles.push(fname);
      listing.push(`- [${caseName}](./${fname})`);
      caseCount++;
      const readme = findReadme(path.join(catDir, caseName));
      let body;
      let desc = '';
      if (readme) {
        const raw = fs.readFileSync(readme, 'utf8');
        body = sanitize(dropFirstH1(raw)).trim();
        desc = firstPara(raw);
      } else {
        const entries = fs.readdirSync(path.join(catDir, caseName)).sort().join(', ');
        body = `This case has no README in the repository. The case directory (\`benchmarks/custom/${cat}/${caseName}/\`) contains: ${entries}.`;
      }
      if (sections.has(caseName)) withResults++; else noResults.push(caseName);
      const rows = parseCaseRows(sections.get(caseName));
      const cp3Idx = rows.findIndex((r) => r.lang === 'cp3');
      const rank = cp3Idx >= 0 ? cp3Idx + 1 : null;
      catCases.push({
        name: caseName,
        category: cat,
        url: `/benchmarks/custom/${cat}/${fname.slice(0, -3)}/`,
        hasSection: sections.has(caseName),
        rank,
        margin: rank === 1 && rows[1] && rows[1].kind === 'slower' ? rows[1].x : null,
        deficit: rank != null && rank > 1 && rows[0] && rows[0].kind === 'faster' ? rows[0].x : null,
        langs: rows.map((r) => r.lang),
      });
      put(path.join('custom', cat, fname),
        frontmatter(caseName, desc || null) + body + '\n\n## Results\n\n' + resultsBody(caseName, sections) + '\n');
    });
    const catTitle = CAT_TITLES[cat] || cat.replace(/-/g, ' ').replace(/^./, (c) => c.toUpperCase());
    const catReadme = findReadme(catDir);
    let catBody = '';
    if (catReadme) catBody = sanitize(dropFirstH1(fs.readFileSync(catReadme, 'utf8'))).trim();
    put(path.join('custom', cat, 'index.md'),
      frontmatter(catTitle) + (catBody ? catBody + '\n\n' : '') + '## Cases\n\n' + listing.join('\n') + '\n');
    put(path.join('custom', cat, 'meta.json'), JSON.stringify({
      title: catTitle, defaultOpen: false, pagesIndex: 'index', pages: ['index', ...caseFiles],
    }, null, 2) + '\n');
    byCat[cat] = aggregate(catCases);
    allCases.push(...catCases);
  }

  // aggregate data for the hand-written Overview pages (benchmark-data.json,
  // imported by components/benchmark-overview.tsx)
  const dsaCases = allCases.filter((c) => c.category.startsWith('dsa-'));
  const benchData = {
    totals: aggregate(allCases),
    categories: byCat,
    groups: {
      dsa: aggregate(dsaCases),
      standardLibrary: aggregate(allCases.filter((c) => c.category === 'network' || c.category === 'stdlib')),
    },
  };
  const dataFile = path.join(siteDir, 'components', 'benchmark-data.json');
  const dataContent = JSON.stringify(benchData, null, 1) + '\n';
  if (!fs.existsSync(dataFile) || fs.readFileSync(dataFile, 'utf8') !== dataContent) {
    const tmp = `${dataFile}.tmp-${process.pid}`;
    fs.writeFileSync(tmp, dataContent, 'utf8');
    fs.renameSync(tmp, dataFile);
  }

  const customReadme = findReadme(SRC);
  let customBody = '';
  if (customReadme) customBody = sanitize(dropFirstH1(fs.readFileSync(customReadme, 'utf8'))).trim();
  const catListing = cats.map((cat) => {
    const n = fs.readdirSync(path.join(SRC, cat), { withFileTypes: true })
      .filter((e) => e.isDirectory() && !EXCLUDED_CASES.has(e.name)).length;
    return `- [${CAT_TITLES[cat] || cat}](./${cat}/index.md) — ${n} cases`;
  });
  put(path.join('custom', 'index.md'),
    frontmatter('Custom Benchmarks', 'Custom benchmark cases grouped by category, with the latest recorded result for each case.')
    + (customBody ? customBody + '\n\n' : '') + '## Categories\n\n' + catListing.join('\n') + '\n');
  put(path.join('custom', 'meta.json'), JSON.stringify({
    title: 'Custom Benchmarks', description: 'Custom benchmark cases grouped by category',
    root: true, defaultOpen: false, pagesIndex: 'index', pages: ['index', ...cats],
  }, null, 2) + '\n');

  put('00-overview.md', frontmatter('Benchmarks', 'Benchmark cases and recorded results for CP3 and comparison languages.')
    + 'This section publishes benchmark cases and their recorded results.\n\n'
    + '## Custom Benchmarks\n\n'
    + 'Custom Benchmarks are the benchmark cases maintained in this repository, grouped by category. Each case page reproduces the case README, followed by the latest recorded result for that case from `benchmarks/results.md`.\n\n'
    + '[Custom Benchmarks](./custom/index.md)\n\n'
    + '## Industry Standard Benchmarks\n\n'
    + 'Industry-standard benchmark suites will be published in this section. Results are not yet available.\n\n'
    + '[Industry Standard Benchmarks](./industry/index.md)\n');
  put('meta.json', JSON.stringify({
    title: 'Benchmarks', description: 'Benchmark cases and recorded results',
    root: true, defaultOpen: false, pagesIndex: '00-overview',
    pages: ['00-overview', 'overview', 'custom', 'industry'],
  }, null, 2) + '\n');

  put(path.join('industry', 'index.md'),
    frontmatter('Industry Standard Benchmarks', 'Industry-standard benchmark results.')
    + '## Coming soon\n\n'
    + 'Industry-standard benchmark results have not been published yet. This section is reserved for standardised benchmark suites maintained outside this repository.\n\n'
    + 'Custom benchmark cases are available under [Custom Benchmarks](../custom/index.md).\n');
  put(path.join('industry', 'meta.json'), JSON.stringify({
    title: 'Industry Standard Benchmarks', root: true, defaultOpen: false,
    pagesIndex: 'index', pages: ['index'],
  }, null, 2) + '\n');

  // write only changed files; delete stale generated files
  let written = 0;
  for (const [file, content] of files) {
    const existing = fs.existsSync(file) ? fs.readFileSync(file, 'utf8') : null;
    if (existing !== content) {
      fs.mkdirSync(path.dirname(file), { recursive: true });
      const tmp = `${file}.tmp-${process.pid}`;
      fs.writeFileSync(tmp, content, 'utf8');
      fs.renameSync(tmp, file);
      written++;
    }
  }
  let removed = 0;
  const customOut = path.join(OUT, 'custom');
  if (fs.existsSync(customOut)) {
    const walk = (dir) => {
      for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
        const p = path.join(dir, e.name);
        if (e.isDirectory()) walk(p);
        else if (!files.has(p)) { fs.unlinkSync(p); removed++; }
      }
    };
    walk(customOut);
  }
  return { cases: caseCount, withResults, noResults, written, removed };
}

const IGNORED = new Set(['.cache', 'node_modules', '.cp3', 'target', '__pycache__', '.git']);

export function watchBenchmarks(onRegen) {
  let timer = null;
  const trigger = () => {
    clearTimeout(timer);
    timer = setTimeout(() => {
      try {
        const stats = generateBenchmarks();
        onRegen?.(stats);
      } catch (err) {
        console.error('[benchmarks] regeneration failed:', err);
      }
    }, 300);
  };
  const relevant = (filename) => {
    if (!filename) return true;
    return !String(filename).split(/[\\/]/).some((part) => IGNORED.has(part));
  };
  const watchers = [];
  if (fs.existsSync(SRC)) {
    watchers.push(fs.watch(SRC, { recursive: true }, (_e, filename) => {
      if (relevant(filename)) trigger();
    }));
  }
  if (fs.existsSync(RESULTS_FILE)) {
    watchers.push(fs.watch(RESULTS_FILE, () => trigger()));
  }
  return () => watchers.forEach((w) => w.close());
}

const isMain = process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url);
if (isMain) {
  const stats = generateBenchmarks();
  console.log(`[benchmarks] generated: ${stats.cases} cases (${stats.withResults} with results), ${stats.written} written, ${stats.removed} removed`);
  if (process.argv.includes('--watch')) {
    console.log('[benchmarks] watching benchmarks/ for changes...');
    const close = watchBenchmarks((s) =>
      console.log(`[benchmarks] regenerated: ${s.written} written, ${s.removed} removed`));
    process.on('SIGINT', () => { close(); process.exit(0); });
    process.on('SIGTERM', () => { close(); process.exit(0); });
  }
}
