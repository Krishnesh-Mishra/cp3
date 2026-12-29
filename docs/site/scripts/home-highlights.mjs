// Use the same rows and case URLs as the benchmark pages. Each section can
// come from a different run, including a run with only some languages.
const featured = ['json-roundtrip', 'array-growth', 'object-churn', 'regex-scan', 'date-format'];

function runDate(section) {
  return section.match(/_Updated (\d{4}-\d{2}-\d{2})/)?.[1] ?? null;
}

// Native Install publishes separate tables for the importer's own count,
// C++, independent C declarations, and generated prototypes. Only the
// independent inventory includes C names missed by the importer.
function coverage(section) {
  const table = section.split(/SDK\s+bound\s+rejected\s+unreported\s+external\s+bound %/)[1];
  if (!table) return null;
  let sdks = 0;
  for (const line of table.trim().split(/\r?\n/)) {
    if (/^-+$/.test(line.trim())) continue;
    const row = line.trim().match(/^(\S+)\s+(\d+)\s+\d+\s+\d+\s+(\d+)\s+[\d.]+%$/);
    if (!row) break;
    const [, name, bound, external] = row;
    if (name === 'all') {
      return sdks && Number(external) > 0 ? { bound: Number(bound), external: Number(external), sdks } : null;
    }
    sdks++;
  }
  return null;
}

function nativeSpeed(section) {
  const match = section.match(/Median ns\/call across (\d+) processes, ([\d,]+) calls per operation\s+operation\s+checksum[ \t]+([^\r\n]+)/);
  if (!match) return null;
  const [, processes, calls, languages] = match;
  const operations = section.trim().split(/\r?\n/).map(line => line.trim().split(/\s+/));
  // Skip the operation name and checksum. Remaining values follow the
  // language order in this run, which may omit unavailable tools.
  const scalar = operations.find(row => row[0] === 'scalar')?.slice(2).map(Number) ?? [];
  const response = operations.find(row => row[0] === 'response')?.slice(2).map(Number) ?? [];
  const rows = languages.trim().split(/\s+/).map((lang, i) => ({
    lang: lang === 'js' ? 'bun' : lang, scalar: scalar[i], response: response[i],
  })).filter(row => row.scalar > 0 && row.response > 0);
  return { processes: Number(processes), calls, rows };
}

export function homeHighlights(cases, sections) {
  const workloads = [];
  for (const name of featured) {
    const entry = cases.find(c => c.name === name);
    const section = sections.get(name) ?? '';
    const verified = section.match(/output verified:\s*(\d+)\/(\d+) match/);
    if (!entry || !verified || verified[1] !== verified[2]) continue;
    const rows = entry.rows
      .filter(row => row.kind !== 'failed' && row.kind !== 'none' && !row.note && row.medianMs > 0)
      .map(({ lang, medianMs, bestMs, rss }) => ({ lang, medianMs, bestMs, rss: rss > 0 ? rss : null }));
    if (!rows.some(row => row.lang === 'cp3')) continue;
    const reps = section.match(/--reps[ =](\d+)/)?.[1];
    workloads.push({ name, url: entry.url, date: runDate(section), reps: reps ? Number(reps) : null, rows });
  }
  const speed = sections.get('speed') ?? '';
  const native = nativeSpeed(speed);
  const speedCase = cases.find(c => c.name === 'speed' && c.category === 'native-install');
  const bindings = coverage(sections.get('compatibility') ?? '');
  return {
    workloads,
    native: speedCase && native?.rows.some(row => row.lang === 'cp3')
      ? { ...native, date: runDate(speed), url: speedCase.url } : null,
    bindings,
  };
}
