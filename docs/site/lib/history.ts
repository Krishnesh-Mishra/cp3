import { current } from './versions';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { toJsx } from 'fumadocs-core/utils/hast-to-jsx';
import { getMDXComponents } from '@/components/mdx';

import type { Element, Root } from 'hast';
import { visit } from 'unist-util-visit';
import type { TOCItemType } from 'fumadocs-core/toc';

function headingText(node: Element): string {
  return node.children.map(child => {
    if (child.type === 'text') return child.value;
    return child.type === 'element' ? headingText(child) : '';
  }).join('');
}

type History = { articles: Record<string, Record<string, number>>; bodies: string[] };
let history: History | undefined;

export function article(version: string, path: string) {
  history ??= JSON.parse(readFileSync(join(process.cwd(), 'lib/generated/articles.json'), 'utf8')) as History;
  const body = history.bodies[history.articles[version === 'latest' ? current : version][path]];
  const base = process.env.NEXT_PUBLIC_BASE_PATH ?? '';
  const tree: Root = JSON.parse(body, (key, value) => {
    if (key !== 'href' || typeof value !== 'string') return value;
    if (value.startsWith('/VERSION/')) return base + '/' + version + value.slice('/VERSION'.length);
    return value.startsWith('/releases/') ? base + value : value;
  });
  const { pre, table } = getMDXComponents();
  const toc: TOCItemType[] = [];
  visit(tree, 'element', node => {
    const id = node.properties.id;
    if (typeof id === 'string' && /^h[1-6]$/.test(node.tagName)) {
      toc.push({ title: headingText(node), url: '#' + id, depth: Number(node.tagName[1]) });
    }
  });
  return { body: toJsx(tree, { components: { pre, table } }), toc };
}
