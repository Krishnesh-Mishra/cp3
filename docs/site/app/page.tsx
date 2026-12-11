import { HomeLayout } from 'fumadocs-ui/layouts/home';
import { baseOptions } from '@/lib/layout.shared';
import Link from 'next/link';
import { ArrowRight } from 'lucide-react';
import type { ReactNode } from 'react';

const CODE_LINES = [
  'import console from "std/console";',
  '',
  'const name = "world";',
  'console.log(`Hello, ${name}!`);',
];

export default function HomePage() {
  return (
    <HomeLayout {...baseOptions()}>
      <main className="flex flex-1 flex-col">
        <section className="flex flex-col items-center px-6 pt-16 text-center sm:pt-20">
          <p
            className="home-enter inline-flex items-center gap-2 rounded-full border border-fd-border bg-fd-card px-3.5 py-1.5 text-xs font-semibold uppercase tracking-[0.18em] text-fd-muted-foreground"
          >
            <span className="relative flex size-2">
              <span className="absolute inline-flex h-full w-full animate-ping rounded-full bg-fd-primary opacity-60" />
              <span className="relative inline-flex size-2 rounded-full bg-fd-primary" />
            </span>
            CP3 Documentation
          </p>

          <h1
            className="home-enter mt-6 max-w-3xl text-5xl font-bold tracking-tight text-fd-foreground sm:text-6xl"
            style={{ animationDelay: '90ms' }}
          >
            Learn CP3 from the first page.
            <br />
            <span className="home-gradient-text">No experience needed.</span>
          </h1>

          <p
            className="home-enter mt-5 max-w-2xl text-lg leading-8 text-fd-muted-foreground"
            style={{ animationDelay: '180ms' }}
          >
            CP3 is a statically typed language that compiles to native executables. These
            docs teach it from zero, in order — read, run the examples, and build up step by step.
          </p>

          <div
            className="home-enter mt-8 flex flex-wrap items-center justify-center gap-3"
            style={{ animationDelay: '260ms' }}
          >
            <Link
              href="/introduction"
              className="group inline-flex items-center gap-2 rounded-xl bg-fd-primary px-6 py-3 text-sm font-semibold text-fd-primary-foreground shadow-[0_8px_30px_-8px_var(--color-fd-primary)] transition-all duration-300 hover:-translate-y-0.5 hover:shadow-[0_14px_38px_-8px_var(--color-fd-primary)]"
            >
              Start reading the docs
              <ArrowRight className="size-4 transition-transform duration-300 group-hover:translate-x-1" />
            </Link>
            <a
              href="https://github.com/Krishnesh-Mishra/cp3"
              target="_blank"
              rel="noreferrer"
              className="rounded-xl border border-fd-border bg-fd-card px-5 py-3 text-sm font-medium text-fd-foreground transition-all duration-300 hover:-translate-y-0.5 hover:bg-fd-accent hover:text-fd-accent-foreground"
            >
              GitHub
            </a>
          </div>

          <div
            className="home-enter mt-12 w-full max-w-xl text-left transition-transform duration-500 hover:-translate-y-1"
            style={{ animationDelay: '340ms' }}
          >
            <div className="overflow-hidden rounded-2xl border border-fd-border bg-fd-card shadow-[0_24px_60px_-24px_rgba(0,0,0,0.45)]">
              <div className="flex items-center gap-2 border-b border-fd-border px-4 py-2.5">
                <span className="size-2.5 rounded-full bg-red-400" />
                <span className="size-2.5 rounded-full bg-yellow-400" />
                <span className="size-2.5 rounded-full bg-green-400" />
                <span className="ml-2 font-mono text-xs text-fd-muted-foreground">hello.cp3</span>
              </div>
              <pre className="overflow-x-auto px-5 py-4 font-mono text-sm leading-6 text-fd-foreground">
                {CODE_LINES.map((line, i) => (
                  <div key={i}>{line || ' '}</div>
                ))}
              </pre>
            </div>
          </div>
        </section>

        <section className="px-6 pb-4 pt-14">
          <div className="mx-auto grid w-full max-w-5xl gap-4 sm:grid-cols-3">
            <Feature
              delay="420ms"
              title="From zero, in order"
              body="Every topic builds on the previous one. No prior programming experience is assumed."
            />
            <Feature
              delay="500ms"
              title="Checked before it runs"
              body="Type and shape errors are caught at compile time, with diagnostics that point to the fix."
            />
            <Feature
              delay="580ms"
              title="Native executables"
              body="A .cp3 program compiles to C++ and a native binary. No interpreter ships with your program."
            />
          </div>
        </section>

        <section className="px-6 pb-16 pt-6">
          <nav
            aria-label="Documentation quick links"
            className="mx-auto flex w-full max-w-5xl flex-wrap items-center justify-center gap-x-6 gap-y-3 text-sm text-fd-muted-foreground"
          >
            <DocLink href="/introduction">Introduction</DocLink>
            <DocLink href="/quick-start">Quick start</DocLink>
            <DocLink href="/language/00-overview">Language</DocLink>
            <DocLink href="/standard-library/00-overview">Standard Library</DocLink>
            <DocLink href="/cli-and-compiler/00-overview">CLI</DocLink>
            <DocLink href="/internal-engineering/00-overview">Internal Engineering</DocLink>
          </nav>
        </section>
      </main>
    </HomeLayout>
  );
}

function Feature({ title, body, delay }: { title: string; body: string; delay: string }) {
  return (
    <div
      className="home-enter rounded-2xl border border-fd-border bg-fd-card p-5 text-left transition-all duration-300 hover:-translate-y-1 hover:border-fd-primary/50 hover:shadow-[0_16px_40px_-20px_rgba(0,0,0,0.5)]"
      style={{ animationDelay: delay }}
    >
      <h2 className="text-base font-semibold text-fd-card-foreground">{title}</h2>
      <p className="mt-2 text-sm leading-6 text-fd-muted-foreground">{body}</p>
    </div>
  );
}

function DocLink({ href, children }: { href: string; children: ReactNode }) {
  return (
    <Link href={href} className="transition-colors hover:text-fd-foreground hover:underline">
      {children}
    </Link>
  );
}
