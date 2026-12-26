import latest from './generated/latest.json';
import catalog from './generated/catalog.json';
import { docUrl } from './routes.mjs';

type Snapshot = { revision: string; titles: Record<string, string> };
export const archives: Record<string, Snapshot> = catalog;
export const versions = Object.keys(archives);
export const current = versions[0];

export function destination(path: string, version: string) {
  const exists = version === 'latest' ? latestPaths.has(path) : archives[version]?.titles[path];
  return docUrl(exists ? path : '/introduction', version);
}

const latestPaths = new Set<string>(latest);
