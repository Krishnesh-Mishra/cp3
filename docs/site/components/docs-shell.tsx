'use client';

import { DocsLayout } from 'fumadocs-ui/layouts/glass';
import { baseOptions } from '@/lib/layout.shared';
import { DocsHeader } from '@/components/docs-header';
import {
  DocsSidebarDrawer,
  DocsSidebarMain,
  DocsSidebarProvider,
  useDocsSidebar,
} from '@/components/docs-sidebar';
import type { Root } from 'fumadocs-core/page-tree';
import type { ReactNode } from 'react';

// Client shell so the header slot can close over the version string
// (functions cannot be created in a Server Component and passed down).
// The sidebar slots are our custom implementation (components/docs-sidebar);
// fumadocs only supplies the page tree data it renders from.
export function DocsShell({
  tree,
  version,
  children,
}: {
  tree: Root;
  version: string | null;
  children: ReactNode;
}) {
  return (
    <DocsLayout
      tree={tree}
      {...baseOptions()}
      // the header already carries the brand; hide the sidebar's duplicate
      nav={{ title: <span className="hidden" aria-hidden="true" /> }}
      tabs={false}
      slots={{
        header: () => <DocsHeader version={version} />,
        sidebar: {
          provider: DocsSidebarProvider,
          use: useDocsSidebar,
          main: () => <DocsSidebarMain tree={tree} />,
          drawer: () => <DocsSidebarDrawer tree={tree} />,
        },
      }}
    >
      {children}
    </DocsLayout>
  );
}
