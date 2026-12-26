import { source } from '@/lib/source';
import { DocsShell } from '@/components/docs-shell';
import { WheelForward } from '@/components/wheel-forward';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import type { ReactNode } from 'react';

// version.txt at the repo root is the single version source
const version = (() => {
  try {
    return `v${readFileSync(join(process.cwd(), '..', '..', 'version.txt'), 'utf8').trim().replace(/^v/, '')}`;
  } catch {
    return null;
  }
})();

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
    <DocsShell tree={tree} version={version}>
      <WheelForward />
      {children}
    </DocsShell>
  );
}
