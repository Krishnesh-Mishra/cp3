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

// Navigation levels:
//   Level 1+2 - horizontal tab rows in the header (Docs / API / Releases,
//               then Language / Standard Library / ...); see DocsHeader.
//   Level 3+  - the selected section's pages/chapters in the custom sidebar
//               (components/docs-sidebar). Section folders are page-tree
//               roots (`"root": true`); the sidebar scopes itself to the
//               deepest root on the current page's path, collapses
//               single-child wrapper folders, and never repeats a folder's
//               own index page inside it.
export default function Layout({ children }: { children: ReactNode }) {
  return (
    <DocsShell tree={source.getPageTree()} version={version}>
      <WheelForward />
      {children}
    </DocsShell>
  );
}
