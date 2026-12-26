import preview from './generated/preview.json';
import catalog from './generated/catalog.json';
import { docUrl } from './routes.mjs';

type Snapshot = { revision: string; titles: Record<string, string> };
const releases: Record<string, Snapshot> = catalog;
export const versions = Object.keys(releases);
export const current = versions[0];

export const archives: Record<string, Snapshot> = { ...releases, latest: releases[current] };

export function destination(path: string, version: string) {
  const exists = version === 'next' ? previewPaths.has(path) : archives[version]?.titles[path];
  return docUrl(exists ? path : '/introduction', version);
}

const previewPaths = new Set<string>(preview);
