'use client';

import { DocsShell } from './docs-shell';
import { WheelForward } from './wheel-forward';
import { archives } from '@/lib/versions';
import { docUrl } from '@/lib/routes.mjs';
import type { Folder, Root } from 'fumadocs-core/page-tree';
import { useEffect, useMemo, useState, type ReactNode } from 'react';
import { createPortal } from 'react-dom';
import { usePathname } from 'next/navigation';
import { Check, Clipboard, TriangleAlert } from 'lucide-react';

// Build the tree from the shared release index, keeping it out of each page payload.
function navigation(version: string): Root {
  const root: Root = { name: 'Docs', children: [] };
  const folders = new Map<string, Folder>();
  for (const [path, title] of Object.entries(archives[version].titles)) {
    let parent: Root | Folder = root;
    let prefix = '';
    for (const part of path.slice(1).split('/').slice(0, -1)) {
      prefix += '/' + part;
      let folder = folders.get(prefix);
      if (!folder) {
        const name = part.replace(/^\d+-/, '').replaceAll('-', ' ').replace(/^./, c => c.toUpperCase());
        folder = { type: 'folder', name, root: parent === root, defaultOpen: false, children: [] };
        parent.children.push(folder);
        folders.set(prefix, folder);
      }
      parent = folder;
    }
    const item = { type: 'page' as const, name: title, url: docUrl(path, version) };
    const chapter = folders.get(path);
    if (chapter) chapter.index = item;
    else parent.children.push(item);
  }
  root.children.sort((a, b) => Number(a.type === 'folder') - Number(b.type === 'folder'));
  const start = root.children.findIndex(item => item.type === 'folder');
  if (start >= 0) root.children.splice(start, 0, { type: 'separator', name: 'Documentation' });
  return root;
}

function CopyCode({ block }: { block: HTMLElement }) {
  const [status, setStatus] = useState<'Copy' | 'Copied' | 'Copy failed'>('Copy');
  useEffect(() => {
    if (status === 'Copy') return;
    const timer = setTimeout(() => setStatus('Copy'), 1800);
    return () => clearTimeout(timer);
  }, [status]);

  async function copy() {
    const code = block.querySelector('code');
    if (!code) return;
    try {
      await navigator.clipboard.writeText(code.textContent);
      setStatus('Copied');
    } catch {
      setStatus('Copy failed');
    }
  }

  const Icon = status === 'Copied' ? Check : status === 'Copy failed' ? TriangleAlert : Clipboard;
  return (
    <button type="button" className="archive-copy" title={status} data-copied={status === 'Copied' || undefined}
      onClick={copy} aria-live="polite">
      <Icon size={16} aria-hidden="true" />
      <span className="sr-only">{status === 'Copy' ? 'Copy code' : status}</span>
    </button>
  );
}

// Release HTML stays static. Hydrate only the actions beside the examples.
function CodeActions() {
  const pathname = usePathname();
  const [blocks, setBlocks] = useState<HTMLElement[]>([]);
  useEffect(() => {
    setBlocks(Array.from(document.querySelectorAll<HTMLElement>('#nd-page .archive-code')));
  }, [pathname]);
  return blocks.map((block, i) => createPortal(<CopyCode block={block} />, block, String(i)));
}

export function Archive({ version, children }: { version: string; children: ReactNode }) {
  const tree = useMemo(() => navigation(version), [version]);
  return (
    <DocsShell tree={tree} version={version}>
      <WheelForward />
      <CodeActions />
      {children}
    </DocsShell>
  );
}
