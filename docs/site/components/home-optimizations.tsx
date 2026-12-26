import { ArrowRight } from 'lucide-react';
import Link from '@/components/latest-link';
import {
  DispatchArt, EscapeArt, EventLoopArt, FusionArt, IcebergArt,
  RuntimeArt, TextArt, VectorArt, WorkerArt, runtimeDiagramLabel,
} from './home-optimization-art';
import { OptimizationList } from './home-optimization-list';
import styles from '@/app/home.module.css';

const inventory = '/internal-engineering/06-optimization-inventory';

const topics = [
  {
    art: EscapeArt,
    title: 'Escape analysis',
    body: 'When a point stays inside a function, CP3 can store it on the stack and skip a heap allocation.',
    link: 'How CP3 places objects',
    href: `${inventory}/06-memory/01-escape-and-stack-storage`,
  },
  {
    art: VectorArt,
    title: 'SIMD loop vectorization',
    body: 'When CP3 proves a sum can’t overflow, SIMD can add several pairs of integers in one instruction.',
    link: 'How CP3 vectorizes sums',
    href: `${inventory}/07-loops-and-arithmetic/04-vectorization#widening-sums-over-growable-arrays`,
  },
  {
    art: RuntimeArt,
    diagramLabel: runtimeDiagramLabel,
    title: 'Native runtime libraries',
    body: 'CP3 links the libraries your code needs, from uWebSockets for HTTP to simdjson for JSON parsing.',
    link: 'See all runtime libraries',
    href: '/internal-engineering/05-runtime-libraries#libraries-in-use',
  },
  {
    art: FusionArt,
    title: 'Callback fusion',
    body: 'CP3 can map, filter and sum readings in one loop, skipping two temporary arrays.',
    link: 'How callbacks combine',
    href: `${inventory}/07-loops-and-arithmetic/03-fusion-and-streaming#numeric-callback-fusion`,
  },
  {
    art: EventLoopArt,
    title: 'Non-blocking I/O',
    body: 'While one connection waits for data, libuv tells the CP3 event loop which sockets are ready.',
    link: 'How the event loop works',
    href: `${inventory}/10-async-and-io/01-event-loop-and-timers`,
  },
  {
    art: TextArt,
    title: 'AVX2 text processing',
    body: 'On AVX2 CPUs, a native release build can change the case of 32 ASCII characters at once.',
    link: 'How CP3 processes text',
    href: `${inventory}/09-collections-and-text/02-string-operations#text-kernels`,
  },
  {
    art: WorkerArt,
    title: 'Zero-copy worker messages',
    body: 'If the sender keeps no references to a fresh message, CP3 can transfer it directly to a worker.',
    link: 'How ownership transfers',
    href: `${inventory}/10-async-and-io/03-workers-and-parallelism#fresh-message-ownership-transfer`,
  },
  {
    art: DispatchArt,
    title: 'Compile-time devirtualization',
    body: 'Knowing the exact class lets CP3 replace a virtual method lookup with a direct call.',
    link: 'How CP3 resolves calls',
    href: `${inventory}/08-functions-and-calls/01-effects-and-dispatch#devirtualization`,
  },
  {
    art: IcebergArt,
    title: 'Inside the optimizer',
    body: 'Explore dozens more optimizations across memory, loops, I/O and the native build.',
    link: 'All optimizations',
    href: inventory,
  },
];

export function Optimizations() {
  return (
    <OptimizationList>
      {topics.map(({ title, body, link, href, art: Art, diagramLabel }) => {
        const explore = href === inventory;
        return (
          <Link version="next" key={title} className={explore ? styles.optimizationExplore : undefined} href={href}>
            <div className={styles.diagram}>
              <svg viewBox="0 0 320 168" role="img" aria-label={diagramLabel} aria-hidden={!diagramLabel}
                fill="none" stroke="currentColor"
                textAnchor="middle" strokeWidth="1.25" strokeLinecap="round" strokeLinejoin="round">
                <Art />
              </svg>
            </div>
            <h3>{title}</h3>
            <p>{body}</p>
            <span className={explore ? styles.exploreAction : styles.more}>
              {link} <ArrowRight size={explore ? 18 : 16} aria-hidden="true" />
            </span>
          </Link>
        );
      })}
    </OptimizationList>
  );
}
