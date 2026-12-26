import { docUrl } from './routes.mjs';
import { loader } from 'fumadocs-core/source';
import { defineDocs } from 'fumadocs-mdx/macro';
import { metaSchema, pageSchema } from 'fumadocs-core/source/schema';
import { createElement } from 'react';
import { Bot, Code2, Lightbulb, Rocket } from 'lucide-react';

// the app lives in `docs/site/`; the markdown sources stay in `docs/content/`
const docs = defineDocs({
  dir: '../content',
  docs: {
    schema: pageSchema,
  },
  meta: {
    schema: metaSchema,
  },
});

// icons are referenced by name in page frontmatter (`icon: Rocket`);
// fumadocs itself doesn't bundle an icon set, so map names here
const pageIcons = { Lightbulb, Rocket, Code2, Bot } as const;


export const source = loader({
  baseUrl: '/',
  url: slugs => docUrl('/' + slugs.join('/'), 'next'),
  source: docs.toFumadocsSource(),
  icon: (icon) => {
    const Icon = icon ? pageIcons[icon as keyof typeof pageIcons] : undefined;
    return Icon ? createElement(Icon) : undefined;
  },
});
