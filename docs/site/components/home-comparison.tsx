'use client';

import { useEffect, useState, type ReactNode } from 'react';
import { Activity, ArrowUpRight, Check, CodeXml, Copy, FileCode2, X } from 'lucide-react';
import Link from 'next/link';
import styles from '@/app/home.module.css';
import httpResults from './cp3-http-results.json';

type Snippet = { id: string; label: string; file: string; code: string; highlighted: ReactNode };

const routes = {
  plaintext: '/plaintext',
  db: '/db',
  queries: '/queries?queries=20',
  fortunes: '/fortunes',
  updates: '/updates?queries=20',
  cachedQueries: '/cached-queries?queries=20',
} satisfies Record<keyof typeof httpResults.routes, string>;
type Route = keyof typeof routes;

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
  const [route, setRoute] = useState<Route>('plaintext');
  const metric = memory ? 'peakRssMiB' : 'requestsPerSecond';
  const servers = httpResults.routes[route];
  const max = Math.max(...servers.map(row => row[metric]));

  return (
    <section id="http-benchmark" className={styles.chart} aria-label="Single-worker and multi-worker HTTP results">
      <div className={styles.toolbar}>
        <h2><Activity size={17} /> HTTP benchmark</h2>
        <div className={styles.switcher} role="group" aria-label="Metric">
          <span aria-hidden="true" style={{ transform: memory ? 'translateX(100%)' : 'none' }} />
          <button type="button" aria-pressed={!memory} onClick={() => setMemory(false)}>Req/s</button>
          <button type="button" aria-pressed={memory} onClick={() => setMemory(true)}>Memory</button>
        </div>
      </div>
      <div className={styles.httpPanel}>
        <label className={styles.httpWorkload}>
          Workload
          <select value={route} onChange={event => setRoute(event.currentTarget.value as Route)}>
            {(Object.keys(routes) as Route[]).map(key => (
              <option value={key} key={key}>{routes[key]}</option>
            ))}
          </select>
        </label>
        <div className={`${styles.results} ${styles.httpResults}`} aria-live="polite">
          <p>{memory ? 'Median peak process RSS (MiB)' : 'Median requests per second'}</p>
          {servers.map(row => (
            <div key={row.workers} className={styles.row} data-cp3={row.workers > 1}>
              <span>{row.workers} {row.workers === 1 ? 'worker' : 'workers'}</span>
              <span className={styles.track}>
                <span style={{ transform: `scaleX(${row[metric] / max})` }} />
              </span>
              <span key={metric}>{row[metric].toLocaleString('en-US', {
                maximumFractionDigits: memory ? 1 : 0,
              })}</span>
            </div>
          ))}
        </div>
      </div>
      <div className={styles.caption}>
        CP3 {httpResults.compiler} · {httpResults.platform} · {httpResults.trials} trials
        <Link href="/benchmarks/industry/cp3-0.4.1-http/">Method <ArrowUpRight size={14} /></Link>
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
            <span>Single-worker example</span>
          </div>
        </section>
        <Chart />
      </div>
    </div>
  );
}
