import { source } from '@/lib/source';
import {
  DocsBody,
  DocsDescription,
  DocsTitle,
} from 'fumadocs-ui/layouts/glass/page';
import { Breadcrumb } from 'fumadocs-ui/layouts/glass/page/slots/breadcrumb';
import { Footer } from 'fumadocs-ui/layouts/glass/page/slots/footer';
import { TOC, TOCProvider } from 'fumadocs-ui/layouts/glass/page/slots/toc';
import { getMDXComponents } from '@/components/mdx';
import { ScrollShadow } from '@heroui/react';
import { notFound } from 'next/navigation';
import type { Metadata } from 'next';
import { createRelativeLink } from 'fumadocs-ui/mdx';

export default async function Page({ params }: { params: Promise<{ slug: string[] }> }) {
  const { slug } = await params;
  const page = source.getPage(slug);
  if (!page) notFound();

  const MDX = page.data.body;

  // Same structure as fumadocs' DocsPage, except the prev/next Footer
  // lives inside the HeroUI ScrollShadow pane: it is revealed by
  // scrolling the article (with the bottom shadow fading over it),
  // instead of sitting outside/below the pane.
  return (
    <TOCProvider toc={page.data.toc}>
      <main
        id="nd-page"
        data-fd-full={page.data.full}
        className={
          'flex flex-col gap-2 p-6 pb-16 min-w-0 [grid-area:main] overflow-hidden' +
          (page.data.full ? ' layout:[--fd-main-width:1200px]' : '')
        }
      >
        <Breadcrumb />
        <ScrollShadow
          orientation="vertical"
          hideScrollBar
          size={36}
          className="max-h-[calc(100dvh-10rem)]"
        >
          <DocsTitle>{page.data.title}</DocsTitle>
          <DocsDescription>{page.data.description}</DocsDescription>
          <DocsBody>
            <MDX
              components={getMDXComponents({
                // this allows you to link to other pages with relative file paths
                a: createRelativeLink(source, page),
              })}
            />
          </DocsBody>
          <Footer />
        </ScrollShadow>
      </main>
      <TOC />
    </TOCProvider>
  );
}

export function generateStaticParams() {
  return source.generateParams();
}

export async function generateMetadata({
  params,
}: {
  params: Promise<{ slug: string[] }>;
}): Promise<Metadata> {
  const { slug } = await params;
  const page = source.getPage(slug);
  if (!page) notFound();

  return {
    title: page.data.title,
    description: page.data.description,
  };
}
