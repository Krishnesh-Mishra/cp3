import { HomeLayout } from 'fumadocs-ui/layouts/home';
import { baseOptions } from '@/lib/layout.shared';
import Link from 'next/link';
import { ArrowRight, Check } from 'lucide-react';
import type { ReactNode } from 'react';
import { HomeCodeWindow } from '@/components/home-code-window';

export default function HomePage() {
  return (
    <HomeLayout {...baseOptions()}>
      <main className="flex flex-1 flex-col">
        {/* 1 — Hero: what CP3 is, and the one action that matters */}
        <section className="flex flex-col items-center px-6 pt-16 text-center sm:pt-20">
          <p className="home-enter home-badge inline-flex items-center gap-2 rounded-full border border-fd-border bg-fd-card/70 px-3.5 py-1.5 text-xs font-semibold uppercase tracking-[0.18em] text-fd-muted-foreground backdrop-blur-md">
            <span className="relative flex size-2">
              <span className="absolute inline-flex h-full w-full animate-ping rounded-full bg-fd-primary opacity-60" />
              <span className="relative inline-flex size-2 rounded-full bg-fd-primary" />
            </span>
            CP3 Documentation
          </p>

          <h1
            className="home-enter mt-6 max-w-3xl text-5xl font-bold leading-[1.05] tracking-[-0.02em] text-fd-foreground sm:text-6xl"
            style={{ animationDelay: '70ms' }}
          >
            Learn CP3 from the first page.
            <br />
            <span className="home-gradient-text">No experience needed.</span>
          </h1>

          <p
            className="home-enter mt-5 max-w-2xl text-lg leading-8 text-fd-muted-foreground"
            style={{ animationDelay: '140ms' }}
          >
            CP3 is a statically typed language that compiles to native executables. Its syntax
            is shaped like JavaScript and TypeScript, and these docs teach it from zero, in
            order — read, run the examples, and build up step by step.
          </p>

          <div
            className="home-enter mt-8 flex flex-wrap items-center justify-center gap-3"
            style={{ animationDelay: '210ms' }}
          >
            <Link
              href="/introduction"
              className="group inline-flex items-center gap-2 rounded-xl bg-fd-primary px-6 py-3 text-sm font-semibold text-fd-primary-foreground shadow-[0_8px_30px_-8px_var(--color-fd-primary)] transition-all duration-200 ease-out hover:-translate-y-0.5 hover:shadow-[0_14px_38px_-8px_var(--color-fd-primary)] focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-fd-primary focus-visible:ring-offset-2 active:scale-[0.97]"
            >
              Start reading the docs
              <ArrowRight className="size-4 transition-transform duration-200 ease-out group-hover:translate-x-1" />
            </Link>
            <a
              href="https://github.com/Krishnesh-Mishra/cp3"
              target="_blank"
              rel="noreferrer"
              className="rounded-xl border border-fd-border bg-fd-card px-5 py-3 text-sm font-medium text-fd-foreground transition-all duration-200 ease-out hover:-translate-y-0.5 hover:bg-fd-accent hover:text-fd-accent-foreground focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-fd-primary focus-visible:ring-offset-2 active:scale-[0.97]"
            >
              GitHub
            </a>
          </div>
        </section>

        {/* 2 — How it looks: the same service in four languages, with live results */}
        <section className="px-6 py-20">
          <div className="mx-auto grid w-full max-w-6xl items-center gap-10 lg:grid-cols-2">
            <div className="home-enter" style={{ animationDelay: '280ms' }}>
              <p className="text-xs font-semibold uppercase tracking-[0.18em] text-fd-primary">
                How it looks
              </p>
              <h2 className="mt-3 text-3xl font-bold tracking-[-0.01em] text-fd-foreground sm:text-4xl">
                Familiar syntax.
                <br />
                Serious machinery.
              </h2>
              <p className="mt-4 max-w-lg leading-7 text-fd-muted-foreground">
                One small HTTP service, written four ways. The CP3 version reads like the
                JavaScript and TypeScript code it resembles — and underneath, it runs on
                every core, through a native event loop, with no interpreter in between.
              </p>
              <ul className="mt-6 space-y-3">
                <Point>Syntax shaped like JavaScript and TypeScript — readable on day one.</Point>
                <Point>Checked before it runs — types and shapes verified at compile time.</Point>
                <Point>Every core used — one event loop per CPU, compiled to a native binary.</Point>
              </ul>
              <p className="mt-6 text-sm leading-6 text-fd-muted-foreground">
                The terminal shows the latest recorded multi-core run of this exact case:
                requests per second and RAM use for every language. The{' '}
                <Link href="/benchmarks/custom/network/02-health-server-multi/" className="font-medium text-fd-foreground underline decoration-fd-border underline-offset-4 transition-colors hover:decoration-fd-primary">
                  full case
                </Link>{' '}
                includes all entries and the verification record.
              </p>
            </div>
            <div className="home-enter" style={{ animationDelay: '350ms' }}>
              <HomeCodeWindow />
            </div>
          </div>
        </section>

        {/* 3 — Why CP3 */}
        <section className="px-6 py-16">
          <div className="mx-auto w-full max-w-6xl">
            <h2 className="home-enter text-3xl font-bold tracking-[-0.01em] text-fd-foreground" style={{ animationDelay: '400ms' }}>
              Why CP3
            </h2>
            <div className="mt-8 grid gap-x-8 gap-y-10 sm:grid-cols-2 lg:grid-cols-4">
              <Why
                delay="430ms"
                title="Errors caught before running"
                body="Types and shapes are checked at compile time. Diagnostics name the problem and point at the fix, so whole classes of runtime failures never reach the finished program."
              />
              <Why
                delay="480ms"
                title="Fast native binaries"
                body="Programs compile to C++ and then to a native executable. There is no interpreter to start and no runtime to ship alongside your program."
              />
              <Why
                delay="530ms"
                title="Memory without pauses"
                body="Deterministic lifetimes replace a tracing garbage collector, and objects proven local to a function can skip the heap entirely. No collection pauses in running code."
              />
              <Why
                delay="580ms"
                title="A complete standard library"
                body="HTTP servers and clients, WebSockets, typed JSON, files, cryptography, and concurrency are built in — reachable from the first program, with no packages to assemble."
              />
            </div>
            <p className="home-enter mt-10 max-w-3xl text-sm leading-6 text-fd-muted-foreground" style={{ animationDelay: '610ms' }}>
              Measured, not claimed: 131 benchmark cases compare CP3 against other languages
              with recorded results in the{' '}
              <Link href="/benchmarks/overview" className="font-medium text-fd-foreground underline decoration-fd-border underline-offset-4 transition-colors hover:decoration-fd-primary">
                Benchmarks section
              </Link>
              .
            </p>
          </div>
        </section>

        {/* 4 — What you can build */}
        <section className="px-6 py-16">
          <div className="mx-auto w-full max-w-6xl">
            <h2 className="home-enter text-3xl font-bold tracking-[-0.01em] text-fd-foreground" style={{ animationDelay: '640ms' }}>
              What you can build
            </h2>
            <div className="home-enter mt-6 divide-y divide-fd-border border-y border-fd-border" style={{ animationDelay: '680ms' }}>
              <UseRow
                title="Web servers and APIs"
                body="HTTP and WebSocket services with routing, middleware, and typed JSON."
                href="/standard-library/13-network/"
              />
              <UseRow
                title="Tools and automation"
                body="Command-line tools and scripts with files, processes, paths, and text processing."
                href="/standard-library/00-overview/"
              />
              <UseRow
                title="Concurrent systems"
                body="Asynchronous and parallel workloads with structured concurrency."
                href="/language/02-functions/"
              />
              <UseRow
                title="Games and native apps"
                body="Performance-sensitive programs that compile to a single native executable."
                href="/benchmarks/overview/"
              />
            </div>
          </div>
        </section>

        {/* Footer links */}
        <section className="border-t border-fd-border px-6 py-10">
          <nav
            aria-label="Documentation quick links"
            className="mx-auto flex w-full max-w-6xl flex-wrap items-center justify-center gap-x-6 gap-y-3 text-sm text-fd-muted-foreground"
          >
            <DocLink href="/introduction">Introduction</DocLink>
            <DocLink href="/quick-start">Quick start</DocLink>
            <DocLink href="/language/00-overview">Language</DocLink>
            <DocLink href="/standard-library/00-overview">Standard Library</DocLink>
            <DocLink href="/cli-and-compiler/00-overview">CLI</DocLink>
            <DocLink href="/internal-engineering/00-overview">Internal Engineering</DocLink>
            <DocLink href="/api-reference/00-overview">API reference</DocLink>
            <DocLink href="/benchmarks/overview">Benchmarks</DocLink>
          </nav>
        </section>
      </main>
    </HomeLayout>
  );
}

