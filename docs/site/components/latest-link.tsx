import Link from 'next/link';
import type { ComponentProps } from 'react';
import { docUrl } from '@/lib/routes.mjs';

export default function LatestLink({ href, ...props }: ComponentProps<typeof Link>) {
  return <Link {...props} href={typeof href === 'string' ? docUrl(href) : href} />;
}
