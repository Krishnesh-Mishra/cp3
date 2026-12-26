// Internal paths omit the version so that switching versions is lossless.
export function docUrl(path, version = 'latest') {
  if (!path.startsWith('/') || /^\/(?:$|\/|releases\b|latest\b|next\b|v\d+\.\d+\.\d+\b)/.test(path)) return path;
  const section = /^\/(?:benchmarks|api-reference)(?:\/|$)/.test(path) ? '' : '/docs';
  return '/' + version + section + path.replace(/\/{2,}$/, '/').replace(/\.mdx?(?=[?#]|$)/, '').replace(/\/index(?=[?#]|$)/, '');
}

export function parseRoute(path) {
  const match = /^\/(latest|next|v\d+\.\d+\.\d+)(?:\/docs(?=\/|$))?(\/.*)?$/.exec(path);
  return { version: match?.[1] ?? 'latest', path: (match?.[2] ?? path).replace(/\/$/, '') };
}

export const landings = {
  '': '/docs/introduction', '/docs': '/docs/introduction',
  '/benchmarks': '/benchmarks/overview', '/api-reference': '/api-reference/00-overview',
};