function Point({ children }: { children: ReactNode }) {
  return (
    <li className="flex items-start gap-2.5 leading-6 text-fd-foreground">
      <Check className="mt-1 size-4 shrink-0 text-fd-primary" />
      <span>{children}</span>
    </li>
  );
}

function Why({ title, body, delay }: { title: string; body: string; delay: string }) {
  return (
    <div className="home-enter border-t-2 border-fd-primary/40 pt-4" style={{ animationDelay: delay }}>
      <h3 className="text-base font-semibold text-fd-foreground">{title}</h3>
      <p className="mt-2 text-sm leading-6 text-fd-muted-foreground">{body}</p>
    </div>
  );
}

function UseRow({ title, body, href }: { title: string; body: string; href: string }) {
  return (
    <Link
      href={href}
      className="group flex items-center justify-between gap-6 py-5 transition-colors duration-200 hover:bg-fd-accent/40 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-inset focus-visible:ring-fd-primary"
    >
      <span>
        <span className="block font-semibold text-fd-foreground">{title}</span>
        <span className="mt-1 block text-sm leading-6 text-fd-muted-foreground">{body}</span>
      </span>
      <ArrowRight className="size-5 shrink-0 text-fd-muted-foreground transition-all duration-200 group-hover:translate-x-1 group-hover:text-fd-primary" />
    </Link>
  );
}

function DocLink({ href, children }: { href: string; children: ReactNode }) {
  return (
    <Link href={href} className="transition-colors hover:text-fd-foreground hover:underline">
      {children}
    </Link>
  );
}
