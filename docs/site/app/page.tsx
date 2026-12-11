import { HomeLayout } from 'fumadocs-ui/layouts/home';
import { baseOptions } from '@/lib/layout.shared';
import Link from 'next/link';
import { ArrowRight } from 'lucide-react';
import type { ReactNode } from 'react';
import benchData from '@/components/benchmark-data.json';
import { HomeCodeWindow } from '@/components/home-code-window';

interface BenchTotals {
  total?: number;
  withResults?: number;
  ramCounted?: number;
  medianCp3Rss?: number;
}

const totals = (benchData as { totals?: BenchTotals }).totals ?? {};

export default function HomePage() {
  return (
    <HomeLayout {...baseOptions()}>
      <main className="flex flex-1 flex-col">
        {/* Hero: what CP3 is, stated plainly */}
        <section className="flex flex-col items-center px-6 pt-24 text-center sm:pt-28 lg:px-10">
          <p
            className="home-enter text-xs font-semibold uppercase tracking-[0.18em] text-fd-primary"
          >
            CP3 · Statically typed · Compiled ahead of time
          </p>

          <h1
            className="home-enter mt-6 max-w-3xl text-5xl font-bold leading-[1.05] tracking-[-0.02em] text-fd-foreground sm:text-6xl"
            style={{ animationDelay: '70ms' }}
          >
            Write TypeScript-shaped code.
            <br />
            <span className="home-gradient-text">Ship a native binary.</span>
          </h1>

          <p
            className="home-enter mt-6 max-w-2xl text-lg leading-8 text-fd-muted-foreground"
            style={{ animationDelay: '140ms' }}
          >
            CP3 is a statically typed language whose source reads like JavaScript and
            TypeScript. The compiler checks the whole program, lowers it to C++, and hands
            it to Clang, so the result is a single machine executable — no virtual machine,
            no bundled JavaScript runtime, and nothing extra to install on the machine
            that runs it.
          </p>

          <div
            className="home-enter mt-8 flex flex-wrap items-center justify-center gap-3"
            style={{ animationDelay: '210ms' }}
          >
            <Link
              href="/introduction"
              className="group inline-flex items-center gap-2 rounded-xl bg-fd-primary px-6 py-3 text-sm font-semibold text-fd-primary-foreground shadow-[0_8px_30px_-8px_var(--color-fd-primary)] transition-all duration-200 ease-out hover:-translate-y-0.5 hover:shadow-[0_14px_38px_-8px_var(--color-fd-primary)] focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-fd-primary focus-visible:ring-offset-2 active:scale-[0.97]"
            >
              Start with the introduction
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

        {/* The same service in four languages, with the recorded results */}
        <section className="px-6 py-20 lg:px-10">
          <div className="mx-auto grid w-full max-w-[1400px] items-center gap-10 lg:grid-cols-2">
            <div className="home-enter" style={{ animationDelay: '280ms' }}>
              <p className="text-xs font-semibold uppercase tracking-[0.18em] text-fd-primary">
                One service, four languages
              </p>
              <h2 className="mt-3 text-3xl font-bold tracking-[-0.01em] text-fd-foreground sm:text-4xl">
                The same multi-core HTTP service,
                <br />
                written four ways.
              </h2>
              <p className="mt-5 leading-7 text-fd-muted-foreground">
                Every tab implements the identical contract — <code className="font-mono text-[0.9em] text-fd-foreground">GET /healthz</code> answers
                "ok", <code className="font-mono text-[0.9em] text-fd-foreground">GET /</code> answers "health-server ok", everything else is a 404 — and
                every entry uses all logical cores. Compare what each language asks of the
                programmer: the JavaScript entry forks a worker process per core and wires
                up a framework; the Rust entry declares async handler traits and a
                multi-threaded runtime; the Go entry pins the scheduler and configures a
                router. The CP3 entry states the server, the routes, and the thread count.
                The checking that a dynamic language leaves to runtime failures happens
                here before any native code is produced.
              </p>
              <p className="mt-4 leading-7 text-fd-muted-foreground">
                The terminal under the code is a recorded run of this exact case, not a
                live measurement on the visiting machine: requests per second and RAM use
                for every entry. In that run CP3 sits beside hand-written C++ for speed
                while .NET and Java servers use several times more memory. One option
                controls the scaling —{' '}
                <code className="font-mono text-[0.9em] text-fd-foreground">createServer({'{'} threads: os.cpus() {'}'})</code> puts an event loop on
                every core, and the same source serves on a single loop when the value is 1.
                Across the full benchmark suite of{' '}
                {totals.total ?? 131} cases ({totals.withResults ?? 120} with recorded
                results), the median CP3 process used {totals.medianCp3Rss ?? 12.2} MiB
                across the {totals.ramCounted ?? 115} RAM-counted cases. The{' '}
                <Link
                  href="/benchmarks/custom/network/02-health-server-multi/"
                  className="font-medium text-fd-foreground underline decoration-fd-border underline-offset-4 transition-colors hover:decoration-fd-primary"
                >
                  full case
                </Link>{' '}
                records every entry, every number, and the verification behind them.
              </p>
            </div>
            <div className="home-enter min-w-0" style={{ animationDelay: '350ms' }}>
              <HomeCodeWindow />
            </div>
          </div>
        </section>

        {/* Where CP3 fits: three kinds of work, in prose */}
        <section className="px-6 py-16 lg:px-10">
          <div className="mx-auto w-full max-w-[1400px]">
            <h2
              className="home-enter text-3xl font-bold tracking-[-0.01em] text-fd-foreground"
              style={{ animationDelay: '400ms' }}
            >
              Where CP3 fits
            </h2>
            <div className="mt-10 grid gap-x-10 gap-y-10 md:grid-cols-3">
              <Fit delay="430ms" title="Services and APIs">
                HTTP and WebSocket serving, typed JSON, routing, and middleware come from
                the standard library, and one <code className="font-mono text-[0.9em] text-fd-foreground">threads</code> option spreads serving
                across every core. A service written this way compiles to a single
                executable with established native libraries — uWebSockets, libuv, and
                OpenSSL — doing the protocol work underneath.
              </Fit>
              <Fit delay="480ms" title="Tools and automation">
                Files, processes, paths, text processing, and cryptography are built into
                the language rather than assembled from packages. A utility written in CP3
                checks its own types before it runs, then ships as one binary a machine can
                execute without a CP3 installation.
              </Fit>
              <Fit delay="530ms" title="Performance-sensitive programs">
                Dynamic arrays grow like JavaScript arrays but store data contiguously;
                <code className="font-mono text-[0.9em] text-fd-foreground"> parallel.run</code> distributes independent CPU work across cores with
                captured mutation rejected by the checker; and objects the compiler proves
                local to a function skip the heap entirely. No tracing garbage collector
                runs inside the program.
              </Fit>
            </div>
          </div>
        </section>

        {/* From source to executable: the actual workflow */}
        <section className="px-6 py-16 lg:px-10">
          <div className="mx-auto w-full max-w-[1400px]">
            <h2
              className="home-enter text-3xl font-bold tracking-[-0.01em] text-fd-foreground"
              style={{ animationDelay: '580ms' }}
            >
              From source to executable
            </h2>
            <p
              className="home-enter mt-4 max-w-3xl leading-7 text-fd-muted-foreground"
              style={{ animationDelay: '610ms' }}
            >
              The daily loop is four commands. <code className="font-mono text-[0.9em] text-fd-foreground">cp3 init hello-app --yes</code> scaffolds a
              project with a manifest and a <code className="font-mono text-[0.9em] text-fd-foreground">src/index.cp3</code> entry point.{' '}
              <code className="font-mono text-[0.9em] text-fd-foreground">cp3 check src/index.cp3</code> parses the source, resolves names, and
              type-checks it without executing anything — a failed check prints its first
              diagnostic with a stable error code and a source location.{' '}
              <code className="font-mono text-[0.9em] text-fd-foreground">cp3 run src/index.cp3</code> compiles and starts the program; the first run
              builds native code and can take a while, later runs reuse the cache.{' '}
              <code className="font-mono text-[0.9em] text-fd-foreground">cp3 build src/index.cp3 --release</code> produces the distributable
              executable under <code className="font-mono text-[0.9em] text-fd-foreground">.cp3/out</code>. One honest limit: <code className="font-mono text-[0.9em] text-fd-foreground">check</code> does
              not prove that the final native compile and link will succeed, because those
              stages happen during build and run.
            </p>
          </div>
        </section>

        {/* The trade-offs, stated plainly */}
        <section className="px-6 py-16 lg:px-10">
          <div className="mx-auto w-full max-w-[1400px]">
            <h2
              className="home-enter text-3xl font-bold tracking-[-0.01em] text-fd-foreground"
              style={{ animationDelay: '660ms' }}
            >
              The trade-offs, stated plainly
            </h2>
            <div className="home-enter mt-8 divide-y divide-fd-border border-y border-fd-border" style={{ animationDelay: '690ms' }}>
              <Tradeoff term="Against C++">
                C++ offers complete control and no language layer in between. CP3 gives up
                templates, headers, and manual memory management in exchange for checking
                at the CP3 level: application code never writes C++, yet links to the same
                class of native libraries.
              </Tradeoff>
              <Tradeoff term="Against Rust">
                Rust verifies memory safety with ownership and the borrow checker, which
                constrain every data structure the programmer touches. CP3 manages
                lifetimes with reference counting plus compiler analysis, so source needs
                no ownership annotations — and in return offers no compile-time proof of
                the same strength.
              </Tradeoff>
              <Tradeoff term="Against Go and Node">
                Go and Node reach a running server fastest. Go carries a tracing runtime
                whose pauses the program cannot control; Node executes on one thread, has
                no ahead-of-time binary, and lets coercion turn mistakes into runtime
                failures. CP3 checks types before execution, compiles to one binary, and
                serves on every core from a single option.
              </Tradeoff>
              <Tradeoff term="What CP3 is not">
                CP3 is neither Node nor TypeScript. Standard modules are provided by CP3
                as <code className="font-mono text-[0.9em] text-fd-foreground">std/*</code> imports, and npm packages cannot be imported. Allocation,
                aliasing, and unproven escape cases still cost what they cost in any
                native program; the documentation describes exactly which cases the
                compiler proves and which it does not.
              </Tradeoff>
            </div>
          </div>
        </section>

        {/* Closing statement */}
        <section className="border-t border-fd-border px-6 py-16 text-center">
          <p
            className="home-enter mx-auto max-w-2xl text-xl leading-8 text-fd-foreground"
            style={{ animationDelay: '730ms' }}
          >
            Familiar to write, checked before it runs, and compiled to a single native
            executable. That is the whole proposition — the introduction shows the
            language from the first line.
          </p>
          <Link
            href="/introduction"
            className="group home-enter mt-7 inline-flex items-center gap-2 rounded-xl bg-fd-primary px-6 py-3 text-sm font-semibold text-fd-primary-foreground shadow-[0_8px_30px_-8px_var(--color-fd-primary)] transition-all duration-200 ease-out hover:-translate-y-0.5 hover:shadow-[0_14px_38px_-8px_var(--color-fd-primary)] focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-fd-primary focus-visible:ring-offset-2 active:scale-[0.97]"
            style={{ animationDelay: '760ms' }}
          >
            Read the introduction
            <ArrowRight className="size-4 transition-transform duration-200 ease-out group-hover:translate-x-1" />
          </Link>
        </section>
      </main>
    </HomeLayout>
  );
}

function Fit({ title, children, delay }: { title: string; children: ReactNode; delay: string }) {
  return (
    <div className="home-enter border-t-2 border-fd-primary/40 pt-5" style={{ animationDelay: delay }}>
      <h3 className="text-base font-semibold text-fd-foreground">{title}</h3>
      <p className="mt-2.5 text-sm leading-6 text-fd-muted-foreground">{children}</p>
    </div>
  );
}

function Tradeoff({ term, children }: { term: string; children: ReactNode }) {
  return (
    <div className="grid gap-2 py-5 sm:grid-cols-[180px_1fr] sm:gap-6">
      <h3 className="font-semibold text-fd-foreground">{term}</h3>
      <p className="leading-7 text-fd-muted-foreground">{children}</p>
    </div>
  );
}
