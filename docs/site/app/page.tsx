import { current } from '@/lib/versions';
import { HomeLayout } from 'fumadocs-ui/layouts/home';
import { ArrowRight, ArrowUpRight, Download } from 'lucide-react';
import Link from '@/components/latest-link';
import { baseOptions } from '@/lib/layout.shared';
import { HeroWave } from '@/components/hero-wave';
import { FeatureArt } from '@/components/home-art';
import { HomeCodeWindow, LibraryExamples } from '@/components/home-code-window';
import { Performance } from '@/components/home-explore';
import { HomeInteractions } from '@/components/home-interactions';
import { HomeHeader } from '@/components/home-header';
import { Optimizations } from '@/components/home-optimizations';
import { highlights } from '@/components/home-results';
import styles from './home.module.css';

const navigation = [
  { text: 'Docs', url: '/latest/docs/introduction' },
  { text: 'API reference', url: '/latest/api-reference/00-overview' },
  { text: 'Benchmarks', url: '/latest/benchmarks/overview' },
  { text: 'Releases', url: '/releases/00-overview' },
];

function bindingSummary(stats: typeof highlights.bindings) {
  if (!stats) return 'CP3 reads your library’s headers and generates typed bindings for supported functions.';
  const count = stats.bound === stats.external
    ? `all ${stats.bound.toLocaleString('en-US')}`
    : `${stats.bound.toLocaleString('en-US')} of ${stats.external.toLocaleString('en-US')}`;
  return <>CP3 generated bindings for <strong>{count} C functions</strong> in our sample of {stats.sdks} {stats.sdks === 1 ? 'SDK' : 'SDKs'}.</>;
}

const arrays = highlights.workloads.find(run => run.name === 'array-growth');
const arrayTime = (lang: string) => arrays?.rows.find(row => row.lang === lang)?.medianMs;
const [cp3, cpp, rust] = ['cp3', 'cpp', 'rust'].map(arrayTime);

const features = [
  {
    art: 'syntax',
    title: 'TypeScript syntax',
    body: 'Define data with interfaces, reuse code with generics, and write asynchronous functions with async and await.',
    link: 'Coming from TypeScript',
    url: '/for-js-developers',
  },
  {
    art: 'bridge',
    title: 'C and C++ interop',
    body: <>Call libraries like OpenSSL and CUDA directly. {bindingSummary(highlights.bindings)}</>,
    link: 'See compatibility results',
    url: '/benchmarks/custom/native-install/01-compatibility',
  },
  {
    art: 'speed',
    title: 'Native performance',
    body: cp3 && cpp && rust
      ? <>On our 20-million-element array benchmark, CP3 took <strong>{cp3} ms</strong>, compared with {cpp} ms for C++ and {rust} ms for Rust.</>
      : 'Write ordinary loops over typed arrays. The compiler turns them into optimized machine code for your processor.',
    link: 'Compare performance',
    url: arrays?.url ?? '/benchmarks/overview',
  },
  {
    art: 'blocks',
    title: 'Batteries included',
    body: 'Serve HTTP, open WebSockets, parse typed JSON, and work with files using the standard library. No extra packages to install.',
    link: 'Explore the standard library',
    url: '/api-reference/standard-library/00-overview',
  },
  {
    art: 'layers',
    title: 'No tracing GC',
    body: 'Use objects, arrays, and closures freely. CP3 manages their lifetimes automatically without a tracing garbage collector.',
    link: 'Memory management',
    url: '/internal-engineering/06-optimization-inventory/03-ownership-and-garbage-collection',
  },
  {
    art: 'chip',
    title: 'No virtual machine',
    body: 'Build a native executable with one command. Run it on the target machine without installing Node.js or a virtual machine.',
    link: 'Build an executable',
    url: '/cli-and-compiler/01-cli-commands/01-run-build-and-warm',
  },
] as const;

export default function HomePage() {
  return (
    <HomeLayout {...baseOptions()} links={navigation} slots={{ header: HomeHeader }} className={styles.home}>
      <HomeInteractions />
      <div className={styles.stage}>
        <section className={styles.hero}>
          <HeroWave />
          <h1>Write like TypeScript.<br /><span>Run native.</span></h1>
          <p>
            CP3 compiles familiar, statically typed code into native executables
            without a virtual machine or tracing garbage collector.
          </p>
          <div className={styles.actions}>
            <Link className={styles.primary} href="/quick-start">
              Get started <ArrowRight size={18} />
            </Link>
            <a className={styles.secondary} href="https://github.com/Krishnesh-Mishra/cp3/releases/latest">
              <Download size={17} /> Download
            </a>
          </div>
          <Link href={`/releases/${current}`} className={styles.release}>
            What’s new in CP3 {current} <ArrowRight size={15} />
          </Link>
        </section>
        <HomeCodeWindow />
      </div>

      <section className={styles.features} aria-labelledby="why-cp3">
        <h2 id="why-cp3">Why CP3?</h2>
        <div className={styles.columns}>
          {features.map(({ art, title, body, link, url }) => (
            <Link href={url} key={art}>
              <FeatureArt kind={art} />
              <h3>{title}</h3>
              <p>{body}</p>
              <span className={styles.more}>{link} <ArrowRight size={16} /></span>
            </Link>
          ))}
        </div>
      </section>

      <Optimizations />
      <Performance />
      <LibraryExamples />
      <section className={styles.start}>
        <h2>Build your first native app.</h2>
        <div className={styles.actions}>
          <Link className={styles.primary} href="/quick-start">Quick start <ArrowRight size={18} /></Link>
          <Link className={styles.secondary} href="/for-js-developers">Coming from TypeScript?</Link>
        </div>
      </section>
      <footer className={styles.footer}>
        <span>CP3 Programming Language</span>
        <Link href="/internal-engineering/00-overview">Engineering</Link>
        <a href={`${process.env.NEXT_PUBLIC_BASE_PATH ?? ''}/llms.txt`}>llms.txt</a>
        <a href="https://github.com/Krishnesh-Mishra/cp3">GitHub <ArrowUpRight size={14} /></a>
      </footer>
    </HomeLayout>
  );
}
