import defaultMdxComponents from 'fumadocs-ui/mdx';
import type { MDXComponents } from 'mdx/types';
import { Children, isValidElement, type ComponentProps, type ReactNode } from 'react';
import { DocsCard, DocsTable } from './docs-table';

function elements(children: ReactNode, tag: string) {
  return Children.toArray(children).flatMap(child =>
    isValidElement<ComponentProps<'td'>>(child) && child.type === tag ? [child.props] : []);
}

// GFM and archived articles both supply native thead/tbody elements.
function MarkdownTable({ children, 'aria-label': label }: ComponentProps<'table'>) {
  const header = elements(children, 'thead')[0];
  const body = elements(children, 'tbody')[0];
  const headRow = elements(header?.children, 'tr')[0];
  const columns = elements(headRow?.children, 'th').map((props, index) => ({
    key: String(index),
    label: props.children,
  }));
  const rows = elements(body?.children, 'tr').map((row, index) => ({
    id: String(index),
    cells: elements(row.children, 'td').map(cell => cell.children),
  }));
  const title = label?.trim();
  const table = (
    <DocsTable label={title || 'Documentation table'} columns={columns} rows={rows} singleLine />
  );
  return title ? <DocsCard title={title}>{table}</DocsCard> : table;
}

export function getMDXComponents(components?: MDXComponents) {
  return {
    ...defaultMdxComponents,
    table: MarkdownTable,
    ...components,
  } satisfies MDXComponents;
}

export const useMDXComponents = getMDXComponents;

declare global {
  type MDXProvidedComponents = ReturnType<typeof getMDXComponents>;
}
