import { archives } from '@/lib/versions';
import Link from 'next/link';
import type { ComponentProps } from 'react';
import { docUrl } from '@/lib/routes.mjs';

export default function LatestLink({ href, version, ...props }: ComponentProps<typeof Link> & { version?: string }) {
  // Homepage features may link to chapters introduced after the current release.
  const path = typeof href === 'string' ? href.split(/[?#]/)[0].replace(/\/$/, '') : '';
  const target = version ?? (archives.latest.titles[path] ? 'latest' : 'next');
  return <Link {...props} href={typeof href === 'string' ? docUrl(href, target) : href} />;
}
