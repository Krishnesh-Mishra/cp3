import { HomeLayout } from 'fumadocs-ui/layouts/home';
import { ArrowRight, ArrowUpRight, Download } from 'lucide-react';
import Link from 'next/link';
import { baseOptions } from '@/lib/layout.shared';
import { HeroWave } from '@/components/hero-wave';
import { FeatureArt } from '@/components/home-art';
import { HomeCodeWindow, LibraryExamples } from '@/components/home-code-window';
import { Performance } from '@/components/home-explore';
import { HomeInteractions } from '@/components/home-interactions';
import styles from './home.module.css';

const navigation = [
  { text: 'Docs', url: '/introduction' },
  { text: 'API reference', url: '/api-reference/00-overview' },
  { text: 'Benchmarks', url: '/benchmarks/overview' },
  { text: 'Releases', url: '/releases/00-overview' },
];

const features = [
  {
    art: 'layers',
    title: 'No tracing GC',
    body: 'Use objects, arrays, and closures freely. CP3 manages their lifetimes automatically without a tracing garbage collector.',
    link: 'Memory management',
    url: '/internal-engineering/02-no-garbage-collector',
  },
  {
    art: 'bridge',
    title: 'C and C++ interop',
    body: 'Keep the SDKs you already rely on. Generate typed bindings from supported headers and call native functions directly from CP3.',
    link: 'Connect a native library',
    url: '/package-management/03-native-libraries/01-install-and-call',
  },
  {
    art: 'blocks',
    title: 'Batteries included',
    body: 'Serve HTTP, open WebSockets, and parse typed JSON with the standard library, powered by uWebSockets, libuv, and simdjson.',
    link: 'Explore the standard library',
    url: '/api-reference/standard-library/00-overview',
  },
] as const;

export default function HomePage() {
  return (
    <HomeLayout {...baseOptions()} links={navigation} className={styles.home}>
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
          <Link href="/releases/v0.3.1" className={styles.release}>
            What’s new in CP3 v0.3.1 <ArrowRight size={15} />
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

      <LibraryExamples />
      <Performance />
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
        <a href="https://github.com/Krishnesh-Mishra/cp3">GitHub <ArrowUpRight size={14} /></a>
      </footer>
    </HomeLayout>
  );
}
