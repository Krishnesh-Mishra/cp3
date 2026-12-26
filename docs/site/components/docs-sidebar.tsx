'use client';

import type { Folder, Item, Node, Root } from 'fumadocs-core/page-tree';
import { parseRoute } from '@/lib/routes.mjs';
import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { ChevronDown, PanelLeft, X } from 'lucide-react';
import {
  createContext,
  type Dispatch,
  type SetStateAction,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useRef,
  useState,
  type ReactNode,
} from 'react';

// ---------------------------------------------------------------------------
// Custom sidebar state (desktop collapse + mobile drawer). Replaces the
// fumadocs-ui glass sidebar entirely: this tree rendering, styling (see the
// `.docs-sidebar` / `.docs-side-*` rules in global.css), and state live here.
// Fumadocs still supplies the page-tree *data*; how it is displayed is ours.
// ---------------------------------------------------------------------------

interface DocsSidebarState {
  collapsible: boolean;
  collapsed: boolean;
  setCollapsed: Dispatch<SetStateAction<boolean>>;
  open: boolean;
  setOpen: Dispatch<SetStateAction<boolean>>;
}

const SidebarContext = createContext<DocsSidebarState | null>(null);

export function DocsSidebarProvider({
  children,
  collapsible = true,
}: {
  children: ReactNode;
  collapsible?: boolean;
}) {
  const [collapsed, setCollapsedState] = useState(false);
  const [open, setOpenState] = useState(false);
  const setCollapsed = useCallback<Dispatch<SetStateAction<boolean>>>(
    (v) => setCollapsedState(v),
    [],
  );
  const setOpen = useCallback<Dispatch<SetStateAction<boolean>>>((v) => setOpenState(v), []);

  // navigating closes the mobile drawer
  const pathname = usePathname();
  const prevPathname = useRef(pathname);
  useEffect(() => {
    if (prevPathname.current !== pathname) {
      prevPathname.current = pathname;
      setOpenState(false);
    }
  }, [pathname]);

  const value = useMemo<DocsSidebarState>(
    () => ({ collapsible, collapsed, setCollapsed, open, setOpen }),
    [collapsible, collapsed, setCollapsed, open, setOpen],
  );
  return <SidebarContext.Provider value={value}>{children}</SidebarContext.Provider>;
}

export function useDocsSidebar(): DocsSidebarState {
  const ctx = useContext(SidebarContext);
  if (!ctx) throw new Error('useDocsSidebar must be used under <DocsSidebarProvider />');
  return ctx;
}

// ---------------------------------------------------------------------------
// Page-tree helpers
// ---------------------------------------------------------------------------

const normUrl = (url: string) => {
  const clean = url.split('#')[0];
  return clean.length > 1 ? clean.replace(/\/$/, '') : clean;
};

/** Ancestor chain (folders + final page/item) for the page at `target`, if any. */
function findPath(nodes: readonly Node[], target: string): Node[] | null {
  for (const node of nodes) {
    if (node.type === 'page') {
      if (normUrl(node.url) === target) return [node];
    } else if (node.type === 'folder') {
      if (node.index && normUrl(node.index.url) === target) return [node, node.index];
      const sub = findPath(node.children, target);
      if (sub) return [node, ...sub];
    }
  }
  return null;
}

function containsUrl(folder: Folder, target: string): boolean {
  if (folder.index && normUrl(folder.index.url) === target) return true;
  for (const child of folder.children) {
    if (child.type === 'page' && normUrl(child.url) === target) return true;
    if (child.type === 'folder' && containsUrl(child, target)) return true;
  }
  return false;
}

/**
 * Flatten redundant wrapper folders and drop pages that duplicate a folder's
 * own index page (generated benchmark metas list `index` in `pages`, which
 * used to render the chapter again inside itself):
 * - a folder with no index page and exactly one child is a pure wrapper
 *   (e.g. Language > Functions > Functions and closures) — promote the child;
 * - a folder whose only content is its index page renders as a plain link.
 */
