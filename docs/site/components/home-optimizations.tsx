import { ArrowRight } from 'lucide-react';
import Link from 'next/link';
import { OptimizationList } from './home-optimization-list';
import styles from '@/app/home.module.css';

const inventory = '/internal-engineering/06-optimization-inventory';
const libraries = [
  ['uWebSockets', 'libuv', 'OpenSSL'],
  ['simdjson', 'Glaze', 'Dragonbox'],
  ['libsodium', 'xxHash', 'oneTBB'],
];

function Box({ x, y, width, label, accent = false }: {
  x: number; y: number; width: number; label: string; accent?: boolean;
}) {
  return (
    <g transform={`translate(${x} ${y})`}>
      <rect width={width} height="28" rx="6" fill={accent ? 'var(--tint)' : 'var(--surface)'}
        stroke={accent ? 'currentColor' : 'var(--bar)'} />
      <text x={width / 2} y="18">{label}</text>
    </g>
  );
}

const topics = [
  {
    title: 'Escape analysis',
    body: 'When a point never leaves a function, CP3 can store it on the stack and skip a separate allocation on the heap.',
    link: 'How CP3 places objects',
    href: `${inventory}/01-escape-analysis`,
    diagram: (
      <>
        <Box x={4} y={42} width={122} label="new Point(x, y)" />
        <path d="M126 56h21m-5 -5 5 5-5 5" />
        <rect x="154" y="9" width="96" height="94" rx="10" fill="var(--surface)" stroke="var(--bar)" />
        <text x="202" y="29">stack</text>
        <Box x={162} y={42} width={80} label="x, y" accent />
        <path d="M168 82h68m-68 9h45" stroke="var(--bar)" />
      </>
    ),
  },
  {
    title: 'SIMD loop vectorization',
    body: 'When CP3 can prove an array sum won’t overflow, the compiler can use SIMD to add several pairs of numbers with one CPU instruction.',
    link: 'How CP3 vectorizes sums',
    href: `${inventory}/04-numeric-fast-paths#widening-sums-over-growable-arrays`,
    diagram: (
      <>
        <path d="M21 53h10m-5 -5v10M16 73h224" />
        {[1, 2, 3, 4].map((n, i) => (
          <g key={n} transform={`translate(${42 + i * 50} 0)`}>
            <Box x={0} y={5} width={42} label={String(n)} />
            <Box x={0} y={39} width={42} label={String(n + 4)} />
            <Box x={0} y={79} width={42} label={String(n * 2 + 4)} accent />
          </g>
        ))}
      </>
    ),
  },
  {
    title: 'Native runtime libraries',
    body: 'CP3 uses specialized libraries for networking, JSON, hashing, and parallel work. The compiler links them as your program needs them.',
    link: 'See all runtime libraries',
    href: '/internal-engineering/05-runtime-libraries#libraries-in-use',
    diagramLabel: libraries.flat().join(', '),
    diagram: libraries.map((row, i) => (
      <g key={row[0]} transform={`translate(0 ${7 + i * 35})`}>
        <Box x={2} y={0} width={96} label={row[0]} accent={i === 1} />
        <Box x={105} y={0} width={62} label={row[1]} accent={i === 1} />
        <Box x={174} y={0} width={84} label={row[2]} accent={i === 1} />
      </g>
    )),
  },
  {
    title: 'Callback fusion',
    body: 'Calibrate a million sensor readings, discard noise, then total the rest. CP3 can fuse those steps into one loop without building two temporary arrays.',
    link: 'How callbacks combine',
    href: `${inventory}/04-numeric-fast-paths#numeric-callback-fusion`,
    diagram: (
      <>
        <path d="M63 45h26m-5-5 5 5-5 5m79-5h22m-5-5 5 5-5 5" />
        <text x="35" y="21">map</text>
        <text x="128" y="21">filter</text>
        <text x="221" y="21">reduce</text>
        <Box x={7} y={31} width={56} label="x − 2" />
        <Box x={93} y={31} width={70} label="x &gt; 0" />
        <Box x={189} y={31} width={64} label="sum + x" accent />
        <path d="M221 59v9q0 17-17 17H52q-17 0-17-17v-5m-5 5 5-5 5 5" strokeDasharray="3 3" />
      </>
    ),
  },
  {
    title: 'Non-blocking I/O',
    body: 'While one connection waits for data, your server can handle others. libuv tells the CP3 event loop when a socket is ready.',
    link: 'How the event loop works',
    href: `${inventory}/02-async-and-promises`,
    diagram: (
      <>
        <Box x={5} y={13} width={76} label="waiting" />
        <Box x={5} y={71} width={76} label="ready" accent />
        <path d="M81 27h22q23 0 23 15" strokeDasharray="3 4" />
        <path d="M81 85h22q23 0 23-15m-5 5 5-5 5 5M154 56h15m-5-5 5 5-5 5" />
        <Box x={98} y={42} width={56} label="libuv" accent />
        <Box x={174} y={42} width={84} label="event loop" />
      </>
    ),
  },
  {
    title: 'AVX2 text processing',
    body: 'On CPUs with AVX2, a native release build can change the case of 32 ASCII characters at once. Shorter strings use a smaller loop.',
    link: 'Text processing',
    href: `${inventory}/04-numeric-fast-paths#text-kernels`,
    diagram: (
      <>
        <Box x={4} y={5} width={252} label="abcdefghijklmnopqrstuvwxyz012345" />
        <path d="M21 40v28m-5-5 5 5 5-5M239 40v28m-5-5 5 5 5-5" />
        <text x="130" y="60">32 bytes · AVX2</text>
        <Box x={4} y={78} width={252} label="ABCDEFGHIJKLMNOPQRSTUVWXYZ012345" accent />
      </>
    ),
  },
  {
    title: 'Zero-copy worker messages',
    body: 'When you create a message just to send it to a worker, CP3 can transfer ownership directly if it proves the sender keeps no references.',
    link: 'How ownership transfers',
    href: `${inventory}/decisions#transformations`,
    diagram: (
      <>
        <Box x={6} y={42} width={64} label="main" />
        <Box x={190} y={42} width={64} label="worker" />
        <path d="M70 56h113m-5-5 5 5-5 5" />
        <rect x="107" y="41" width="46" height="30" rx="4" fill="var(--tint)" />
        <path d="M109 44l21 15 21-15" />
        <text x="130" y="95">0 copies</text>
      </>
    ),
  },
  {
    title: 'Compile-time devirtualization',
    body: 'When CP3 proves the exact class at a virtual call site, it can call the resolved method directly and skip the runtime dispatch lookup.',
    link: 'How CP3 resolves virtual calls',
    href: `${inventory}/08-functions-and-calls/01-effects-and-dispatch#devirtualization`,
    diagram: (
      <>
        <text x="55" y="22">virtual call</text>
        <text x="198" y="22">direct call</text>
        <Box x={4} y={34} width={102} label="obj.area()" />
        <path d="M111 48h29m-6-6 6 6-6 6" />
        <Box x={145} y={34} width={106} label="Circle::area()" accent />
        <path d="M55 62v14m-4-4 4 4 4-4" strokeDasharray="2 3" />
        <rect x="17" y="79" width="76" height="24" rx="4" fill="var(--surface)" stroke="var(--bar)" />
        <text x="55" y="95">vtable</text>
      </>
    ),
  },
];

