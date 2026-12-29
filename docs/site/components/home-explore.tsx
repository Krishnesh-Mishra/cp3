'use client';

import {
  ArrowRight, Binary, Boxes, Braces, Brackets, CalendarDays, Cpu, FileCode2,
  Fingerprint, FolderOpen, Globe, HardDrive, Keyboard, Link2, LockKeyhole,
  Regex, Settings2, Sigma, Terminal, TextCursorInput, Timer, Workflow,
} from 'lucide-react';
import Link from '@/components/latest-link';
import { useState, type CSSProperties, type ReactNode } from 'react';
import { highlights } from './home-results';
import { CopyButton } from './home-comparison';
import styles from '@/app/home.module.css';

const icons = {
  json: Braces, network: Globe, url: Link2, crypto: LockKeyhole, buffer: Binary, text: TextCursorInput,
  fs: FolderOpen, path: HardDrive, env: Settings2, os: Cpu, process: Workflow, readline: Keyboard,
  collections: Boxes, math: Sigma, date: CalendarDays, time: Timer, hash: Fingerprint, console: Terminal,
};

type Sample = { name: keyof typeof icons; title: string; description: string; code: string; highlighted: ReactNode };
type Group = { group: string; items: Sample[] };

export function Library({ groups }: { groups: Group[] }) {
  const [category, setCategory] = useState(0);
  const [selected, setSelected] = useState(0);
  const items = groups[category].items;
  const sample = items[selected];

  function choose(group: number, index: number) {
    setCategory(group);
    setSelected(index);
  }

  return (
    <section className={styles.library} aria-labelledby="library-heading">
      <h2 id="library-heading">Inside the standard library.</h2>
      <div className={styles.split}>
        <div className={styles.directory}>
          <div className={styles.categories} role="group" aria-label="Module category">
            <span aria-hidden="true" style={{ transform: `translateX(${category * 100}%)` }} />
            {groups.map(({ group }, index) => (
              <button type="button" key={group} aria-pressed={category === index}
                onClick={() => choose(index, index === category ? selected : 0)}>{group}</button>
            ))}
          </div>
          <div className={styles.modules} role="group" aria-label="Standard library examples">
            <span aria-hidden="true" style={{ transform: `translateY(${selected * 100}%)` }} />
            {items.map(({ name, title }, index) => {
              const Icon = icons[name];
              return (
                <button type="button" key={name} aria-pressed={selected === index}
                  onClick={() => setSelected(index)}>
                  <Icon size={17} />{title}<code>{name}</code>
                </button>
              );
            })}
          </div>
        </div>
        <select aria-label="Choose an example" className={styles.mobileModules}
          value={sample.name} onChange={event => {
            for (const [group, entry] of groups.entries()) {
              const index = entry.items.findIndex(item => item.name === event.target.value);
              if (index >= 0) return choose(group, index);
            }
          }}>
          {groups.map(({ group, items }) => (
            <optgroup label={group} key={group}>
              {items.map(({ name, title }) => <option key={name} value={name}>{title} · {name}</option>)}
            </optgroup>
          ))}
        </select>
        <div className={styles.modulePreview}>
          <div className={styles.toolbar}>
            <h3><FileCode2 size={17} />std/{sample.name}</h3>
            <CopyButton key={sample.name} label="Copy example" code={sample.code} />
          </div>
          <div className={styles.sample} key={sample.name}>{sample.highlighted}</div>
          <div className={styles.sampleFooter}>
            <p aria-live="polite">{sample.description}</p>
            <Link className={styles.more} href={`/api-reference/standard-library/${sample.name}`}>
              API reference <ArrowRight size={16} />
            </Link>
          </div>
        </div>
      </div>
    </section>
  );
}

const descriptions: Record<string, { title: string; icon: typeof Braces; description: string }> = {
  'json-roundtrip': {
    title: 'JSON', icon: Braces,
    description: 'Parse and serialize a 310-byte JSON record 20,000 times.',
  },
  'array-growth': {
    title: 'Arrays', icon: Brackets,
    description: 'Append and sum 20 million integers, then pop the last 10 million.',
  },
  'object-churn': {
    title: 'Objects', icon: Boxes,
    description: 'Create 5 million temporary objects and store a second object on every other iteration.',
  },
  'regex-scan': {
    title: 'Regex', icon: Regex,
    description: 'Find and sum the numbers in 240,000 bytes of text over eight passes.',
  },
  'date-format': {
    title: 'Dates', icon: CalendarDays,
    description: 'Format UTC timestamps and combine the results into a checksum.',
  },
};

const languages: Record<string, string> = {
  cp3: 'CP3', cpp: 'C++', rust: 'Rust', js: 'Node.js', bun: 'Bun', go: 'Go', java: 'Java', python: 'Python',
};

type Metric = {
  title: string;
  unit: string;
  rows: { lang: string; value: number | null }[];
};

