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

// Internal-only cases that must never appear anywhere on the site
// (pages, listings, or aggregated overview figures).
const EXCLUDED_CASES = new Set(['dev-reload', 'giant-repo-dev-reload']);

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

// In MDX/GFM tables a pipe inside a backtick span still splits the cell,
// which breaks the span and can turn `{...}` inside it into a JS expression
// (e.g. `format!("{prompt}|suffix-{id}")`). Escape pipes inside code spans
// on table rows; already-escaped pipes are left alone.
function escapeTablePipes(seg) {
  return seg.split('\n').map((line) => {
    if (!/^\s*\|/.test(line)) return line;
    let out = '';
    let inCode = false;
    for (let i = 0; i < line.length; i++) {
      const ch = line[i];
      if (ch === '`') {
        inCode = !inCode;
        out += ch;
      } else if (inCode && ch === '|' && line[i - 1] !== '\\') {
        out += '\\|';
      } else {
        out += ch;
      }
    }
    return out;
  }).join('\n');
}

function sanitize(md) {
  let fixed = md.replace(/^(\s*)```cp3(\s*)$/gm, '$1```ts$2');
  // excluded internal cases must never appear anywhere, including inside
  // provenance lines of other cases' recorded results
  for (const ex of EXCLUDED_CASES) {
    fixed = fixed.split(`${ex},`).join('').split(`,${ex}`).join('').split(ex).join('');
  }
  fixed = fixed.split('\n').map((l) => (l.includes('_Updated') ? l.replace(/ {2,}/g, ' ') : l)).join('\n');
  return fixed
    .split(/(```[\s\S]*?```)/g)
    .map((seg, i) => (i % 2 === 1 ? seg : escapeTablePipes(escapeMdx(rewriteLinks(seg)))))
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
  const blocks = [...sec.replace(/\r\n/g, '\n').matchAll(/```[\s\S]*?```/g)]
    .map((m) => m[0].replace(/^```[^\n]*\n/, '').replace(/\n```$/, ''));
  const rows = [];
  for (const block of blocks) {
    const lines = block.split('\n');
    // rows follow the column header line (contains "vs cp3"); separators vary
    // (ASCII dashes, box-drawing dashes, spaced dash segments)
    const start = lines.findIndex((l) => l.includes('vs cp3'));
    if (start < 0) continue;
    const header = lines[start];
    const rssIdx = header.indexOf('RSS');
    const binIdx = rssIdx >= 0 ? header.indexOf('bin', rssIdx) : -1;
    const rssOf = (line) => {
      if (rssIdx < 0) return null;
      const slice = line.slice(rssIdx, binIdx > rssIdx ? binIdx : undefined).trim();
      const v = Number(slice);
      return Number.isFinite(v) ? v : null;
    };
    const cols = [...header.matchAll(/\S+/g)].map((m) => ({ word: m[0], index: m.index, end: m.index + m[0].length }));
    const colVal = (line, word, endWord = word) => {
      const i = cols.findIndex((c) => c.word === word);
      const j = cols.findIndex((c) => c.word === endWord);
      if (i < 0 || j < 0) return null;
      // numeric columns are right-aligned to the header word's right edge;
      // the window runs from the previous header word's right edge to the
      // end word's right edge, and the value is its last numeric token
      const from = i > 0 ? cols[i - 1].end : 0;
      const slice = line.slice(from, cols[j].end);
      const nums = slice.match(/-?\d[\d,]*(?:\.\d+)?/g);
      if (!nums) return null;
      const v = Number(nums[nums.length - 1].replace(/,/g, ''));
      return Number.isFinite(v) ? v : null;
    };
    // "RSS MiB" is a two-word column: values right-align to the end of "MiB"
    const rssVal = (line) => colVal(line, 'RSS', cols.some((c) => c.word === 'MiB') ? 'MiB' : 'RSS') ?? rssOf(line);
    // two-word timing columns ("median ms", "p95 ms", …): the end word must be
    // the first occurrence at/after the start word, or "best ms" would reuse
    // the earlier "median ms" column edge
    const colAfter = (line, word, endWord) => {
      const i = cols.findIndex((c) => c.word === word);
      if (i < 0) return null;
      const j = cols.findIndex((c, k) => k >= i && c.word === endWord);
      if (j < 0) return null;
      const from = i > 0 ? cols[i - 1].end : 0;
      const nums = line.slice(from, cols[j].end).match(/-?\d[\d,]*(?:\.\d+)?/g);
      if (!nums) return null;
      const v = Number(nums[nums.length - 1].replace(/,/g, ''));
      return Number.isFinite(v) ? v : null;
    };
    const okRunOf = (line) => {
      const i = cols.findIndex((c) => c.word === 'ok/run');
      if (i < 0) return null;
      const from = i > 0 ? cols[i - 1].end : 0;
      const m = line.slice(from, cols[i].end).match(/(\d+)\s*\/\s*(\d+)/);
      return m ? `${m[1]}/${m[2]}` : null;
    };
    const isNet = cols.some((c) => c.word === 'req/s');
    const failed = [];
    for (const line of lines.slice(start + 1)) {
      const trimmed = line.trim();
      if (trimmed.startsWith('gate:')) break;
      if (!trimmed) continue;
      const fx = trimmed.match(/^x\s+([a-z][a-z0-9-]*)\s+(.*)$/);
      if (fx) {
        failed.push({ lang: fx[1], kind: 'failed', x: null, note: fx[2].trim(), rss: null, reqPerSec: null });
        continue;
      }
      const m = line.match(/^\s*([a-z][a-z0-9-]*)\s+(.*)$/);
      if (!m || m[1] === 'x') continue;
      const vs = line.match(/(\d+(?:\.\d+)?)x\s+(faster|slower)/);
      const isBase = /\bbaseline\b/.test(line);
      if (!vs && !isBase && !line.includes('no run')) continue;
      rows.push({
        lang: m[1],
        kind: isBase ? 'baseline' : vs ? vs[2] : 'none',
        x: vs ? Number(vs[1]) : null,
        rss: rssVal(line),
        reqPerSec: colVal(line, 'req/s'),
        medianMs: colAfter(line, 'median', 'ms'),
        bestMs: colAfter(line, 'best', 'ms'),
        p50Ms: colAfter(line, 'p50', 'ms'),
        p95Ms: colAfter(line, 'p95', 'ms'),
        bootMs: colAfter(line, 'boot', 'ms'),
        okRun: okRunOf(line),
        errors: colVal(line, 'errors'),
        binKiB: colAfter(line, 'bin', 'KiB'),
        ...(isNet ? { rpsCv: colAfter(line, 'RPS', 'CV%') } : { cv: colAfter(line, 'CV%', 'CV%') }),
      });
    }
    // build-failed notes trail the table; merge into the language's own row
    // when it has one (keeps one row per language), else append after the
    // ranked rows so ranks (index-based) are unaffected
    for (const f of failed) {
      const existing = rows.find((r) => r.lang === f.lang);
      if (existing) existing.note = f.note;
      else rows.push(f);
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
  const brief = (c) => ({
    name: c.name, url: c.url, category: c.category, margin: c.margin, deficit: c.deficit,
    cp3Rss: c.cp3Rss, minOtherRss: c.minOtherRss, rssRatio: c.rssRatio,
  });
  const ramCases = counted.filter((c) => c.rssRatio != null);
  const rssByLang = new Map();
  for (const c of counted) {
    for (const r of c.rows) {
      if (r.rss == null) continue;
      if (!rssByLang.has(r.lang)) rssByLang.set(r.lang, []);
      rssByLang.get(r.lang).push(r.rss);
    }
  }
  const medianRssByLang = [...rssByLang.entries()]
    .filter(([, vals]) => vals.length >= 3)
    .map(([lang, vals]) => ({ lang, medianRss: median(vals) }))
    .sort((a, b) => a.medianRss - b.medianRss)
    .slice(0, 8);
  const tableSort = (a, b) =>
    (b.deficit ?? -1) - (a.deficit ?? -1) || (b.margin ?? -1) - (a.margin ?? -1);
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
    ramCounted: ramCases.length,
    lowestRssCount: counted.filter((c) => c.cp3IsLowestRss).length,
    medianCp3Rss: median(counted.filter((c) => c.cp3Rss != null).map((c) => c.cp3Rss)),
    medianRssRatio: median(ramCases.map((c) => c.rssRatio)),
    medianRssByLang,
    lowestRss: counted.filter((c) => c.cp3IsLowestRss && c.minOtherRss != null && c.cp3Rss != null)
      .sort((a, b) => b.minOtherRss / b.cp3Rss - a.minOtherRss / a.cp3Rss).slice(0, 3).map(brief),
    highestRss: ramCases.filter((c) => c.rssRatio > 1).sort((a, b) => b.rssRatio - a.rssRatio).slice(0, 3).map(brief),
    casesTable: [...counted].sort(tableSort).map(brief),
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
      .filter((e) => e.isDirectory()).map((e) => e.name).sort();
    const caseFiles = [];
    const listing = [];
    caseDirs.forEach((caseName, idx) => {
      if (EXCLUDED_CASES.has(caseName)) return;
      // case pages are .mdx (not .md) so the injected <CaseResults> component
      // and its import are compiled as MDX; plain .md would render them as text
      const fname = `${String(idx + 1).padStart(2, '0')}-${caseName}.mdx`;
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
      const cp3Row = cp3Idx >= 0 ? rows[cp3Idx] : null;
      const otherRss = rows.filter((r) => r.lang !== 'cp3' && r.rss != null).map((r) => r.rss);
      const minOtherRss = otherRss.length ? Math.min(...otherRss) : null;
      const cp3Rss = cp3Row && cp3Row.rss != null ? cp3Row.rss : null;
      catCases.push({
        name: caseName,
        category: cat,
        url: `/benchmarks/custom/${cat}/${fname.replace(/\.mdx$/, '')}/`,
        hasSection: sections.has(caseName),
        rank,
        margin: rank === 1 && rows[1] && rows[1].kind === 'slower' ? rows[1].x : null,
        deficit: rank != null && rank > 1 && rows[0] && rows[0].kind === 'faster' ? rows[0].x : null,
        langs: rows.map((r) => r.lang),
        rows,
        cp3Rss,
        minOtherRss,
        cp3IsLowestRss: cp3Rss != null && minOtherRss != null && cp3Rss <= minOtherRss,
        rssRatio: cp3Rss != null && minOtherRss != null && minOtherRss > 0 ? Math.round((cp3Rss / minOtherRss) * 100) / 100 : null,
      });
      const displayRows = rows.map((r) => {
        const o = { lang: r.lang, kind: r.kind, x: r.x };
        for (const k of ['note', 'medianMs', 'bestMs', 'p50Ms', 'p95Ms', 'bootMs', 'okRun', 'reqPerSec', 'cv', 'rpsCv', 'errors', 'rss', 'binKiB']) {
          if (r[k] != null) o[k] = r[k];
        }
        return o;
      });
      const resultsImport = displayRows.length
        ? 'import { CaseResults } from "@/components/benchmark-case-results";\n\n'
        : '';
      const resultsComponent = displayRows.length
        ? `<CaseResults data={${JSON.stringify(displayRows)}} />\n\n`
        : '';
      put(path.join('custom', cat, fname),
        frontmatter(caseName, desc || null) + resultsImport + body + '\n\n## Results\n\n' + resultsComponent + resultsBody(caseName, sections) + '\n');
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
  const featuredRows = parseCaseRows(sections.get('health-server-multi'))
    .filter((r) => r.reqPerSec != null)
    .map((r) => ({ lang: r.lang, reqPerSec: r.reqPerSec, rss: r.rss }));
  const benchData = {
    featured: {
      case: 'health-server-multi',
      url: '/benchmarks/custom/network/02-health-server-multi/',
      rows: featuredRows,
    },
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
