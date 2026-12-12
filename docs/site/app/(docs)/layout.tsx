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
//   Level 3   - the selected section's pages/chapters, in the sidebar.
//               Section folders are fumadocs roots (`"root": true`), so the
//               sidebar only ever shows the selected section.
//   Level 4   - sub-pages inside a page (e.g. Loops inside Conditions and
//               loops), as expandable arrow folders in the sidebar.
export default function Layout({ children }: { children: ReactNode }) {
  return (
    <DocsShell tree={source.getPageTree()} version={version}>
      <WheelForward />
      {children}
    </DocsShell>
  );
}
