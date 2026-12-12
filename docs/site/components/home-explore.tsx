'use client';

import {
  ArrowRight, Binary, Boxes, Braces, Brackets, CalendarDays, Cpu, FileCode2,
  Fingerprint, FolderOpen, Globe, HardDrive, Keyboard, Link2, LockKeyhole,
  Regex, Settings2, Sigma, Terminal, TextCursorInput, Timer, Workflow,
} from 'lucide-react';
import Link from 'next/link';
import { useState, type ReactNode } from 'react';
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

// A single dated run of the suite keeps comparisons independent of partial
// reruns. Values are median milliseconds and peak RSS in MiB, respectively.
function result(name: string, time: number, rss: number) {
  return { name, time, rss };
}

const workloads = [
  {
    title: 'JSON', icon: Braces, path: 'stdlib/08-json-roundtrip',
    description: 'Parse and serialize a 310-byte JSON record 20,000 times.',
    cp3: result('CP3', 78.38, 6.3),
    others: [
      result('Node.js', 105.9, 40.8), result('Go', 145.7, 13.1),
      result('Java', 226.7, 155.7), result('Python', 276.5, 12.7),
    ],
  },
  {
    title: 'Arrays', icon: Brackets, path: 'dsa-array/01-array-growth',
    description: 'Append and sum 20 million integers, then pop the last 10 million.',
    cp3: result('CP3', 80.95, 158.7),
    others: [
      result('Node.js', 338.9, 363.4), result('Go', 216.9, 625.2),
      result('Java', 222.6, 554.8), result('Python', 1735.5, 830.7),
    ],
  },
  {
    title: 'Objects', icon: Boxes, path: 'dsa-object/08-object-churn',
    description: 'Create 5 million objects and keep every second one in an array.',
    cp3: result('CP3', 50.57, 25.2),
    others: [
      result('Node.js', 428.7, 307.2), result('Go', 94.02, 46.2),
      result('Java', 205.9, 131), result('Python', 1845.9, 234.3),
    ],
  },
  {
    title: 'Regex', icon: Regex, path: 'dsa-string/05-regex-scan',
    description: 'Find and sum the numbers in 240,000 bytes of text over eight passes.',
    cp3: result('CP3', 33.93, 9),
    others: [
      result('Node.js', 73.06, 44.3), result('Go', 89.5, 12),
      result('Java', 127.4, 55), result('Python', 92.53, 15.5),
    ],
  },
  {
    title: 'Dates', icon: CalendarDays, path: 'stdlib/03-date-format',
    description: 'Format UTC timestamps and combine the results into a checksum.',
    cp3: result('CP3', 24.36, 6),
    others: [
      result('Node.js', 89.67, 40.8), result('Go', 31.27, 7.4),
      result('Java', 127.8, 55.1), result('Python', 202.3, 11.3),
    ],
  },
];

export function Performance() {
  const [selected, setSelected] = useState(0);
  const { cp3, others, path, description } = workloads[selected];
  const entries = [cp3, ...others];

  return (
    <section className={styles.performance} aria-labelledby="comparison-heading">
      <h2 id="comparison-heading">Performance highlights.</h2>
      <div className={styles.steps} role="group" aria-label="Benchmark workload">
        <span aria-hidden="true" style={{ transform: `translateX(${selected * 100}%)` }} />
        {workloads.map(({ title, icon: Icon }, index) => (
          <button key={title} type="button" onClick={() => setSelected(index)} aria-pressed={index === selected}>
            <Icon size={19} />{title}
          </button>
        ))}
      </div>
      <div aria-live="polite" aria-atomic="true">
        <p className={styles.workload} key={path}>{description}</p>
        <div className={styles.metrics}>
          {(['time', 'rss'] as const).map(metric => {
            const max = Math.max(...entries.map(entry => entry[metric]));
            const savings = others.map(entry => Math.round(100 * (1 - cp3[metric] / entry[metric])));
            return (
              <div key={metric}>
                <h3>{metric === 'time' ? 'Median time' : 'Peak memory'}</h3>
                <strong key={path}>
                  {Math.min(...savings)}–{Math.max(...savings)}% less
                </strong>
                {entries.map(entry => (
                  <div className={styles.row} key={entry.name} data-cp3={entry === cp3}>
                    <span>{entry.name}</span>
                    <span className={styles.track}>
                      <span style={{ transform: `scaleX(${entry[metric] / max})` }} />
                    </span>
                    <span key={path}>{entry[metric]} {metric === 'time' ? 'ms' : 'MiB'}</span>
                  </div>
                ))}
              </div>
            );
          })}
        </div>
      </div>
      <p className={styles.note}>December 3, 2026 · 10 runs per language · Matching outputs. Timings varied substantially.</p>
      <div className={styles.benchmarkLinks}>
        <Link href={`/benchmarks/custom/${path}`} className={styles.more}>
          Test details <ArrowRight size={16} />
        </Link>
        <Link href="/benchmarks/overview" className={styles.more}>
          All benchmarks <ArrowRight size={16} />
        </Link>
      </div>
    </section>
  );
}