export function Optimizations() {
  return (
    <OptimizationList>
      {topics.map(({ title, body, link, href, diagram, diagramLabel }) => (
        <Link key={title} href={href}>
          <div className={styles.diagram}>
            <svg role="img" aria-hidden={!diagramLabel} aria-label={diagramLabel}
              viewBox="0 0 260 112" fill="none" stroke="currentColor" textAnchor="middle"
              strokeWidth="1.4" strokeLinecap="round" strokeLinejoin="round">{diagram}</svg>
          </div>
          <h3>{title}</h3>
          <p>{body}</p>
          <span className={styles.more}>{link} <ArrowRight size={16} /></span>
        </Link>
      ))}
      <Link className={styles.optimizationExplore} href={inventory}>
        <svg className={styles.exploreIceberg} viewBox="0 0 260 124" preserveAspectRatio="none" aria-hidden="true" fill="none">
          <path d="M0 39H260V124H0Z" fill="var(--iceberg-water)" />
          <g className={styles.icebergShape} strokeLinejoin="round">
            <path d="M86 39 105 18 118 24 136 5 159 17 179 39Z" fill="var(--iceberg-tip)" stroke="var(--iceberg-edge)" />
            <path d="M86 39 105 18 118 24 136 5 130 39Z" fill="var(--iceberg-light)" />
            <path d="M136 5 159 17 146 39H130Z" fill="var(--iceberg-facet)" />
            <path d="M86 39H179L205 60 185 88 145 118 98 97 61 68Z" fill="var(--iceberg-deep)" stroke="var(--iceberg-edge)" />
            <path d="M86 39H130L116 69 98 97 61 68Z" fill="var(--iceberg-facet)" />
            <path d="M130 39H179L205 60 164 65 116 69Z" fill="var(--iceberg-mid)" />
            <path d="M116 69 164 65 145 118 98 97Z" fill="var(--iceberg-light)" opacity=".58" />
            <path d="M164 65 205 60 185 88 145 118Z" fill="var(--iceberg-mid)" opacity=".7" />
          </g>
          <path d="M0 39H260" stroke="var(--iceberg-edge)" strokeWidth="1" />
          <path d="M14 45H64M194 45H244M29 85H46M220 73H244" stroke="var(--iceberg-edge)" strokeWidth=".7" opacity=".45" />
        </svg>
        <h3>Inside the optimizer</h3>
        <p>There are dozens more optimizations beneath the surface. Explore how CP3 applies them.</p>
        <span className={styles.exploreAction}>
          All optimizations <span className={styles.exploreArrow}><ArrowRight size={19} aria-hidden="true" /></span>
        </span>
      </Link>
    </OptimizationList>
  );
}
