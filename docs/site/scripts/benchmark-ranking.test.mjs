import assert from 'node:assert/strict';
import test from 'node:test';
import { industryCaseSummary, measuredValue, parseCaseRows, rankRows, timingRows } from './generate-benchmarks.mjs';

test('timings rank the fastest valid trial and keep the median', () => {
  const rows = timingRows([
    '| language | status | median_ms | best_ms |',
    '| --- | --- | --- | --- |',
    '| rust | pass | 12 | 10 |',
    '| cp3 | pass | 18 | 5 |',
    '| go | failed | 1 | 1 |',
  ].join('\n'));
  assert.deepEqual(rows.map(r => r.lang), ['cp3', 'rust', 'go']);
  assert.equal(rows[0].medianMs, 18);
  assert.equal(rows[1].kind, 'slower');
  assert.equal(rows[1].x, 2);
  assert.equal(measuredValue(rows[2]), null);
});

test('custom throughput orders by best and rejects errors and incomplete trials', () => {
  const rows = parseCaseRows([
    '```text',
    '  lang    ok/run  req/s  best rps  errors         vs cp3',
    '  rust       3/3    130       150       0   1.30x faster',
    '  cp3        3/3    100       300       0       baseline',
    '  go         2/3    400       500       0   4.00x faster',
    '  js         3/3    300       600       2   3.00x faster',
    '```',
  ].join('\n'));
  assert.deepEqual(rows.map(r => r.kind), ['baseline', 'slower', 'none', 'none']);
  assert.equal(rows[0].bestRps, 300);
  assert.equal(rows[0].reqPerSec, 100);
  assert.equal(rows[1].x, 2);
});

test('older results fall back to the original measurement and RSS stays independent', () => {
  assert.equal(measuredValue({ reqPerSec: 200 }), 1 / 200);
  assert.equal(measuredValue({ medianMs: 50 }), 50);
  assert.equal(measuredValue({ medianMs: 50, bestMs: 30, rss: 12 }, true), 12);
  const rows = rankRows([{ lang: 'cp3', medianMs: 12 }, { lang: 'go', medianMs: 13, bestMs: 12 }]);
  assert.equal(rows[1].kind, 'tie');
});

test('TechEmpower uses best throughput and shared ranks for ties', () => {
  const summary = industryCaseSummary([
    { language: 'cpp', rps: 130, best_rps: 150, status: 'ok', errors: 0 },
    { language: 'rust', rps: 120, best_rps: 300, status: 'ok', errors: 0 },
    { language: 'cp3', rps: 100, best_rps: 300, status: 'ok', errors: 0 },
    { language: 'go', rps: 600, best_rps: 900, status: 'ok', errors: 1 },
  ]);
  assert.equal(summary.cp3Rank, 1);
  assert.equal(summary.cp3Rps, 300);
  assert.equal(summary.winner.lang, 'rust');
  assert.equal(summary.failed, 1);
});
