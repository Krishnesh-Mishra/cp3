'use client';

import { useEffect, useState, type ReactNode } from 'react';
import { Activity, ArrowUpRight, Check, CodeXml, Copy, FileCode2, X } from 'lucide-react';
import Link from 'next/link';
import styles from '@/app/home.module.css';

type Snippet = { id: string; label: string; file: string; code: string; highlighted: ReactNode };

// Selected health-server-multi results from the same December 3 snapshot
// as the workload highlights. Keep the two metrics on the same cohort.
const servers = [
  { name: 'CP3', reqPerSec: 69962, rss: 30.7 },
  { name: 'Go', reqPerSec: 53039, rss: 72 },
  { name: 'Fastify', reqPerSec: 37153, rss: 54.5 },
  { name: '.NET', reqPerSec: 34020, rss: 363.5 },
  { name: 'Node.js', reqPerSec: 30963, rss: 50.9 },
  { name: 'Java', reqPerSec: 28846, rss: 381.6 },
];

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
  const max = Math.max(...servers.map(row => row[metric]));

  return (
    <section className={styles.chart} aria-label="Multi-core HTTP benchmark">
      <div className={styles.toolbar}>
        <h2><Activity size={17} /> Multi-core HTTP</h2>
        <div className={styles.switcher} role="group" aria-label="Metric">
          <span aria-hidden="true" style={{ transform: memory ? 'translateX(100%)' : 'none' }} />
          <button type="button" aria-pressed={!memory} onClick={() => setMemory(false)}>Req/s</button>
          <button type="button" aria-pressed={memory} onClick={() => setMemory(true)}>Memory</button>
        </div>
      </div>
      <div className={styles.results} aria-live="polite">
        <p>{memory ? 'Peak RSS in MiB · Lower is better' : 'Requests per second · Higher is better'}</p>
        {servers.map(row => (
          <div key={row.name} className={styles.row} data-cp3={row.name === 'CP3'}>
            <span>{row.name}</span>
            <span className={styles.track}>
              <span style={{ transform: `scaleX(${row[metric] / max})` }} />
            </span>
            <span key={metric}>{row[metric].toLocaleString('en-US')}</span>
          </div>
        ))}
      </div>
      <div className={styles.caption}>
        Dec 3, 2026 · Selected servers · 1 run
        <Link href="/benchmarks/custom/network/02-health-server-multi/">Full results <ArrowUpRight size={14} /></Link>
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
