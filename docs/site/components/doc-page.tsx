import { source } from '@/lib/source';
import { DocsShell } from '@/components/docs-shell';
import { WheelForward } from '@/components/wheel-forward';
import { current } from '@/lib/versions';
import type { ReactNode } from 'react';

// Only the active section is needed by the sidebar, breadcrumbs and footer.
// Passing the global tree here repeats every section in every exported payload.
export function DocPage({ slug, children }: { slug: string[]; children: ReactNode }) {
  const { fallback, ...root } = source.getPageTree();
  const folders = [...root.children, ...(fallback?.children ?? [])];
  const section = folders.find(item => item.type === 'folder' && item.$ref?.folder === slug[0]);
  const tree = {
    ...root,
    children: section ? [section] : root.children.slice(0, root.children.findIndex(item => item.type === 'separator')),
  };
  return (
    <DocsShell tree={tree} version={current}>
      <WheelForward />
      {children}
    </DocsShell>
  );
}