function normalizeNodes(nodes: readonly Node[], parentIndexUrl?: string): Node[] {
  const out: Node[] = [];
  for (const node of nodes) {
    if (node.type === 'page') {
      if (parentIndexUrl && normUrl(node.url) === parentIndexUrl) continue;
      out.push(node);
      continue;
    }
    if (node.type === 'separator') {
      out.push(node);
      continue;
    }
    const indexUrl = node.index ? normUrl(node.index.url) : undefined;
    const children = normalizeNodes(node.children, indexUrl);
    if (!node.index && children.length === 1 && children[0].type !== 'separator') {
      out.push(children[0]);
      continue;
    }
    if (children.length === 0 && !node.index) continue;
    // always carry the normalized children: a promotion swaps one folder for
    // one page, so a child-count comparison cannot detect the change
    out.push({ ...node, children });
  }
  return out;
}

function nodeKey(node: Node, fallback: number): string {
  if (node.$id) return node.$id;
  if (node.type === 'page') return node.url;
  if (node.type === 'folder') return node.index?.url ?? `folder-${fallback}`;
  return `separator-${fallback}`;
}

const cn = (...parts: (string | false | undefined)[]) => parts.filter(Boolean).join(' ');

// ---------------------------------------------------------------------------
// Tree rendering — every row (page, folder, folder-index) shares one style:
// same size, same weight, same colour. The active page is marked only by a
// left indicator bar and full-strength colour, never by bolding.
// ---------------------------------------------------------------------------

interface TreeProps {
  nodes: Node[];
  pathname: string;
  onNavigate?: () => void;
}

function PageRow({
  item,
  pathname,
  onNavigate,
}: {
  item: Item;
  pathname: string;
  onNavigate?: () => void;
}) {
  const active = normUrl(item.url) === pathname;
  const content = (
    <>
      {item.icon ? <span className="docs-side-icon">{item.icon}</span> : null}
      <span className="docs-side-label">{item.name}</span>
    </>
  );
  if (item.external) {
    return (
      <a
        href={item.url}
        target="_blank"
        rel="noreferrer"
        aria-current={active ? 'page' : undefined}
        onClick={onNavigate}
        className="docs-side-row"
      >
        {content}
      </a>
    );
  }
  return (
    <Link
      href={item.url}
      aria-current={active ? 'page' : undefined}
      onClick={onNavigate}
      className="docs-side-row"
    >
      {content}
    </Link>
  );
}

function FolderRow({
  folder,
  pathname,
  onNavigate,
}: {
  folder: Folder;
  pathname: string;
  onNavigate?: () => void;
}) {
  const containsActive = useMemo(() => containsUrl(folder, pathname), [folder, pathname]);
  const shouldOpen = (folder.defaultOpen ?? true) || containsActive;
  const [open, setOpen] = useState(shouldOpen);
  const [visited, setVisited] = useState(shouldOpen);
  useEffect(() => {
    if (shouldOpen) { setOpen(true); setVisited(true); }
  }, [shouldOpen]);

  const toggle = () => { setVisited(true); setOpen(v => !v); };
  const chevron = (
    <ChevronDown className="docs-side-chevron-icon" data-open={open || undefined} aria-hidden="true" />
  );

  return (
    <div className="docs-side-item">
      {folder.index ? (
        // Chapter row: clicking the label opens the chapter's own page;
        // the chevron button beside it only expands/collapses.
        <div className="docs-side-folder-head">
          <PageRow item={folder.index} pathname={pathname} onNavigate={onNavigate} />
          <button
            type="button"
            className="docs-side-chevron"
            onClick={toggle}
            aria-expanded={open}
            aria-label={`${open ? 'Collapse' : 'Expand'} ${typeof folder.name === 'string' ? folder.name : 'folder'}`}
          >
            {chevron}
          </button>
        </div>
      ) : (
        <button
          type="button"
          className="docs-side-row"
          onClick={toggle}
          aria-expanded={open}
          data-active={containsActive || undefined}
        >
          {folder.icon ? <span className="docs-side-icon">{folder.icon}</span> : null}
          <span className="docs-side-label">{folder.name}</span>
          <span className="docs-side-chevron-static">{chevron}</span>
        </button>
      )}
      <div className={cn('docs-side-panel', open && 'is-open')} inert={!open || undefined}>
        <div className="docs-side-panel-inner">
          <div className="docs-side-children docs-side-tree">
            {visited && folder.children.map((child, i) => (
              <SidebarNode key={nodeKey(child, i)} node={child} pathname={pathname} onNavigate={onNavigate} />
            ))}
          </div>
        </div>
      </div>
    </div>
  );
}

