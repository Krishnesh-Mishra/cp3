// `npm run dev`: generate Benchmarks pages from ../../benchmarks, watch that
// folder for changes (regenerating when a case README or results.md changes),
// then start the Next.js dev server.
import path from 'node:path';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { generateBenchmarks, watchBenchmarks } from './generate-benchmarks.mjs';
import { generateLlms } from './generate-llms.mjs';

const siteDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');

const stats = generateBenchmarks();
console.log(`[benchmarks] generated: ${stats.cases} cases (${stats.withResults} with results), ${stats.written} written, ${stats.removed} removed`);
const closeWatch = watchBenchmarks((s) =>
  console.log(`[benchmarks] regenerated: ${s.written} written, ${s.removed} removed`));

await import('./prepare.mjs');
const llmsStats = generateLlms();
console.log(`[llms] generated: ${llmsStats.pages} pages -> public/llms.txt (written: ${llmsStats.written})`);

const nextBin = path.join(siteDir, 'node_modules', 'next', 'dist', 'bin', 'next');
const child = spawn(process.execPath, [nextBin, 'dev', ...process.argv.slice(2)], {
  cwd: siteDir,
  stdio: 'inherit',
});

const stop = (signal) => () => {
  closeWatch();
  if (!child.killed) child.kill(signal);
};
process.on('SIGINT', stop('SIGINT'));
process.on('SIGTERM', stop('SIGTERM'));

child.on('exit', (code, signal) => {
  closeWatch();
  process.exit(code ?? (signal ? 1 : 0));
});