function Chart({ title, unit, rows }: Metric) {
  const entries = rows.filter((row): row is { lang: string; value: number } => row.value != null && row.value > 0)
    .sort((a, b) => a.value - b.value);
  const cp3 = entries.find(row => row.lang === 'cp3')?.value;
  if (!cp3) return <div><h3>{title}</h3><p>No CP3 measurement recorded.</p></div>;
  const max = Math.max(...entries.map(row => row.value));
  const savings = entries.filter(row => row.lang !== 'cp3').map(row => Math.round(100 * (1 - cp3 / row.value)));
  const low = Math.min(...savings);
  const high = Math.max(...savings);
  // A range of savings makes sense only when CP3 leads every comparison.
  const showSavings = savings.length > 0 && low > 0 && high < 100;
  const range = low === high ? low : `${low}–${high}`;
  return (
    <div>
      <h3>{showSavings ? title : `CP3 · ${title}`}</h3>
      <strong>{showSavings ? `${range}% less` : `${cp3} ${unit}`}</strong>
      {entries.map(({ lang, value }) => (
        <div className={styles.row} key={lang} data-cp3={lang === 'cp3'}>
          <span>{languages[lang] ?? lang}</span>
          <span className={styles.track} aria-hidden="true">
            <span style={{ transform: `scaleX(${value / max})` }} />
          </span>
          <span>{value} {unit}</span>
        </div>
      ))}
    </div>
  );
}

type Tab = typeof descriptions[string] & {
  url: string; date: string | null; note: string; metrics: Metric[];
};

function performanceTabs({ workloads, native }: typeof highlights) {
  const tabs: Tab[] = workloads.map(({ name, url, date, reps, rows }) => ({
    ...descriptions[name], url, date,
    note: [reps && `${reps} ${reps === 1 ? 'run' : 'runs'} per language`, 'Verified output', 'Lower is better'].filter(Boolean).join(' · '),
    metrics: [
      { title: 'Best time', unit: 'ms', rows: rows.map(row => ({
        lang: row.lang, value: 'bestMs' in row && typeof row.bestMs === 'number' ? row.bestMs : row.medianMs,
      })) },
      { title: 'Peak memory', unit: 'MiB', rows: rows.map(row => ({ lang: row.lang, value: row.rss })) },
    ],
  }));
  if (native) {
    tabs.push({
      title: 'C calls', icon: Cpu, url: native.url, date: native.date,
      description: 'Pass an integer to C or read the length of a string returned by C.',
      note: `${native.processes} ${native.processes === 1 ? 'process' : 'processes'} · ${native.calls} calls per operation · Median time per call includes the loop and conversions`,
      metrics: [
        { title: 'Integer argument', unit: 'ns', rows: native.rows.map(row => ({ lang: row.lang, value: row.scalar })) },
        { title: 'String return', unit: 'ns', rows: native.rows.map(row => ({ lang: row.lang, value: row.response })) },
      ],
    });
  }
  return tabs;
}

const workloads = performanceTabs(highlights);

export function Performance() {
  const [active, setActive] = useState(0);
  if (!workloads.length) return null;
  const selected = active < workloads.length ? active : 0;
  const { url, date, note, description, metrics } = workloads[selected];
  const recorded = date && new Date(`${date}T00:00:00Z`).toLocaleDateString(
    'en-US', { year: 'numeric', month: 'long', day: 'numeric', timeZone: 'UTC' },
  );

  return (
    <section className={styles.performance} aria-labelledby="comparison-heading">
      <h2 id="comparison-heading">Performance highlights.</h2>
      <div className={styles.steps} role="group" aria-label="Benchmark workload"
        style={{ '--count': workloads.length } as CSSProperties}>
        <span aria-hidden="true" style={{ transform: `translateX(${selected * 100}%)` }} />
        {workloads.map(({ title, icon: Icon }, index) => (
          <button key={title} type="button" onClick={() => setActive(index)} aria-pressed={index === selected}>
            <Icon size={19} />{title}
          </button>
        ))}
      </div>
      <div aria-live="polite" aria-atomic="true">
        <p className={styles.workload} key={url}>{description}</p>
        <div className={styles.metrics}>
          {metrics.map(metric => <Chart key={metric.title} {...metric} />)}
        </div>
        <p className={styles.note}>{[recorded, note].filter(Boolean).join(' · ')}</p>
      </div>
      <div className={styles.benchmarkLinks}>
        {url === highlights.native?.url && (
          <Link href="/package-management/03-native-libraries/01-install-and-call" className={styles.more}>
            Connect a native library <ArrowRight size={16} />
          </Link>
        )}
        <Link href={url} className={styles.more}>
          Test details <ArrowRight size={16} />
        </Link>
        <Link href="/benchmarks/overview" className={styles.more}>
          All benchmarks <ArrowRight size={16} />
        </Link>
      </div>
    </section>
  );
}
