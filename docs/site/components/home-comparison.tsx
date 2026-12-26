'use client';

import { useEffect, useState, type ReactNode } from 'react';
import { Activity, ArrowUpRight, Check, CodeXml, Copy, FileCode2, X } from 'lucide-react';
import Link from '@/components/latest-link';
import styles from '@/app/home.module.css';
import httpResults from './home-http-results.json';

type Snippet = { id: string; label: string; file: string; code: string; highlighted: ReactNode };

const serverNames: Record<string, string> = {
  cp3: 'CP3', cpp: 'C++', rust: 'Rust', go: 'Go', js: 'Node.js',
  'js-fastify': 'Fastify', python: 'Python', java: 'Java', dotnet: '.NET',
};

export function CopyButton({ code, label = 'Copy code' }: { code: string; label?: string }) {
  const [message, setMessage] = useState('');
  useEffect(() => {
    if (!message) return;
    const timer = setTimeout(() => setMessage(''), 2000);
    return () => clearTimeout(timer);
  }, [message]);

  async function copy() {
    try {
      await navigator.clipboard.writeText(code);
      setMessage('Copied');
    } catch {
      setMessage('Copy failed. Select the code to copy it manually.');
    }
  }

  return (
    <button type="button" className={styles.copy} onClick={copy} title={label} aria-label={label}>
      {message === 'Copied' ? <Check /> : message ? <X /> : <Copy />}
      <span role="status">{message}</span>
    </button>
  );
}

function Chart() {
  const [memory, setMemory] = useState(false);
  const metric = memory ? 'rss' : 'reqPerSec';
  const rows = httpResults.rows.map(row => ({ lang: row.lang, value: row[metric] as number | null }));
  const max = Math.max(1, ...rows.map(row => row.value ?? 0));
  rows.sort(memory
    ? (a, b) => (a.value ?? Number.MAX_VALUE) - (b.value ?? Number.MAX_VALUE)
    : (a, b) => (b.value ?? 0) - (a.value ?? 0));
  const date = httpResults.date && new Date(`${httpResults.date}T00:00:00Z`).toLocaleDateString(
    'en-US', { year: 'numeric', month: 'short', day: 'numeric', timeZone: 'UTC' },
  );

  return (
    <section className={styles.chart} aria-label="Single-core HTTP benchmark">
      <div className={styles.toolbar}>
        <h2><Activity size={17} /> Single-core HTTP</h2>
        <div className={styles.switcher} role="group" aria-label="Metric">
          <span aria-hidden="true" style={{ transform: memory ? 'translateX(100%)' : 'none' }} />
          <button type="button" aria-pressed={!memory} onClick={() => setMemory(false)}>Req/s</button>
          <button type="button" aria-pressed={memory} onClick={() => setMemory(true)}>Memory</button>
        </div>
      </div>
      <div className={styles.results} aria-live="polite">
        <p>{memory ? 'Peak RSS in MiB · Lower is better' : 'Requests per second · Higher is better'}</p>
        {rows.map(row => (
          <div key={row.lang} className={styles.row} data-cp3={row.lang === 'cp3'}>
            <span>{serverNames[row.lang] ?? row.lang}</span>
            {row.value == null ? <span /> : (
              <span className={styles.track} aria-hidden="true">
                <span style={{ transform: `scaleX(${row.value / max})` }} />
              </span>
            )}
            <span key={metric}>{row.value?.toLocaleString('en-US') ?? '—'}</span>
          </div>
        ))}
      </div>
      <div className={styles.caption}>
        {date}
        <Link href={httpResults.url}>Full results <ArrowUpRight size={14} /></Link>
      </div>
    </section>
  );
}

export function Comparison({ snippets }: { snippets: Snippet[] }) {
  const [selected, setSelected] = useState(0);
  const active = snippets[selected];
  return (
    <div className={styles.frame}>
      <div className={styles.comparison}>
        <section className={styles.editor} aria-label="HTTP server examples">
          <div className={styles.toolbar}>
            <CodeXml size={19} />
            <div className={styles.languages} role="group" aria-label="Example language">
              <span aria-hidden="true" style={{ transform: `translateX(${selected * 100}%)` }} />
              {snippets.map((snippet, index) => (
                <button type="button" aria-pressed={active.id === snippet.id}
                  key={snippet.id} onClick={() => setSelected(index)}>
                  {snippet.label}
                </button>
              ))}
            </div>
            <CopyButton key={active.id} code={active.code} />
          </div>
          <div className={styles.code} key={active.id} tabIndex={0} aria-label={active.file}>
            {active.highlighted}
          </div>
          <div className={styles.caption}>
            <span><FileCode2 size={14} /> {active.file}</span>
            <span>Single-route example</span>
          </div>
        </section>
        <Chart />
      </div>
    </div>
  );
}
