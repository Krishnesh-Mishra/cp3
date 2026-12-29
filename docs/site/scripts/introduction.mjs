import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { remark } from 'remark';
import gfm from 'remark-gfm';
import { visit } from 'unist-util-visit';

const repo = 'https://github.com/Krishnesh-Mishra/cp3';
const markdown = remark().use(gfm);

export function introduction(text, revision = 'master') {
  // Fenced code retains the source line endings on Windows.
  const tree = markdown.parse(text.replaceAll('\r\n', '\n'));
  tree.children = tree.children.filter(node =>
    node.type !== 'html' || !/^<\/?div\b/i.test(node.value));
  visit(tree, ['link', 'definition', 'image'], node => {
    const url = node.url.replace(/^https:\/\/github\.com\/Krishnesh-Mishra\/cp3\/(?:blob|tree)\/master\//i, './');
    if (!url.startsWith('./')) return;
    if (url.startsWith('./docs/content/')) {
      // Keep relative file references for Fumadocs and the offline viewer.
      node.url = url.replace('./docs/content/', './');
    } else if (url === './benchmarks/custom/results.md') {
      node.url = './benchmarks/overview/index.mdx';
    } else if (url === './benchmarks/custom') {
      node.url = './benchmarks/custom/index.md';
    } else {
      const kind = node.type === 'image' ? 'raw' : /\.\w+(?:#.*)?$/.test(url) ? 'blob' : 'tree';
      node.url = [repo, kind, revision, url.slice(2)].join('/');
    }
  });
  return '---\ntitle: Introduction\nicon: Lightbulb\n---\n\n' + markdown.stringify(tree);
}

export function generateIntroduction() {
  const dest = new URL('../../content/introduction.md', import.meta.url);
  const text = introduction(readFileSync(new URL('../../../README.md', import.meta.url), 'utf8'));
  if (!existsSync(dest) || readFileSync(dest, 'utf8').replaceAll('\r\n', '\n') !== text) writeFileSync(dest, text);
}