function SidebarNode({
  node,
  pathname,
  onNavigate,
}: {
  node: Node;
  pathname: string;
  onNavigate?: () => void;
}) {
  if (node.type === 'page') {
    return <PageRow item={node} pathname={pathname} onNavigate={onNavigate} />;
  }
  if (node.type === 'separator') {
    return node.name ? <p className="docs-side-separator">{node.name}</p> : null;
  }
  // a folder with an index but no remaining children is just its index page
  if (node.index && node.children.length === 0) {
    return <PageRow item={node.index} pathname={pathname} onNavigate={onNavigate} />;
  }
  return <FolderRow folder={node} pathname={pathname} onNavigate={onNavigate} />;
}

function SidebarTree({ nodes, pathname, onNavigate }: TreeProps) {
  return (
    <>
      {nodes.map((node, i) => (
        <SidebarNode key={nodeKey(node, i)} node={node} pathname={pathname} onNavigate={onNavigate} />
      ))}
    </>
  );
}

/**
 * Nodes to show for the current page: the children of the deepest marked
 * root folder on the page's path (the selected header section). On the
 * unscoped tree (getting-started pages) only the intro pages before the
 * first separator belong in the sidebar; the section folders sit behind
 * the header tabs. The active root's own index page is never repeated as
 * a row — the header tab already links to it.
 */
function useSidebarNodes(tree: Root, pathname: string): Node[] {
  return useMemo(() => {
    // sibling root folders (e.g. the Benchmarks overview/custom/industry
    // roots) live in the tree's `fallback`, so search both — same as
    // fumadocs' own tree context does
    const path =
      findPath(tree.children, pathname) ??
      (tree.fallback ? findPath(tree.fallback.children, pathname) : null) ??
      [];
    const rootFolder = [...path].reverse().find((n): n is Folder => n.type === 'folder' && Boolean(n.root));
    let base: Node[];
    if (rootFolder) {
      base = [...rootFolder.children];
      // Root folders carry no `index` in the page tree — their landing page
      // (00-overview / index, named by the folder's $ref path) is just the
      // first child when meta.json lists it. Never repeat it as a row: the
      // header tab already links to the section landing.
      const landingUrls = new Set<string>();
      if (rootFolder.index) landingUrls.add(normUrl(rootFolder.index.url));
      if (rootFolder.$ref?.folder) {
        landingUrls.add(normUrl(`/${rootFolder.$ref.folder}`));
        landingUrls.add(normUrl(`/${rootFolder.$ref.folder}/00-overview`));
      }
      if (landingUrls.size > 0) {
        base = base.filter((n) => !(n.type === 'page' && landingUrls.has(parseRoute(normUrl(n.url)).path)));
      }
    } else {
      base = [];
      for (const node of tree.children) {
        if (node.type === 'separator') break;
        base.push(node);
      }
    }
    return normalizeNodes(base);
  }, [tree, pathname]);
}

// ---------------------------------------------------------------------------
// Frames: desktop aside + mobile drawer, sharing one tree renderer
// ---------------------------------------------------------------------------

function GithubIcon({ className }: { className?: string }) {
  return (
    <svg viewBox="0 0 16 16" fill="currentColor" className={className} aria-hidden="true">
      <path d="M8 0C3.58 0 0 3.58 0 8c0 3.54 2.29 6.53 5.47 7.59.4.07.55-.17.55-.38 0-.19-.01-.82-.01-1.49-2.01.37-2.53-.49-2.69-.94-.09-.23-.48-.94-.82-1.13-.28-.15-.68-.52-.01-.53.63-.01 1.08.58 1.23.82.72 1.21 1.87.87 2.33.66.07-.52.28-.87.51-1.07-1.78-.2-3.64-.89-3.64-3.95 0-.87.31-1.59.82-2.15-.08-.2-.36-1.02.08-2.12 0 0 .67-.21 2.2.82.64-.18 1.32-.27 2-.27s1.36.09 2 .27c1.53-1.04 2.2-.82 2.2-.82.44-1.1.16-1.92.08-2.12.51.56.82 1.27.82 2.15 0 3.07-1.87 3.75-3.65 3.95.29.25.54.73.54 1.48 0 1.07-.01 1.93-.01 2.2 0 .21.15.46.55.38A8.01 8.01 0 0 0 16 8c0-4.42-3.58-8-8-8Z" />
    </svg>
  );
}

