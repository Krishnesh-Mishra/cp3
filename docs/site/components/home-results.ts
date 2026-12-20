import data from './home-highlights.json';

// A partial benchmark run can leave either list empty. Keep the component
// types independent of which results happen to be present at build time.
type Run = { date: string | null; url: string };
type Highlights = {
  workloads: (Run & {
    name: string;
    reps: number | null;
    rows: { lang: string; medianMs: number; rss: number | null }[];
  })[];
  native: (Run & {
    calls: string;
    processes: number;
    rows: { lang: string; scalar: number; response: number }[];
  }) | null;
  bindings: { bound: number; external: number; sdks: number } | null;
};

export const highlights: Highlights = data;
