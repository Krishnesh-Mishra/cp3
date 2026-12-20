// Dynamic Benchmarks pages: parses benchmark case READMEs
// and both suites' results.md (latest-by-test sections) and (re)generates
// docs/content/benchmarks/**. Runs automatically at `npm run dev`
// (scripts/dev.mjs also watches for changes) and at `npm run build`.
// Only changed files are written, so unrelated edits do not dirty the tree.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { homeHighlights } from './home-highlights.mjs';

const siteDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const repoRoot = path.resolve(siteDir, '..', '..');
const BENCH = path.join(repoRoot, 'benchmarks');
const SRC = path.join(BENCH, 'custom', 'cases');
const INDUSTRY_SRC = path.join(BENCH, 'industry', 'cases');
const RESULTS_FILE = path.join(BENCH, 'custom', 'results.md');
const INDUSTRY_RESULTS_FILE = path.join(BENCH, 'industry', 'results.md');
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

function customCategoryTitle(cat) {
  if (cat === 'native-install') return 'Native Install';
  return CAT_TITLES[cat] || cat.replace(/-/g, ' ').replace(/^./, (c) => c.toUpperCase());
}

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
    if (target.includes('results.md')) return '`benchmarks/custom/results.md`';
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

function parseResults(file = RESULTS_FILE) {
  const text = fs.existsSync(file) ? fs.readFileSync(file, 'utf8') : '';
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

function uniqueMemoryCases(cases) {
  const seen = new Set();
  return cases.filter(c => {
    if (!c.url.includes('/tech-empower/postgres/')) return true;
    if (seen.has(c.url)) return false;
    seen.add(c.url); return true;
  });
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
  const ramCases = uniqueMemoryCases(counted.filter((c) => c.rssRatio != null));
  const rssByLang = new Map();
  for (const c of ramCases) {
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
    lowestRssCount: ramCases.filter((c) => c.cp3IsLowestRss).length,
    medianCp3Rss: median(ramCases.map((c) => c.cp3Rss)),
    medianRssRatio: median(ramCases.map((c) => c.rssRatio)),
    medianRssByLang,
    lowestRss: ramCases.filter((c) => c.cp3IsLowestRss && c.minOtherRss != null && c.cp3Rss != null)
      .sort((a, b) => b.minOtherRss / b.cp3Rss - a.minOtherRss / a.cp3Rss).slice(0, 3).map(brief),
    highestRss: ramCases.filter((c) => c.rssRatio > 1).sort((a, b) => b.rssRatio - a.rssRatio).slice(0, 3).map(brief),
    casesTable: [...counted].sort(tableSort).map(brief),
  };
}

function resultsBody(name, sections) {
  const sec = sections.get(name);
  if (sec == null) return 'No recorded result for this case is present in `benchmarks/custom/results.md`.';
  const body = sanitize(sec.split('\n').filter((l) => !l.startsWith('### ')).join('\n')).trim();
  return body || 'No recorded result for this case is present in `benchmarks/custom/results.md`.';
}

// TechEmpower industry results (benchmarks/industry/results.md):
// recorded full-run rows parsed from the runner RESULT lines. The generator
// inlines them into the generated TechEmpower pages under
// industry/tech-empower/ (IndustryResults on the combined chapter page,
// IndustryDetailResults on the per-case detail pages, like CaseResults for
// custom cases) and summarises the charted rows into benchmark-data.json for
// the overview page. The industry landing page uses the same parsed rows.
const INDUSTRY_LANG_LABELS = {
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

function industryLangLabel(lang) {
  return INDUSTRY_LANG_LABELS[lang] ?? (lang ? lang.charAt(0).toUpperCase() + lang.slice(1) : lang);
}

function parseIndustryResults() {
  const sections = parseResults(INDUSTRY_RESULTS_FILE);
  const cases = {};
  const numeric = new Set(['rps', 'requests', 'errors', 'p50_ms', 'p95_ms', 'boot_ms',
    'peak_rss_mb', 'binary_kb', 'build_ms', 'attempts', 'successful_runs']);
  for (const name of ['plain', 'postgres', 'cache']) {
    const body = sections.get(`tech-empower-${name}`);
    if (!body) continue;
    const meta = body.match(/^Load: (.*); duration: ([\d.]+)s; concurrency: (\d+)$/m);
    const lines = body.split(/\r?\n/).filter(line => line.startsWith('|'));
    if (!meta || lines.length < 3) continue;
    const cells = line => line.slice(1, -1).split('|').map(cell => cell.trim());
    const headers = cells(lines[0]);
    const rows = lines.slice(2).map(line => Object.fromEntries(cells(line).map((cell, index) => {
      const field = headers[index];
      return [field, cell === '-' ? null : numeric.has(field) ? Number(cell) : cell];
    })));
    cases[name] = { task: `tech-empower/${name}`, rows,
      load: { method: meta[1], duration_seconds: Number(meta[2]), concurrency: Number(meta[3]) } };
  }
  const loads = Object.values(cases).map(c => c.load);
  const load = loads.length && loads.every(l => JSON.stringify(l) === JSON.stringify(loads[0]))
    ? loads[0] : null;
  return Object.keys(cases).length ? { cases, load } : null;
}

// All comparison ranks use verified measurements in the same case. Raw
// milliseconds, requests/sec, and RSS are never averaged across unlike workloads.
function measuredValue(row, memory = false) {
  if (row.kind === 'failed' || row.kind === 'none' || row.status === 'failed' || (row.errors ?? 0) > 0) return null;
  const value = memory ? row.rss : row.reqPerSec != null ? 1 / row.reqPerSec : row.medianMs;
  return Number.isFinite(value) && value > 0 ? value : null;
}
function comparableCase({ name, category, url, rows, hasSection, suite }, memory = false) {
  const ranked = rows.map(row => ({ row, value: measuredValue(row, memory) }))
    .filter(entry => entry.value != null).sort((a,b) => a.value - b.value);
  const cp3 = ranked.find(entry => entry.row.lang === 'cp3');
  const others = ranked.filter(entry => entry.row.lang !== 'cp3');
  const rank = cp3 && others.length ? 1 + others.filter(entry => entry.value < cp3.value).length : null;
  const rssRows = rows.filter(row => measuredValue(row, true) != null);
  const cp3Rss = rssRows.find(row => row.lang === 'cp3')?.rss ?? null;
  const otherRss = rssRows.filter(row => row.lang !== 'cp3').map(row => row.rss);
  const minOtherRss = otherRss.length ? Math.min(...otherRss) : null;
  const ratio = (a,b) => Math.round(a/b*100)/100;
  return {
    name, category, url, suite, hasSection, rows: memory ? rssRows : rows,
    langs: ranked.map(entry => entry.row.lang),
    rank, margin: rank === 1 ? ratio(others[0].value, cp3.value) : null,
    deficit: rank > 1 ? ratio(cp3.value, others[0].value) : null,
    cp3Rss, minOtherRss,
    cp3IsLowestRss: cp3Rss != null && minOtherRss != null && cp3Rss <= minOtherRss,
    rssRatio: cp3Rss != null && minOtherRss != null ? ratio(cp3Rss, minOtherRss) : null,
  };
}
function markdownTable(section) {
  if (!section) return [];
  const lines = section.split(/\r?\n/).filter(line => line.startsWith('|'));
  if (lines.length < 3) return [];
  const split = line => line.slice(1,-1).split('|').map(cell => cell.trim());
  const fields = split(lines[0]);
  return lines.slice(2).map(line => Object.fromEntries(split(line).map((cell,i) => [fields[i], cell])));
}
const numberCell = value => value == null || value === '-' || value === '—' || value === '' || !Number.isFinite(Number(value)) ? null : Number(value);
function timingRows(section) {
  const rows = markdownTable(section).filter(row => row.language && row.status);
  const baseline = rows.find(row => row.language === 'cp3' && row.status === 'pass');
  const base = numberCell(baseline?.median_ms);
  return rows.map(row => {
    const valid = row.status === 'pass';
    const medianMs = valid ? numberCell(row.median_ms) : null;
    const ratio = base && medianMs ? Math.round(Math.max(base / medianMs, medianMs / base) * 100) / 100 : null;
    return { lang: row.language, status: row.status, kind: !valid ? 'failed' : row.language === 'cp3' ? 'baseline' : ratio == null ? 'none' : medianMs < base ? 'faster' : 'slower',
      x: ratio, medianMs, bestMs: valid ? numberCell(row.best_ms) : null,
      p95Ms: valid ? numberCell(row.p95_ms) : null, rss: valid ? numberCell(row.peak_rss_mb) : null,
      ...(row.note && row.note !== '-' ? {note: row.note} : {}) };
  }).sort((a,b) => (a.medianMs ?? Infinity) - (b.medianMs ?? Infinity));
}
function receiptMetrics(section) {
  return Object.fromEntries(markdownTable(section).filter(row => row.metric).map(row => [row.metric, row.value]));
}
function matchingHttpReceipts(keys, sections) {
  const receipts = keys.filter(key => key.startsWith('wrk2-portable-')).map(key => {
    const section = sections.get(key);
    return { ...receiptMetrics(section), updated: section?.match(/_Updated ([^.]+)\._/)?.[1] ?? '' };
  }).sort((a, b) => b.updated.localeCompare(a.updated));
  const latest = receipts[0];
  return receipts.filter(row => row.driver === latest.driver && row.host === latest.host
    && row.offered_rps === latest.offered_rps && row.duration_s === latest.duration_s
    && row.connections === latest.connections && row['warmup / observed_duration_s'] === latest['warmup / observed_duration_s']);
}
const SUITE_TITLES = {
  'tech-empower': 'TechEmpower', 'benchmarks-game': 'Computer Language Benchmarks Game',
  kostya: "Kostya's Benchmarks", memtier: 'Redis memtier', nativejson: 'Native JSON Benchmark', wrk2: 'wrk2',
};
function workloadTitle(name) {
  return ({ 'n-body': 'N-body', 'k-nucleotide': 'K-nucleotide', fasta: 'FASTA', pidigits: 'Pi digits', resp2: 'RESP2', dom: 'DOM', 'public-projection': 'Public projection' })[name]
    ?? name.split('-').map(part => part[0]?.toUpperCase() + part.slice(1)).join(' ');
}
function industryCatalog(sections) {
  if (!fs.existsSync(INDUSTRY_SRC)) return [];
  return fs.readdirSync(INDUSTRY_SRC, {withFileTypes:true}).filter(entry => entry.isDirectory())
    .map(entry => {
      const name=entry.name, directory=path.join(INDUSTRY_SRC,name), readme=findReadme(directory);
      if (!readme && name!=='tech-empower') return null;
      const raw=readme?fs.readFileSync(readme,'utf8'):'# TechEmpower';
      const title=SUITE_TITLES[name] ?? raw.match(/^# (.+)$/m)?.[1] ?? name;
      const workloads=fs.readdirSync(directory,{withFileTypes:true}).filter(entry=>entry.isDirectory() && !IGNORED.has(entry.name))
        .map(entry=>{
          const id=entry.name;
          const keys=[...sections.keys()].filter(key=>{
            if(name==='tech-empower') return key===`tech-empower-${id}`;
            if(name==='benchmarks-game') return key.startsWith('benchmarks-game-')&&key.endsWith('-'+id);
            if(name==='kostya') return key.startsWith('kostya-')&&(id==='brainfuck'? /-(bench-b|mandel-b)$/.test(key):key.endsWith('-'+id));
            if(name==='nativejson') return id==='dom'?key.startsWith('nativejson-')&&!key.includes('public'):key.startsWith('nativejson-public');
            if(name==='memtier'||name==='wrk2') return key.startsWith(name+'-');
            return key.startsWith(name+'-')&&key.endsWith('-'+id);
          });
          const file=findReadme(path.join(directory,id));
          return { id, title: workloadTitle(id), url:`/benchmarks/industry/${name}/${id}/`, keys,
            body:file?sanitize(dropFirstH1(fs.readFileSync(file,'utf8'))).trim():'' };
        }).sort((a,b)=>a.id.localeCompare(b.id));
      return {name,title,raw,workloads};
    }).filter(Boolean).sort((a,b)=>a.name==='tech-empower'?-1:b.name==='tech-empower'?1:a.name.localeCompare(b.name));
}
function industryCategory(suite, workload) {
  if (['tech-empower','wrk2','memtier'].includes(suite)) return 'network';
  if (suite==='nativejson'||workload==='json') return 'stdlib';
  if (['binary-trees','primes'].includes(workload)) return 'dsa-object';
  if (workload==='fannkuch-redux') return 'dsa-array';
  if (workload==='k-nucleotide') return 'dsa-map';
  if (['base64','fasta','regex-redux','reverse-complement'].includes(workload)) return 'dsa-string';
  return 'compute';
}
function industryComparisons(catalog, sections, industry) {
  const cases=[];
  for(const suite of catalog) for(const workload of suite.workloads) {
    if(suite.name==='tech-empower') {
      const rows=industry?.cases[workload.id]?.rows ?? [];
      const routes=[...new Set(rows.map(row=>row.route))];
      for(const route of routes.length?routes:[workload.id]) {
        const data=rows.filter(row=>row.route===route).map(row=>({
          lang:row.language, status:row.status, reqPerSec:row.rps, errors:row.errors, rss:row.peak_rss_mb
        }));
        cases.push(comparableCase({name:`TechEmpower · ${route}`,category:'network',suite:'industry',url:workload.url,rows:data,hasSection:rows.length>0}));
      }
      continue;
    }
    const variants=suite.name==='kostya'&&workload.id==='brainfuck'?['bench-b','mandel-b']:[workload.id];
    for(const variant of variants) {
      const keys=workload.keys.filter(key=>variants.length===1||key.endsWith('-'+variant));
      const chosen=keys.find(key=>key.includes('-performance-')||key.includes('-official-'))
        ?? keys.find(key=>key.includes('-small-')||key.includes('-smoke-')) ?? keys.find(key=>timingRows(sections.get(key)).length) ?? keys[0];
      let data=timingRows(sections.get(chosen));
      // wrk2 uses a fixed offered load; compare corrected P99 at matching load, never its fixed RPS.
      if(suite.name==='wrk2') {
        data=matchingHttpReceipts(keys, sections).filter(row=>row.status==='complete')
          .map(row=>({lang:row.server,status:'pass',medianMs:numberCell(row['measured / p99_ms']),rss:numberCell(row.peak_rss_mb)}));
      }
      cases.push(comparableCase({name:`${suite.title} · ${variant}`,category:industryCategory(suite.name,workload.id),suite:'industry',url:workload.url,rows:data,hasSection:keys.length>0}));
    }
  }
  return cases;
}

function industryRowForPage(r) {
  const o = { language: r.language, status: r.status ?? 'ok', rps: r.rps ?? null };
  if (r.route != null) o.route = r.route;
  if (r.path != null) o.path = r.path;
  if (r.requests != null) o.requests = r.requests;
  if (r.errors != null) o.errors = r.errors;
  if (r.p50_ms != null) o.p50Ms = r.p50_ms;
  if (r.p95_ms != null) o.p95Ms = r.p95_ms;
  if (r.boot_ms != null) o.bootMs = r.boot_ms;
  if (r.peak_rss_mb != null) o.rssMb = r.peak_rss_mb;
  if (r.binary_kb != null) o.binaryKb = r.binary_kb;
  if (r.build_ms != null) o.buildMs = r.build_ms;
  return o;
}

function industryCaseSummary(rows) {
  const charted = rows
    .filter((r) => r.status !== 'failed' && r.rps != null && (r.errors ?? 0) === 0)
    .sort((a, b) => b.rps - a.rps)
    .map((r) => ({
      lang: r.language,
      label: industryLangLabel(r.language),
      rps: r.rps,
      requests: r.requests ?? null,
      errors: r.errors ?? null,
    }));
  const cp3Idx = charted.findIndex((r) => r.lang === 'cp3');
  return {
    charted: charted.length,
    failed: rows.length - charted.length,
    rows: charted,
    winner: charted[0] ?? null,
    cp3Rank: cp3Idx >= 0 ? cp3Idx + 1 : null,
    cp3Rps: cp3Idx >= 0 ? charted[cp3Idx].rps : null,
  };
}

function industrySummary(ind) {
  if (!ind?.cases) return null;
  const plainRows = ind.cases.plain?.rows ?? [];
  const pgRows = ind.cases.postgres?.rows ?? [];
  const cacheRows = ind.cases.cache?.rows ?? [];
  const pgRoutes = ['db', 'queries', 'fortunes', 'updates'].map((route) => {
    const rows = pgRows.filter((r) => r.route === route);
    return {
      route,
      path: rows[0]?.path ?? null,
      ...industryCaseSummary(rows),
    };
  });
  const failedGroups = new Map();
  for (const [name, c] of Object.entries(ind.cases)) {
    for (const r of c.rows ?? []) {
      if (r.status !== 'failed') continue;
      const key = `${c.task ?? name}|${r.language}`;
      if (!failedGroups.has(key)) {
        failedGroups.set(key, { task: c.task ?? name, language: industryLangLabel(r.language), routes: [] });
      }
      if (r.route) failedGroups.get(key).routes.push(r.route);
    }
  }
  return {
    load: ind.load ?? null,
    plain: { route: 'plaintext', path: plainRows[0]?.path ?? null, ...industryCaseSummary(plainRows) },
    postgres: {
      charted: pgRoutes.reduce((n, r) => n + r.charted, 0),
      failed: pgRoutes.reduce((n, r) => n + r.failed, 0),
      routes: pgRoutes,
    },
    cache: { route: 'cached-queries', path: cacheRows[0]?.path ?? null, ...industryCaseSummary(cacheRows) },
    failedGroups: [...failedGroups.values()],
  };
}

export function generateBenchmarks() {
  const sections = parseResults();
  const industry = parseIndustryResults();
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
    // Keep published case URLs stable when new benchmarks are added.
    const outputDir = path.join(OUT, 'custom', cat);
    const existingPages = new Map();
    let nextNumber = 1;
    if (fs.existsSync(outputDir)) {
      for (const file of fs.readdirSync(outputDir)) {
        const match = file.match(/^(\d+)-(.+)\.mdx$/);
        if (!match) continue;
        existingPages.set(match[2], file);
        nextNumber = Math.max(nextNumber, Number(match[1]) + 1);
      }
    }
    caseDirs.forEach((caseName) => {
      if (EXCLUDED_CASES.has(caseName)) return;
      // case pages are .mdx (not .md) so the injected <CaseResults> component
      // and its import are compiled as MDX; plain .md would render them as text
      const fname = existingPages.get(caseName) ?? `${String(nextNumber++).padStart(2, '0')}-${caseName}.mdx`;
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
        body = `This case has no README in the repository. The case directory (\`benchmarks/custom/cases/${cat}/${caseName}/\`) contains: ${entries}.`;
      }
      if (sections.has(caseName)) withResults++; else noResults.push(caseName);
      const rows = parseCaseRows(sections.get(caseName));
      catCases.push(comparableCase({
        name: caseName, category: cat, suite: 'custom',
        url: `/benchmarks/custom/${cat}/${fname.replace(/\.mdx$/, '')}/`,
        hasSection: sections.has(caseName), rows,
      }));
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
    const catTitle = customCategoryTitle(cat);
    const catReadme = findReadme(catDir);
    let catBody = '';
    if (catReadme) catBody = sanitize(dropFirstH1(fs.readFileSync(catReadme, 'utf8'))).trim();
    put(path.join('custom', cat, 'index.md'),
      frontmatter(catTitle) + (catBody ? catBody + '\n\n' : '') + '## Cases\n\n' + listing.join('\n') + '\n');
    put(path.join('custom', cat, 'meta.json'), JSON.stringify({
      title: catTitle, defaultOpen: false, pagesIndex: 'index', pages: [...caseFiles],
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
  const industrySections = parseResults(INDUSTRY_RESULTS_FILE);
  const catalog = industryCatalog(industrySections);
  const industryCases = industryComparisons(catalog, industrySections, industry);
  const combined = [...allCases, ...industryCases];
  const memoryCases = cases => uniqueMemoryCases(cases.map(c => comparableCase(c, true)).filter(c => c.rank != null));
  const computeCases = cases => cases.filter(c => c.category === 'compute');
  const reports = {
    home: aggregate(combined), compute: aggregate(computeCases(combined)), memory: aggregate(memoryCases(combined)),
    customHome: aggregate(allCases), customCompute: aggregate(computeCases(allCases)),
    industryHome: aggregate(industryCases), industryCompute: aggregate(computeCases(industryCases)),
    customDsa: aggregate(allCases.filter(c=>c.category.startsWith('dsa-'))),
    customStandardLibrary: aggregate(allCases.filter(c=>['network','stdlib'].includes(c.category))),
    industryDsa: aggregate(industryCases.filter(c=>c.category.startsWith('dsa-'))),
    industryStandardLibrary: aggregate(industryCases.filter(c=>['network','stdlib'].includes(c.category))),
    ...Object.fromEntries(Object.keys(CAT_TITLES).map(category=>[
      'industry-'+category,aggregate(industryCases.filter(c=>c.category===category))
    ])),
  };
  const benchData = {
    featured: {
      case: 'health-server-multi',
      url: '/benchmarks/custom/network/02-health-server-multi/',
      rows: featuredRows,
    },
    totals: reports.home, reports,
    suites: catalog.map(suite=>({name:suite.name,title:suite.title,workloads:suite.workloads.map(workload=>({name:workload.title,url:workload.url,recorded:workload.keys.length>0}))})),
    categories: byCat,
    groups: {
      dsa: aggregate(dsaCases),
      standardLibrary: aggregate(allCases.filter((c) => c.category === 'network' || c.category === 'stdlib')),
    },
    industry: industrySummary(industry),
  };
  const dataFile = path.join(siteDir, 'components', 'benchmark-data.json');
  const dataContent = JSON.stringify(benchData, null, 1) + '\n';
  if (!fs.existsSync(dataFile) || fs.readFileSync(dataFile, 'utf8') !== dataContent) {
    const tmp = `${dataFile}.tmp-${process.pid}`;
    fs.writeFileSync(tmp, dataContent, 'utf8');
    fs.renameSync(tmp, dataFile);
  }
  const healthSection = sections.get('health-server');
  files.set(path.join(siteDir, 'components', 'home-highlights.json'),
    JSON.stringify(homeHighlights(allCases, sections), null, 2) + '\n');
  const homeHttp = {
    date: healthSection?.match(/_Updated (\d{4}-\d{2}-\d{2})/)?.[1] ?? null,
    url: allCases.find(c => c.name === 'health-server')?.url ?? '/benchmarks/custom/network/01-health-server/',
    rows: parseCaseRows(healthSection).map(row => {
      const measured = row.reqPerSec != null && !(row.errors > 0);
      return {
        lang: row.lang,
        reqPerSec: measured ? row.reqPerSec : null,
        rss: measured ? row.rss : null,
      };
    }),
  };
  const homeHttpFile = path.join(siteDir, 'components', 'home-http-results.json');
  const homeHttpContent = JSON.stringify(homeHttp, null, 2) + '\n';
  if (!fs.existsSync(homeHttpFile) || fs.readFileSync(homeHttpFile, 'utf8') !== homeHttpContent) {
    const tmp = `${homeHttpFile}.tmp-${process.pid}`;
    fs.writeFileSync(tmp, homeHttpContent, 'utf8');
    fs.renameSync(tmp, homeHttpFile);
  }

  const catListing = cats.map((cat) => {
    const n = fs.readdirSync(path.join(SRC, cat), { withFileTypes: true })
      .filter((e) => e.isDirectory() && !EXCLUDED_CASES.has(e.name)).length;
    return `- [${customCategoryTitle(cat)}](./${cat}/index.md) — ${n} cases`;
  });
  put(path.join('custom', 'index.md'),
    frontmatter('Custom Benchmarks', 'Custom benchmark cases grouped by category, with the latest recorded result for each case.')
    + '## Categories\n\n' + catListing.join('\n') + '\n');
  put(path.join('custom', 'meta.json'), JSON.stringify({
    title: 'Custom Benchmarks', description: 'Custom benchmark cases grouped by category',
    root: true, defaultOpen: false, pagesIndex: 'index', pages: cats,
  }, null, 2) + '\n');

  put('00-overview.md', frontmatter('Benchmarks', 'Benchmark cases and recorded results for CP3 and comparison languages.')
    + 'This section publishes benchmark cases and their recorded results.\n\n'
    + '## Custom Benchmarks\n\n'
    + 'Custom Benchmarks are the benchmark cases maintained in this repository, grouped by category. Each case page reproduces the case README, followed by the latest recorded result for that case from `benchmarks/custom/results.md`.\n\n'
    + '[Custom Benchmarks](./custom/index.md)\n\n'
    + '## Industry Standard Benchmarks\n\n'
    + 'Industry Standard Benchmarks publish the recorded results of industry benchmark suites, including TechEmpower FrameworkBenchmarks-style throughput charts and tables.\n\n'
    + '[Industry Standard Benchmarks](./industry/index.md)\n');
  put('meta.json', JSON.stringify({
    title: 'Benchmarks', description: 'Benchmark cases and recorded results',
    root: true, defaultOpen: false, pagesIndex: '00-overview',
    pages: ['overview', 'custom', 'industry'],
  }, null, 2) + '\n');

  // Generate the industry landing page and TechEmpower detail pages from
  // the same recorded Markdown rows.
  if (industry?.cases) {
    const pageRows = (rows) => JSON.stringify(rows.map(industryRowForPage));
    const plainRows = industry.cases.plain?.rows ?? [];
    const pgRows = industry.cases.postgres?.rows ?? [];
    const cacheRows = industry.cases.cache?.rows ?? [];
    const pgRouteRows = (route) => pgRows.filter((r) => r.route === route);
    const pgRoutePath = (route) => pgRouteRows(route)[0]?.path ?? `/${route}`;
    const load = industry.load ?? {};
    const loadMethod = load.method ?? 'recorded';
    const loadDuration = load.duration_seconds ?? '';
    const loadConcurrency = load.concurrency ?? '';
    const failedPg = pgRows.filter((r) => r.status === 'failed');
    const failedLangs = [...new Set(failedPg.map((r) => industryLangLabel(r.language)))];
    const settings = industry.load ? `${loadMethod}, ${loadDuration}s, ${loadConcurrency} concurrent clients` : Object.entries(industry.cases).map(([name, c]) => `${name}: ${c.load.method}, ${c.load.duration_seconds}s, ${c.load.concurrency} concurrent clients`).join('; ');
    const methodNote = `All rps values are the runners' computed requests per second (${settings}, as recorded in \`results.md\`). Plain throughput uses \`/plaintext\`; PostgreSQL throughput is per route (\`${pgRoutePath('db')}\`, \`${pgRoutePath('queries')}\`, \`${pgRoutePath('fortunes')}\`, \`${pgRoutePath('updates')}\`); cache throughput uses \`${cacheRows[0]?.path ?? '/cached-queries'}\`. Only error-free rows are charted. RAM is the recorded \`peak_rss_mb\`; \`binary_kb\` and \`build_ms\` are shown as recorded and render as not recorded where the run did not capture them.`;
    const failedPgNote = failedPg.length
      ? `Note: ${failedLangs.join(', ')} PostgreSQL rows are excluded from the throughput charts in this run — those routes failed (see the tables above, where they are shown as failed with their recorded requests and errors), so no throughput is charted for them rather than presenting failed requests as results.\n\n`
      : '';

    // TechEmpower chapter page: the combined page (basic charts/tables).
    let teBody = frontmatter('TechEmpower', 'TechEmpower industry-standard benchmark results (plain, PostgreSQL, and cache cases).')
      + 'import { IndustryResults } from "@/components/benchmark-industry";\n\n'
      + 'These pages publish TechEmpower FrameworkBenchmarks-style results recorded in this repository, split by backing store into three cases. Each case below reproduces a short summary of its case README (see `benchmarks/industry/cases/tech-empower/` in the repository), followed by the chart and table for the latest recorded results in `benchmarks/industry/results.md`. Detailed per-case pages with the full recorded metrics are available for [Plain](./plain.mdx), [PostgreSQL](./postgres.mdx), and [Cache](./cache.mdx).\n\n'
      + '## Plain — no database\n\n'
      + 'The plain case serves only the two database-free routes: `GET /plaintext` returns exactly `Hello, World!` and `GET /json` returns the JSON greeting object. There is no database in this case. Throughput is measured on `/plaintext`.\n\n'
      + `<IndustryResults data={${pageRows(plainRows)}} />\n\n`
      + '## PostgreSQL\n\n'
      + 'The PostgreSQL case serves the database-backed routes from a seeded PostgreSQL database: `/db` returns one random world, `/queries` returns N random worlds, `/fortunes` returns the sorted fortune table, and `/updates` persists new random values before returning them. Each route is measured separately.\n\n';
    for (const route of ['db', 'queries', 'fortunes', 'updates']) {
      teBody += `### ${pgRoutePath(route)}\n\n`;
      teBody += `<IndustryResults data={${pageRows(pgRouteRows(route))}} />\n\n`;
    }
    teBody += failedPgNote;
    teBody += '## Cache — Redis with PostgreSQL fallback\n\n'
      + 'The cache case serves `GET /cached-queries` from Redis, falling back to PostgreSQL on a cache miss and populating Redis with the fetched row. Throughput is measured on the cached-queries route at the query count recorded in the table path.\n\n'
      + `<IndustryResults data={${pageRows(cacheRows)}} />\n\n`
      + '## Method\n\n'
      + `${methodNote}\n\n`
      + 'Detailed per-case results: [Plain](./plain.mdx), [PostgreSQL](./postgres.mdx), and [Cache](./cache.mdx).\n\n'
      + 'Custom benchmark cases are available under [Custom Benchmarks](../../custom/index.md).\n';
    put(path.join('industry', 'tech-empower', 'index.mdx'), teBody);
    // Plain detail page: full metrics for every recorded plain entry.
    const plainBody = frontmatter('Plain', 'TechEmpower Plain case: full recorded metrics per entry.')
      + 'import { IndustryDetailResults } from "@/components/benchmark-industry";\n\n'
      + 'The plain case serves only the two database-free routes: `GET /plaintext` returns exactly `Hello, World!` and `GET /json` returns the JSON greeting object. There is no database in this case. Throughput is measured on `/plaintext`.\n\n'
      + `The detailed table below lists all ${plainRows.length} recorded entries with every recorded metric: rps, requests, errors, boot time, p50 and p95 latency, RAM (peak RSS), binary size, and build time, together with the entry status. Numbers are from the latest recorded results in \`benchmarks/industry/results.md\`.\n\n`
      + `<IndustryDetailResults data={${pageRows(plainRows)}} />\n\n`
      + '## Method\n\n'
      + `${methodNote}\n\n`
      + 'Back to [TechEmpower](./index.mdx). Custom benchmark cases are available under [Custom Benchmarks](../../custom/index.md).\n';
    put(path.join('industry', 'tech-empower', 'plain.mdx'), plainBody);

    // PostgreSQL detail page: full metrics per route.
    let pgBody = frontmatter('PostgreSQL', 'TechEmpower PostgreSQL case: full recorded metrics per route.')
      + 'import { IndustryDetailResults } from "@/components/benchmark-industry";\n\n'
      + 'The PostgreSQL case serves the database-backed routes from a seeded PostgreSQL database: `/db` returns one random world, `/queries` returns N random worlds, `/fortunes` returns the sorted fortune table, and `/updates` persists new random values before returning them. Each route is measured separately, and the detailed tables below list every recorded entry per route with all recorded metrics: rps, requests, errors, boot time, p50 and p95 latency, RAM (peak RSS), binary size, and build time, together with the entry status. Numbers are from the latest recorded results in `benchmarks/industry/results.md`.\n\n';
    for (const route of ['db', 'queries', 'fortunes', 'updates']) {
      pgBody += `## ${pgRoutePath(route)}\n\n`;
      pgBody += `<IndustryDetailResults data={${pageRows(pgRouteRows(route))}} />\n\n`;
    }
    pgBody += failedPgNote
      + '## Method\n\n'
      + `${methodNote}\n\n`
      + 'Back to [TechEmpower](./index.mdx). Custom benchmark cases are available under [Custom Benchmarks](../../custom/index.md).\n';
    put(path.join('industry', 'tech-empower', 'postgres.mdx'), pgBody);

    // Cache detail page: full metrics for the cached-queries entries.
    const cacheBody = frontmatter('Cache', 'TechEmpower Cache case: full recorded metrics per entry.')
      + 'import { IndustryDetailResults } from "@/components/benchmark-industry";\n\n'
      + 'The cache case serves `GET /cached-queries` from Redis, falling back to PostgreSQL on a cache miss and populating Redis with the fetched row. Throughput is measured on the cached-queries route at the query count recorded in the table path.\n\n'
      + `The detailed table below lists all ${cacheRows.length} recorded entries with every recorded metric: rps, requests, errors, boot time, p50 and p95 latency, RAM (peak RSS), binary size, and build time, together with the entry status. Numbers are from the latest recorded results in \`benchmarks/industry/results.md\`.\n\n`
      + `<IndustryDetailResults data={${pageRows(cacheRows)}} />\n\n`
      + '## Method\n\n'
      + `${methodNote}\n\n`
      + 'Back to [TechEmpower](./index.mdx). Custom benchmark cases are available under [Custom Benchmarks](../../custom/index.md).\n';
    put(path.join('industry', 'tech-empower', 'cache.mdx'), cacheBody);

    put(path.join('industry', 'tech-empower', 'meta.json'), JSON.stringify({
      title: 'TechEmpower', defaultOpen: false,
      pagesIndex: 'index', pages: ['plain', 'postgres', 'cache'],
    }, null, 2) + '\n');
    put(path.join('industry', 'meta.json'), JSON.stringify({
      title: 'Industry Standard Benchmarks', root: true, defaultOpen: false,
      pagesIndex: 'index', pages: ['tech-empower'],
    }, null, 2) + '\n');
  } else {
    // No recorded TechEmpower run: the industry landing still lists the other suites.
    put(path.join('industry', 'meta.json'), JSON.stringify({
      title: 'Industry Standard Benchmarks', root: true, defaultOpen: false,
      pagesIndex: 'index', pages: [],
    }, null, 2) + '\n');
  }

  const metricComponent = (title, metrics, rows) => rows.length
    ? `<IndustryMetricResults title={${JSON.stringify(title)}} metrics={${JSON.stringify(metrics)}} rows={${JSON.stringify(rows)}} />\n\n` : '';
  for (const suite of catalog.filter(suite=>suite.name!=='tech-empower')) {
    const entries=[];
    for (const workload of suite.workloads) {
      let result='';
      for (const key of workload.keys) {
        const section=industrySections.get(key);
        const rows=timingRows(section);
        result+=`## ${workloadTitle(key.replace(suite.name+'-',''))}\n\n`;
        if(rows.length) result+=`<CaseResults data={${JSON.stringify(rows)}} />\n\n`;
        const fields=receiptMetrics(section);
        if(suite.name==='memtier') {
          const clients=[...new Set(Object.keys(fields).filter(k=>k.startsWith('rows / ')).map(k=>k.split(' / ')[1]))];
          result+=metricComponent('Verified Redis operations', [{key:'set',label:'SET'}, {key:'get',label:'GET'}, {key:'keys',label:'Keys verified'}],
            clients.map(language=>({language,status:fields.status,values:{set:numberCell(fields[`rows / ${language} / commands / set`]),get:numberCell(fields[`rows / ${language} / commands / get`]),keys:numberCell(fields[`rows / ${language} / keys_verified`])}})));
        } else if(suite.name==='nativejson'&&workload.id==='dom') {
          const cp=Object.entries(fields).filter(([k])=>k.startsWith('conformance / ')&&k.endsWith(' / passed'));
          const groups=cp.map(([k])=>k.split(' / ')[1]);
          result+=metricComponent('Conformance cases passed',groups.map((group,i)=>({key:String(i),label:group.replace(/^\d+\. /,'')})),
            groups.length?['cp3','rapidjson'].map(language=>({language,values:Object.fromEntries(groups.map((group,i)=>[String(i),numberCell(fields[`${language==='cp3'?'conformance':'reference_conformance'} / ${group} / passed`])]))})):[]);
        }
        // Every chart is paired with the actual recorded table and provenance.
        result+=sanitize(section.trim().replace(/^### .*$/m,''))+'\n\n';
      }
      if(suite.name==='wrk2') {
        const rows=matchingHttpReceipts(workload.keys, industrySections);
        if(rows.length) {
          result=metricComponent('Fixed-rate HTTP loopback',[{key:'p99',label:'P99',unit:'ms',lowerIsBetter:true},{key:'p999',label:'P99.9',unit:'ms',lowerIsBetter:true},{key:'rps',label:'Achieved throughput',unit:'req/s'},{key:'rss',label:'Peak memory',unit:'MiB',lowerIsBetter:true}],
            rows.map(row=>({language:row.server,status:row.status==='complete'?'pass':'failed',values:{p99:numberCell(row['measured / p99_ms']),p999:numberCell(row['measured / p99_9_ms']),rps:numberCell(row['measured / achieved_rps']),rss:numberCell(row.peak_rss_mb)}})))+result;
        }
      }
      const imports='import { CaseResults } from "@/components/benchmark-case-results";\nimport { IndustryMetricResults } from "@/components/benchmark-industry-metrics";\n\n';
      put(path.join('industry',suite.name,workload.id+'.mdx'),frontmatter(workload.title,suite.title+' workload')
        + imports + (workload.body? workload.body+'\n\n':'') + (result||'No recorded result for this workload yet.\n'));
      entries.push(workload.id);
    }
    put(path.join('industry',suite.name,'index.mdx'),frontmatter(suite.title,suite.title+' benchmark suite')
      + sanitize(dropFirstH1(suite.raw))+'\n\n## Cases\n\n'
      + suite.workloads.map(workload=>`- [${workload.title}](./${workload.id}.mdx)${workload.keys.length?'':' — awaiting results'}`).join('\n')+'\n');
    put(path.join('industry',suite.name,'meta.json'),JSON.stringify({
      title:suite.title,defaultOpen:false,pagesIndex:'index',pages:entries,
    },null,2)+'\n');
  }
  put(path.join('industry','index.mdx'),frontmatter('Industry Standard Benchmarks','Industry benchmark suites')
    + 'import { IndustrySuiteIndex } from "@/components/benchmark-overview";\n\n<IndustrySuiteIndex />\n');
  put(path.join('industry','meta.json'),JSON.stringify({
    title:'Industry Standard Benchmarks',root:true,defaultOpen:false,pagesIndex:'index',
    pages:['tech-empower','benchmarks-game','kostya','nativejson','memtier','wrk2',
      ...catalog.filter(suite=>!Object.keys(SUITE_TITLES).includes(suite.name)).map(suite=>suite.name)],
  },null,2)+'\n');
  for (const [collection, title] of [['custom','Custom'], ['industry','Industry standard']]) {
    for (const [slug, suffix, metric] of [
      ['compute','Compute','Compute'], ['dsa','Dsa','DSA'], ['standard-library','StandardLibrary','Standard Library'],
    ]) {
      put(path.join('overview',`${collection}-${slug}.mdx`),frontmatter(metric, `${title} benchmark analytics`)
        + 'import { BenchmarkReport } from "@/components/benchmark-overview";\n\n'
        + `<BenchmarkReport scope="${collection}${suffix}" />\n`);
    }
  }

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
  const walkGenerated = (dir) => {
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const p = path.join(dir, e.name);
      if (e.isDirectory()) walkGenerated(p);
      else if (!files.has(p)) { fs.unlinkSync(p); removed++; }
    }
  };
  const customOut = path.join(OUT, 'custom');
  if (fs.existsSync(customOut)) walkGenerated(customOut);
  // Remove stale generated pages for the TechEmpower chapter.
  const techEmpowerOut = path.join(OUT, 'industry', 'tech-empower');
  if (fs.existsSync(techEmpowerOut)) walkGenerated(techEmpowerOut);
  for(const suite of catalog.filter(suite=>suite.name!=='tech-empower')) {
    const flat=path.join(OUT,'industry',suite.name+'.mdx');
    if(fs.existsSync(flat)&&!files.has(flat)){fs.unlinkSync(flat);removed++;}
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
  const customDir = path.dirname(RESULTS_FILE);
  watchers.push(fs.watch(customDir, (_event, filename) => {
    if (!filename || filename === path.basename(RESULTS_FILE)) trigger();
  }));
  if (fs.existsSync(INDUSTRY_SRC)) {
    watchers.push(fs.watch(INDUSTRY_SRC, { recursive: true }, (_event, filename) => {
      if (relevant(filename)) trigger();
    }));
  }
  const industryDir = path.dirname(INDUSTRY_RESULTS_FILE);
  if (fs.existsSync(industryDir)) {
    watchers.push(fs.watch(industryDir, (_event, filename) => {
      if (!filename || filename === path.basename(INDUSTRY_RESULTS_FILE)) trigger();
    }));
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
