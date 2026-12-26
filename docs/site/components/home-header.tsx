'use client';

import { Header } from 'fumadocs-ui/layouts/home/slots/header';
import { useHomeLayout } from 'fumadocs-ui/layouts/home';
import { MobileMenu } from './mobile-menu';

export function HomeHeader() {
  const { slots, navItems } = useHomeLayout();
  const links = navItems.flatMap(item =>
    'url' in item && item.url && typeof item.text === 'string' && item.type !== 'icon'
      ? [{ title: item.text, url: item.url }]
      : [],
  );
  return (
    <>
      <Header className="max-lg:hidden" />
      <header className="sticky top-0 z-40 flex h-[4.25rem] items-center justify-between bg-fd-background/90 px-5 backdrop-blur-md lg:hidden">
        <slots.navTitle />
        <MobileMenu links={links} />
      </header>
    </>
  );
}