export function DocsSidebarMain({ tree }: { tree: Root }) {
  const pathname = normUrl(usePathname() ?? '/');
  const nodes = useSidebarNodes(tree, pathname);
  const { collapsible, collapsed, setCollapsed } = useDocsSidebar();
  const scrollRef = useRef<HTMLElement | null>(null);

  // keep the active row visible when navigating between sections
  useEffect(() => {
    scrollRef.current
      ?.querySelector('[aria-current="page"]')
      ?.scrollIntoView({ behavior: 'auto', block: 'nearest' });
  }, [pathname]);

  return (
    <aside
      id="nd-sidebar"
      aria-label="Documentation sidebar"
      inert={collapsed || undefined}
      className={cn('docs-sidebar [grid-area:left]', collapsed && 'docs-sidebar-collapsed')}
    >
      <div className="docs-sidebar-head">
        <a
          href="https://github.com/Krishnesh-Mishra/cp3"
          target="_blank"
          rel="noreferrer"
          aria-label="GitHub"
          className="docs-sidebar-head-btn"
        >
          <GithubIcon className="size-4" />
        </a>
        {collapsible && (
          <button
            type="button"
            aria-label="Hide Sidebar"
            onClick={() => setCollapsed(true)}
            className="docs-sidebar-head-btn"
          >
            <PanelLeft className="size-4" aria-hidden="true" />
          </button>
        )}
      </div>
      <nav
        ref={scrollRef}
        aria-label="Documentation"
        className="docs-sidebar-scroll"
        data-benchmark-sidebar={parseRoute(pathname).path.startsWith('/benchmarks/') || undefined}
      >
        <div className="docs-side-tree">
          <SidebarTree nodes={nodes} pathname={pathname} />
        </div>
      </nav>
    </aside>
  );
}

export function DocsSidebarDrawer({ tree }: { tree: Root }) {
  const pathname = normUrl(usePathname() ?? '/');
  const nodes = useSidebarNodes(tree, pathname);
  const { open, setOpen } = useDocsSidebar();
  const close = useCallback(() => setOpen(false), [setOpen]);
  const drawer = useRef<HTMLElement>(null);

  useEffect(() => {
    if (!open) return;
    const desktop = window.matchMedia('(min-width: 768px)');
    const previous = document.activeElement;
    drawer.current?.querySelector('button')?.focus({ preventScroll: true });
    drawer.current?.querySelector('[aria-current="page"]')?.scrollIntoView({ block: 'nearest' });
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') close();
    };
    desktop.addEventListener('change', close);
    document.addEventListener('keydown', onKey);
    return () => {
      document.removeEventListener('keydown', onKey);
      desktop.removeEventListener('change', close);
      if (!desktop.matches && previous instanceof HTMLElement) previous.focus({ preventScroll: true });
    };
  }, [open, close]);

  return (
    <>
      <div
        aria-hidden="true"
        onClick={close}
        className={cn('docs-sidebar-overlay', open && 'is-open')}
      />
      <aside
        ref={drawer}
        aria-label="Documentation sidebar"
        aria-hidden={!open || undefined}
        inert={!open || undefined}
        className={cn('docs-sidebar-drawer', open && 'is-open')}
      >
        <div className="docs-sidebar-head docs-sidebar-drawer-head">
          <span className="docs-sidebar-drawer-title">Documentation</span>
          <button
            type="button"
            aria-label="Close Sidebar"
            onClick={close}
            className="docs-sidebar-head-btn"
          >
            <X className="size-4" aria-hidden="true" />
          </button>
        </div>
        <nav
          aria-label="Documentation"
          className="docs-sidebar-scroll"
          data-benchmark-sidebar={parseRoute(pathname).path.startsWith('/benchmarks/') || undefined}
        >
          <div className="docs-side-tree">
            {open && <SidebarTree nodes={nodes} pathname={pathname} onNavigate={close} />}
          </div>
        </nav>
      </aside>
    </>
  );
}
