import { Archive } from '@/components/archive';
import { article } from '@/lib/history';
import { docUrl, landings, parseRoute } from '@/lib/routes.mjs';
import { archives, versions } from '@/lib/versions';
import { DocPage } from '@/components/doc-page';
import { source } from '@/lib/source';
import {
  DocsBody,
  DocsDescription,
  DocsTitle,
} from 'fumadocs-ui/layouts/glass/page';
import { Breadcrumb } from 'fumadocs-ui/layouts/glass/page/slots/breadcrumb';
import { Footer } from 'fumadocs-ui/layouts/glass/page/slots/footer';
import { DocsTocMobile, DocsTocRail } from '@/components/docs-toc';
import { getMDXComponents } from '@/components/mdx';
import { ScrollShadow } from '@heroui/react';
import { notFound, redirect } from 'next/navigation';
import type { Metadata } from 'next';
import { createRelativeLink } from 'fumadocs-ui/mdx';

export default async function Page({ params }: { params: Promise<{ slug: string[] }> }) {
  const url = '/' + (await params).slug.join('/');
  if (process.env.NODE_ENV === 'development') {
    if (url === '/releases') redirect('/releases/00-overview');
    const prefix = url.split('/')[1];
    if (prefix === 'next' || prefix === 'latest' || versions.includes(prefix)) {
      for (const [section, target] of Object.entries(landings)) {
        if (url === '/' + prefix + section) redirect('/' + prefix + target);
      }
    }
  }
  const { version, path } = parseRoute(url);
  if (version !== 'next' && !path.startsWith('/releases/')) {
    if (url === path) redirect(docUrl(path, archives.latest.titles[path] ? 'latest' : 'next'));
    const title = archives[version]?.titles[path];
    if (!title || docUrl(path, version) !== url) notFound();
    return (
      <Archive version={version}>
        <main id="nd-page" className="flex flex-col gap-2 min-w-0 [grid-area:main]">
          <Breadcrumb className="docs-breadcrumb" />
          <ScrollShadow orientation="vertical" size={14} className="docs-reader" tabIndex={0} aria-label="Article" role="region">
            <DocsTitle>{title}</DocsTitle>
            <DocsBody>
              <div dangerouslySetInnerHTML={{ __html: article(version, path) }} />
            </DocsBody>
            <Footer className="docs-pagination" />
          </ScrollShadow>
        </main>
      </Archive>
    );
  }
  const slug = path.slice(1).split('/');
  if (docUrl(path, 'next') !== url) redirect(docUrl(path, 'next'));
  const page = source.getPage(slug);
  if (!page) notFound();

  const MDX = page.data.body;
  const RelativeLink = createRelativeLink(source, page);

  // Same structure as fumadocs' DocsPage, except the prev/next Footer
  // lives inside the HeroUI ScrollShadow pane: it is revealed by
  // scrolling the article (with the bottom shadow fading over it),
  // instead of sitting outside/below the pane.
  return (
    <DocPage slug={slug}>
      <main
        id="nd-page"
        data-fd-full={page.data.full}
        className={
          'flex flex-col gap-2 min-w-0 [grid-area:main]  '
        }
      >
        <Breadcrumb className="docs-breadcrumb" />
        <ScrollShadow
          orientation="vertical"
          size={14}
          className="docs-reader"
          tabIndex={0}
          aria-label="Article"
          role="region"
        >
          <DocsTitle>{page.data.title}</DocsTitle>
          <DocsDescription>{page.data.description}</DocsDescription>
          <DocsTocMobile items={page.data.toc} />
          <DocsBody>
            <MDX
              components={getMDXComponents({
                // this allows you to link to other pages with relative file paths
                a: ({ href, ...props }) => {
                  return <RelativeLink {...props} href={href?.startsWith('/') ? docUrl(href, version) : href} />;
                },
              })}
            />
          </DocsBody>
          <Footer className="docs-pagination" />
        </ScrollShadow>
      </main>
      <DocsTocRail items={page.data.toc} />
    </DocPage>
  );
}

export function generateStaticParams() {
  const urls = source.getPages().map(page => page.url);
  for (const version of ['latest', ...versions]) {
    for (const path of Object.keys(archives[version].titles)) urls.push(docUrl(path, version));
  }
  if (process.env.NODE_ENV === 'development') {
    const existing = new Set(urls);
    for (const prefix of ['next', 'latest', ...versions]) {
      for (const [section, target] of Object.entries(landings)) {
        if (existing.has('/' + prefix + target)) urls.push('/' + prefix + section);
      }
    }
    urls.push('/releases');
    urls.push(...source.getPages().map(p => parseRoute(p.url).path));
  }
  return [...new Set(urls)].map(url => ({ slug: url.slice(1).split('/') }));
}

export async function generateMetadata({
  params,
}: {
  params: Promise<{ slug: string[] }>;
}): Promise<Metadata> {
  const { version, path } = parseRoute('/' + (await params).slug.join('/'));
  if (version !== 'next' && !path.startsWith('/releases/')) return { title: archives[version]?.titles[path] };
  const slug = path.slice(1).split('/');
  const page = source.getPage(slug);
  if (!page) notFound();

  return {
    title: page.data.title,
    description: page.data.description,
  };
}
