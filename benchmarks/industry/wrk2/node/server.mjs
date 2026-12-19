import { createServer } from 'node:http';

const port = Number(process.argv[2]);
if (process.argv.length !== 3 || !Number.isInteger(port) || port <= 0 || port > 65535) {
  process.stderr.write('expected one local port\n');
  process.exit(2);
}
const server = createServer((request, response) => {
  const route = request.url.split('?', 1)[0];
  let status = 404;
  let body = 'not found';
  if (request.method === 'GET' && route === '/healthz') {
    status = 200; body = 'ok';
  } else if (request.method === 'GET' && route === '/plaintext') {
    status = 200; body = 'hello, world!';
  }
  response.writeHead(status, { 'Content-Type': 'text/plain; charset=utf-8', 'Content-Length': Buffer.byteLength(body) });
  response.end(body);
});
server.listen(port, '127.0.0.1', () => process.stdout.write(`READY ${port}\n`));
