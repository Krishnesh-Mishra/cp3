// GitHub Pages cannot set Content-Encoding for precompressed assets.
(() => {
  const script = document.currentScript;
  const base = new URL('.', script.src).pathname;
  const request = window.fetch.bind(window);
  const cache = new Map();

  async function unpack(path) {
    const response = await request(base + path);
    if (!response.ok) throw Error('Failed to load ' + path);
    return new Response(response.body.pipeThrough(new DecompressionStream('gzip'))).text();
  }

  function load(hash) {
    if (!cache.has(hash)) {
      if (cache.size >= 12) cache.delete(cache.keys().next().value);
      cache.set(hash, unpack('pages/' + hash + '.bin').catch(error => {
        cache.delete(hash);
        throw error;
      }));
    }
    return cache.get(hash);
  }

  function restore(source, parts) {
    return parts.map(p => typeof p === 'string' ? p : source.slice(p[0], p[0] + p[1])).join('');
  }

  let manifest;
  async function page(dir, keys) {
    if (!keys) {
      manifest ??= request(base + 'pages/map.json').then(r => r.json());
      keys = (await manifest)[dir];
    }
    if (!keys) return;
    const payload = await load(keys[2]);
    const version = dir.split('/')[0];
    const data = JSON.parse(payload);
    const expand = text => text.replaceAll('@DOC_VERSION@', version);
    for (const [key, parts] of Object.entries(data.parts)) {
      data[key] = expand(restore(data.index, parts));
    }
    data['index.txt'] = expand(data.index);
    data.main = expand(data.main);
    return data;
  }

  // Next requests individual route segments during link prefetch and navigation.
  // Serve them from the same cached asset used for a direct page load.
  window.fetch = async (input, options) => {
    const url = new URL(input instanceof Request ? input.url : input, location.href);
    if (url.origin !== location.origin || !url.pathname.startsWith(base)) return request(input, options);
    const path = url.pathname.slice(base.length);

    const match = /^(.+\/)(index|__next\.[^/]+)\.txt$/.exec(path);
    if (match) {
      const data = await page(decodeURI(match[1]));
      const key = match[2] === '__next._full' ? 'index.txt' : match[2] + '.txt';
      if (data?.[key]) {
        const response = new Response(data[key], { headers: { 'Content-Type': 'text/plain' } });
        Object.defineProperty(response, 'url', { value: url.href });
        return response;
      }
    }
    return request(input, options);
  };

  async function start() {
    const dir = decodeURI(location.pathname.slice(base.length)).replace(/index\.html$/, '');
    const keys = script.dataset.page.split(',');
    const [layout, changes, data] = await Promise.all([load(keys[0]), load(keys[1]), page(dir, keys)]);
    const html = restore(layout, JSON.parse(changes)).replace('<!--article-->', () => data.main);
    const dom = new DOMParser().parseFromString(html, 'text/html');
    const scripts = [...dom.querySelectorAll('script')];
    document.head.replaceWith(dom.head);
    document.body.replaceWith(dom.body);
    self.__next_f = [[0], [1, data['index.txt']]];
    for (const script of scripts) {
      const active = document.createElement('script');
      for (const { name, value } of script.attributes) active.setAttribute(name, value);
      active.textContent = script.textContent;
      script.replaceWith(active);
    }
    if (location.hash) document.getElementById(decodeURIComponent(location.hash.slice(1)))?.scrollIntoView();
  }

  if (script.dataset.page) start().catch(console.error);
})();
